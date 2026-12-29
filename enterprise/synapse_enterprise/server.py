"""Synapse Enterprise HTTP control plane.

CTronik Studio software production. Ivan Rovano, ctronikstudio@gmail.com.
"""

from __future__ import annotations

import csv
import io
import json
import os
import threading
import time
import urllib.error
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, quote, urlparse

from . import AUTHOR, CONTACT, PRODUCT, PUBLISHER, __version__
from .analytics import default_alert_rules, evaluate_alerts, invoices_from_ledger, reputation_board
from .gateway import GatewayClient
from .license import LicenseStore, issue_license
from .metrics import metric, parse_prometheus
from .signer import LAB_WALLET, sign_request, signer_available
from .store import Store

ROOT = Path(__file__).resolve().parents[1]
WEB = ROOT / "web"
DATA = ROOT / "data"
OPEN_GET = {"/api/health", "/api/session"}


class ControlPlane:
    def __init__(self) -> None:
        DATA.mkdir(parents=True, exist_ok=True)
        self.store = Store(DATA / "enterprise.db")
        self.license = LicenseStore(DATA / "license.json")
        saved = self.store.settings()
        self.gateway = GatewayClient(
            saved.get("gateway_url", "http://127.0.0.1:8080"),
            saved.get("metrics_url", "http://127.0.0.1:9090/metrics"),
            saved.get("admin_token", "enterprise-demo-token"),
        )
        self.snapshot: dict = {"ok": False, "error": "waiting for first poll"}
        self.previous: dict | None = None
        self.lock = threading.Lock()
        self.stop = threading.Event()
        self.thread = threading.Thread(target=self._poll, daemon=True)
        self.thread.start()
        if signer_available():
            threading.Thread(target=self._warm_signer, daemon=True).start()

    def _warm_signer(self) -> None:
        try:
            sign_request(
                method="GET",
                path="/api/hello",
                body="",
                wallet=LAB_WALLET,
                quote_reference="",
                expiry_unix=0,
                chain_id=8453,
                verifying_contract="0x0000000000000000000000000000000000000001",
            )
        except Exception:
            return

    def settings(self) -> dict:
        return {
            "gateway_url": self.gateway.base_url,
            "metrics_url": self.gateway.metrics_url,
            "admin_token_set": bool(self.gateway.admin_token),
        }

    def update_settings(self, payload: dict) -> dict:
        gateway_url = payload.get("gateway_url", self.gateway.base_url)
        metrics_url = payload.get("metrics_url", self.gateway.metrics_url)
        admin_token = payload.get("admin_token") or self.gateway.admin_token
        self.gateway = GatewayClient(gateway_url, metrics_url, admin_token)
        self.store.set_setting("gateway_url", gateway_url)
        self.store.set_setting("metrics_url", metrics_url)
        self.store.set_setting("admin_token", admin_token)
        self.store.audit("operator", "settings.update", {"gateway_url": gateway_url})
        return self.settings()

    def alert_rules(self) -> dict:
        rules = default_alert_rules()
        saved = self.store.settings()
        for key in ("latency_ms", "error_burst", "refund_limit", "cooldown_seconds"):
            if key in saved:
                rules[key] = float(saved[key]) if key != "refund_limit" else int(float(saved[key]))
        rules["webhook_url"] = saved.get("webhook_url", "")
        return rules

    def update_alert_rules(self, payload: dict) -> dict:
        rules = self.alert_rules()
        for key in ("latency_ms", "error_burst", "refund_limit", "cooldown_seconds", "webhook_url"):
            if key in payload:
                rules[key] = payload[key]
                self.store.set_setting(key, str(payload[key]))
        self.store.audit("operator", "alerts.rules", {"webhook_url": rules.get("webhook_url", "")})
        return self.alert_rules()

    def _deliver(self, alert: dict) -> bool:
        url = self.alert_rules().get("webhook_url") or ""
        if not url:
            return False
        payload = json.dumps({"product": PRODUCT, "alert": alert}).encode("utf-8")
        request = urllib.request.Request(url, data=payload, method="POST")
        request.add_header("Content-Type", "application/json")
        try:
            with urllib.request.urlopen(request, timeout=3.0) as response:
                return 200 <= response.status < 300
        except (urllib.error.URLError, TimeoutError, ValueError):
            return False

    def _record_alerts(self, snapshot: dict) -> None:
        rules = self.alert_rules()
        cooldown = int(rules.get("cooldown_seconds", 60))
        now = int(time.time())
        for alert in evaluate_alerts(snapshot, self.previous, rules):
            if now - self.store.last_alert_ts(alert["code"]) < cooldown:
                continue
            delivered = self._deliver(alert)
            self.store.add_alert(alert["severity"], alert["code"], alert["message"], delivered)

    def _poll(self) -> None:
        while not self.stop.is_set():
            try:
                self.refresh()
            except Exception as error:  # noqa: BLE001
                with self.lock:
                    self.snapshot = {"ok": False, "error": str(error), "ts": int(time.time())}
            self.stop.wait(2.0)

    def refresh(self) -> dict:
        live_status, live = self.gateway.get_json("/live")
        ready_status, ready = self.gateway.get_json("/ready")
        health_status, health = self.gateway.get_json("/health")
        status_code, status = self.gateway.get_json("/v1/status")
        ledger_code, ledger = self.gateway.get_json("/v1/ledger")
        metrics_code, metrics_text = self.gateway.get_text(self.gateway.metrics_url)
        totals = parse_prometheus(metrics_text if metrics_code == 200 else "")
        sample = {
            "ts": int(time.time()),
            "live": 1 if live_status == 200 else 0,
            "ready": 1 if ready_status == 200 else 0,
            "health": 1 if health_status == 200 else 0,
            "in_flight": int(status.get("in_flight", 0) if isinstance(status, dict) else 0),
            "requests": metric(totals, "gateway_requests_total"),
            "errors": metric(totals, "gateway_errors_total"),
            "payments": metric(totals, "gateway_payments_total"),
            "amount": metric(totals, "gateway_payment_amount_usdc_total"),
            "latency_sum": metric(totals, "gateway_request_duration_seconds_sum"),
            "latency_count": metric(totals, "gateway_request_duration_seconds_count"),
        }
        if status_code == 200:
            self.store.add_sample(sample)
        snapshot = {
            "ok": status_code == 200,
            "ts": sample["ts"],
            "live": live if isinstance(live, dict) else {"status": "down"},
            "ready": ready if isinstance(ready, dict) else {"status": "down"},
            "health": health if isinstance(health, dict) else {"status": "down"},
            "live_status": live_status,
            "ready_status": ready_status,
            "health_status": health_status,
            "status": status if isinstance(status, dict) else {},
            "ledger": ledger if isinstance(ledger, dict) and ledger_code == 200 else {},
            "metrics": {
                "requests": sample["requests"],
                "errors": sample["errors"],
                "payments": sample["payments"],
                "amount_usdc": sample["amount"],
                "avg_latency_ms": (
                    (sample["latency_sum"] / sample["latency_count"]) * 1000.0 if sample["latency_count"] else 0.0
                ),
            },
            "error": None if status_code == 200 else f"gateway status HTTP {status_code}",
        }
        primed = bool(self.previous and self.previous.get("ok"))
        if primed or snapshot.get("ok"):
            self._record_alerts(snapshot)
        with self.lock:
            self.previous = self.snapshot if self.snapshot.get("ts") else snapshot
            self.snapshot = snapshot
        return snapshot

    def current(self) -> dict:
        with self.lock:
            return dict(self.snapshot)

    def policy(self) -> tuple[int, dict]:
        status, body = self.gateway.admin("GET", "/v1/admin/policy")
        if not isinstance(body, dict):
            return status or 502, {"error": "policy unavailable"}
        body.setdefault("allowlists", {})
        return status or 502, body

    def invoices(self) -> dict:
        return invoices_from_ledger(self.current().get("ledger") or {})

    def reputation(self) -> dict:
        status, policy = self.policy()
        denylist = policy.get("denylist") or [] if status == 200 else []
        return {"wallets": reputation_board(self.current().get("ledger") or {}, denylist, self.store.runs(200))}

    def workbench_call(self, payload: dict) -> dict:
        path = payload.get("path", "/api/hello")
        method = payload.get("method", "GET").upper()
        body = payload.get("body", "")
        started = time.time()
        status_doc = self.current().get("status") or {}
        wallet = status_doc.get("payment_wallet", "")
        headers = {"Accept": "application/json"}
        signed = bool(payload.get("sign", True))
        if signed:
            signature = sign_request(
                method=method,
                path=path,
                body=body,
                wallet=LAB_WALLET,
                quote_reference=payload.get("quote_reference", ""),
                expiry_unix=int(payload.get("expiry_unix", 0)),
                chain_id=int(payload.get("chain_id", 8453)),
                verifying_contract=wallet,
            )
            headers["X-Agent-Signature"] = signature
            headers["X-Agent-Wallet"] = LAB_WALLET
        if payload.get("tx_hash"):
            headers["X-Payment-Tx"] = payload["tx_hash"]
        if payload.get("quote_reference"):
            headers["X-Payment-Reference"] = payload["quote_reference"]
        status, response_body, response_headers = self.gateway.signed_call(method, path, headers, body)
        duration_ms = (time.time() - started) * 1000.0
        self.store.add_run(path, status, duration_ms, response_body, LAB_WALLET if signed else "")
        self.store.audit("operator", "workbench.call", {"path": path, "status": status})
        return {
            "status": status,
            "duration_ms": duration_ms,
            "body": response_body,
            "headers": response_headers,
            "wallet": LAB_WALLET if signed else "",
        }


PLANE = ControlPlane()


class Handler(BaseHTTPRequestHandler):
    def log_message(self, format: str, *args) -> None:  # noqa: A003
        return

    def _json(self, status: int, payload: dict | list) -> None:
        encoded = json.dumps(payload).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(encoded)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(encoded)

    def _read_json(self) -> dict:
        length = int(self.headers.get("Content-Length", "0") or "0")
        if length <= 0:
            return {}
        raw = self.rfile.read(length)
        try:
            data = json.loads(raw.decode("utf-8"))
        except json.JSONDecodeError:
            return {}
        return data if isinstance(data, dict) else {}

    def _licensed(self) -> bool:
        return bool(PLANE.license.status()["ok"])

    def _require_license(self) -> bool:
        if self._licensed():
            return True
        self._json(402, {"error": "evaluation ended", "hint": "Activate a commercial license."})
        return False

    def _static(self, path: str) -> None:
        relative = "index.html" if path in {"/", "/index.html"} else path.lstrip("/")
        target = (WEB / relative).resolve()
        if WEB not in target.parents and target != WEB:
            self._json(403, {"error": "forbidden"})
            return
        if not target.is_file():
            target = WEB / "index.html"
        content = target.read_bytes()
        types = {".html": "text/html", ".css": "text/css", ".js": "application/javascript", ".svg": "image/svg+xml"}
        self.send_response(200)
        self.send_header("Content-Type", types.get(target.suffix, "application/octet-stream"))
        self.send_header("Content-Length", str(len(content)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(content)

    def do_GET(self) -> None:  # noqa: N802
        parsed = urlparse(self.path)
        path = parsed.path
        query = parse_qs(parsed.query)
        if path == "/api/health":
            license_status = PLANE.license.status()
            self._json(200, {
                "ok": True,
                "product": PRODUCT,
                "version": __version__,
                "publisher": PUBLISHER,
                "author": AUTHOR,
                "contact": CONTACT,
                "license": license_status,
            })
            return
        if path == "/api/session":
            self._json(
                200,
                {
                    "product": PRODUCT,
                    "version": __version__,
                    "publisher": PUBLISHER,
                    "author": AUTHOR,
                    "contact": CONTACT,
                    "license": PLANE.license.status(),
                    "settings": PLANE.settings(),
                    "demo_license": issue_license("Synapse Lab", seats=10, days=365),
                },
            )
            return
        if path.startswith("/api/") and path not in OPEN_GET and not self._require_license():
            return
        if path == "/api/snapshot":
            self._json(200, PLANE.current())
            return
        if path == "/api/series":
            minutes = int(query.get("minutes", ["60"])[0])
            self._json(200, {"series": PLANE.store.series(minutes)})
            return
        if path == "/api/ledger":
            self._json(200, PLANE.current().get("ledger") or {})
            return
        if path == "/api/policy":
            status, body = PLANE.policy()
            self._json(status, body)
            return
        if path == "/api/quote":
            route = query.get("path", ["/api/hello"])[0]
            status, body = PLANE.gateway.get_json("/v1/quote?path=" + quote(route, safe="/"))
            self._json(status if status else 502, body if isinstance(body, dict) else {"error": "quote unavailable"})
            return
        if path == "/api/audit":
            self._json(200, {"events": PLANE.store.audit_log()})
            return
        if path == "/api/runs":
            self._json(200, {"runs": PLANE.store.runs()})
            return
        if path == "/api/alerts":
            self._json(200, {"alerts": PLANE.store.alerts(), "rules": PLANE.alert_rules()})
            return
        if path == "/api/invoices":
            self._json(200, PLANE.invoices())
            return
        if path == "/api/reputation":
            self._json(200, PLANE.reputation())
            return
        if path == "/api/export/ledger.csv":
            ledger = PLANE.current().get("ledger") or {}
            buffer = io.StringIO()
            writer = csv.writer(buffer)
            writer.writerow(["kind", "tx_hash", "wallet", "path", "amount", "status"])
            for item in ledger.get("pending", []):
                writer.writerow(["pending", item.get("tx_hash"), item.get("wallet"), item.get("path"), item.get("price_usdc"), item.get("status")])
            for item in ledger.get("verified", []):
                writer.writerow(["verified", item.get("tx_hash"), item.get("wallet"), item.get("path"), item.get("price_usdc"), "verified"])
            for item in ledger.get("refunds", []):
                writer.writerow(["refund", item.get("tx_hash"), item.get("wallet"), "", item.get("amount_usdc"), item.get("reason")])
            encoded = buffer.getvalue().encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "text/csv")
            self.send_header("Content-Disposition", "attachment; filename=synapse-ledger.csv")
            self.send_header("Content-Length", str(len(encoded)))
            self.end_headers()
            self.wfile.write(encoded)
            return
        if path == "/api/export/invoices.csv":
            invoices = PLANE.invoices()
            buffer = io.StringIO()
            writer = csv.writer(buffer)
            writer.writerow(["wallet", "calls", "gross_usdc", "refunds_usdc", "net_usdc"])
            for item in invoices.get("statements", []):
                writer.writerow([item["wallet"], item["calls"], item["gross_usdc"], item["refunds_usdc"], item["net_usdc"]])
            encoded = buffer.getvalue().encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "text/csv")
            self.send_header("Content-Disposition", "attachment; filename=synapse-invoices.csv")
            self.send_header("Content-Length", str(len(encoded)))
            self.end_headers()
            self.wfile.write(encoded)
            return
        if path.startswith("/api/"):
            self._json(404, {"error": "unknown api"})
            return
        self._static(path)

    def do_POST(self) -> None:  # noqa: N802
        path = urlparse(self.path).path
        payload = self._read_json()
        if path != "/api/license" and not self._require_license():
            return
        try:
            if path == "/api/license":
                self._json(200, PLANE.license.activate(payload.get("key", "")))
                return
            if path == "/api/settings":
                self._json(200, PLANE.update_settings(payload))
                return
            if path == "/api/alerts/rules":
                self._json(200, PLANE.update_alert_rules(payload))
                return
            if path == "/api/alerts/test":
                alert = {"severity": "info", "code": "test", "message": "Synapse Enterprise test page."}
                delivered = PLANE._deliver(alert)
                PLANE.store.add_alert("info", "test", alert["message"], delivered)
                self._json(200, {"delivered": delivered, "webhook_url": PLANE.alert_rules().get("webhook_url", "")})
                return
            if path == "/api/policy/deny":
                status, body = PLANE.gateway.admin("POST", "/v1/admin/denylist", {"wallet": payload.get("wallet", "")})
                PLANE.store.audit("operator", "policy.deny", payload)
                self._json(status if status else 502, body if isinstance(body, dict) else {"error": "deny failed"})
                return
            if path == "/api/policy/allow":
                status, body = PLANE.gateway.admin(
                    "POST",
                    "/v1/admin/allowlist",
                    {"wallet": payload.get("wallet", ""), "path_pattern": payload.get("path_pattern", "")},
                )
                PLANE.store.audit("operator", "policy.allow", payload)
                self._json(status if status else 502, body if isinstance(body, dict) else {"error": "allow failed"})
                return
            if path == "/api/workbench/call":
                self._json(200, PLANE.workbench_call(payload))
                return
        except Exception as error:  # noqa: BLE001
            self._json(400, {"error": str(error)})
            return
        self._json(404, {"error": "unknown api"})

    def do_DELETE(self) -> None:  # noqa: N802
        path = urlparse(self.path).path
        payload = self._read_json()
        if not self._require_license():
            return
        if path == "/api/policy/deny":
            status, body = PLANE.gateway.admin("DELETE", "/v1/admin/denylist", {"wallet": payload.get("wallet", "")})
            PLANE.store.audit("operator", "policy.undeny", payload)
            self._json(status if status else 502, body if isinstance(body, dict) else {"error": "remove failed"})
            return
        self._json(404, {"error": "unknown api"})


def main() -> None:
    host = os.environ.get("SYNAPSE_ENTERPRISE_HOST", "127.0.0.1")
    port = int(os.environ.get("SYNAPSE_ENTERPRISE_PORT", "8787"))
    server = ThreadingHTTPServer((host, port), Handler)
    print(f"{PRODUCT} {__version__} listening on http://{host}:{port}")
    print(f"Control  http://{host}:{port}/#/control")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        PLANE.stop.set()
        server.shutdown()


if __name__ == "__main__":
    main()
