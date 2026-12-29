"""Derived commercial views over gateway ledger, policy, and samples.

CTronik Studio software production. Ivan Rovano, ctronikstudio@gmail.com.
"""

from __future__ import annotations

from collections import defaultdict


def _wallet(item: dict) -> str:
    return str(item.get("wallet") or item.get("wallet_address") or "").lower()


def invoices_from_ledger(ledger: dict) -> dict:
    wallets: dict[str, dict] = {}
    for item in ledger.get("verified") or []:
        wallet = _wallet(item)
        if not wallet:
            continue
        row = wallets.setdefault(wallet, {"wallet": wallet, "calls": 0, "gross_usdc": 0.0, "refunds_usdc": 0.0, "paths": {}})
        row["calls"] += 1
        amount = float(item.get("price_usdc") or 0.0)
        row["gross_usdc"] += amount
        path = str(item.get("path") or item.get("endpoint_path") or "")
        row["paths"][path] = row["paths"].get(path, 0) + 1
    for item in ledger.get("refunds") or []:
        wallet = _wallet(item)
        if not wallet:
            continue
        row = wallets.setdefault(wallet, {"wallet": wallet, "calls": 0, "gross_usdc": 0.0, "refunds_usdc": 0.0, "paths": {}})
        row["refunds_usdc"] += float(item.get("amount_usdc") or 0.0)
    statements = []
    gross = 0.0
    refunds = 0.0
    for row in wallets.values():
        row["net_usdc"] = row["gross_usdc"] - row["refunds_usdc"]
        row["paths"] = [{"path": path, "calls": count} for path, count in sorted(row["paths"].items())]
        statements.append(row)
        gross += row["gross_usdc"]
        refunds += row["refunds_usdc"]
    statements.sort(key=lambda item: item["net_usdc"], reverse=True)
    return {
        "wallets": len(statements),
        "gross_usdc": gross,
        "refunds_usdc": refunds,
        "net_usdc": gross - refunds,
        "statements": statements,
    }


def reputation_board(ledger: dict, denylist: list[str], runs: list[dict]) -> list[dict]:
    denied = {wallet.lower() for wallet in denylist}
    rows: dict[str, dict] = {}

    def ensure(wallet: str) -> dict:
        key = wallet.lower()
        return rows.setdefault(
            key,
            {
                "wallet": key,
                "verified": 0,
                "pending": 0,
                "refunds": 0,
                "runs": 0,
                "errors": 0,
                "denied": key in denied,
                "score": 50,
                "recommendation": "watch",
            },
        )

    for item in ledger.get("verified") or []:
        wallet = _wallet(item)
        if wallet:
            ensure(wallet)["verified"] += 1
    for item in ledger.get("pending") or []:
        wallet = _wallet(item)
        if wallet:
            ensure(wallet)["pending"] += 1
    for item in ledger.get("refunds") or []:
        wallet = _wallet(item)
        if wallet:
            ensure(wallet)["refunds"] += 1
    for run in runs:
        wallet = str(run.get("wallet") or "").lower()
        if not wallet:
            continue
        row = ensure(wallet)
        row["runs"] += 1
        if int(run.get("status") or 0) >= 400:
            row["errors"] += 1
    for wallet in denied:
        ensure(wallet)

    board = []
    for row in rows.values():
        score = 50 + min(40, row["verified"] * 8) + min(10, row["runs"])
        score -= row["refunds"] * 18
        score -= row["errors"] * 6
        if row["denied"]:
            score = 0
        row["score"] = max(0, min(100, score))
        if row["denied"]:
            row["recommendation"] = "blocked"
        elif row["refunds"] >= 2 or row["score"] < 30:
            row["recommendation"] = "deny"
        elif row["score"] >= 70:
            row["recommendation"] = "trust"
        else:
            row["recommendation"] = "watch"
        board.append(row)
    board.sort(key=lambda item: (item["denied"], -item["score"], item["wallet"]))
    return board


def evaluate_alerts(snapshot: dict, previous: dict | None, rules: dict) -> list[dict]:
    alerts: list[dict] = []
    metrics = snapshot.get("metrics") or {}
    ledger = snapshot.get("ledger") or {}
    if snapshot.get("live_status") != 200:
        alerts.append({"severity": "critical", "code": "live_down", "message": "Gateway liveness probe failed."})
    if snapshot.get("ready_status") != 200:
        alerts.append({"severity": "critical", "code": "ready_down", "message": "Gateway is not ready for paid traffic."})
    if snapshot.get("health_status") not in {200, None} and snapshot.get("ok"):
        alerts.append({"severity": "warning", "code": "health_degraded", "message": "One or more networks report unhealthy."})
    latency = float(metrics.get("avg_latency_ms") or 0.0)
    latency_limit = float(rules.get("latency_ms", 250))
    if latency > latency_limit:
        alerts.append({
            "severity": "warning",
            "code": "latency_high",
            "message": f"Average latency {latency:.1f} ms exceeds {latency_limit:.0f} ms.",
        })
    errors = float(metrics.get("errors") or 0.0)
    previous_errors = float(((previous or {}).get("metrics") or {}).get("errors") or 0.0)
    error_burst = float(rules.get("error_burst", 5))
    if errors - previous_errors >= error_burst:
        alerts.append({
            "severity": "warning",
            "code": "error_burst",
            "message": f"Error counter rose by {errors - previous_errors:.0f} since the last scrape.",
        })
    refunds = len(ledger.get("refunds") or [])
    refund_limit = int(rules.get("refund_limit", 1))
    if refunds >= refund_limit:
        alerts.append({
            "severity": "warning",
            "code": "refunds_open",
            "message": f"{refunds} refundable payments are waiting on the ledger.",
        })
    if not snapshot.get("ok"):
        alerts.append({
            "severity": "critical",
            "code": "gateway_unreachable",
            "message": snapshot.get("error") or "Gateway status is unavailable.",
        })
    return alerts


def default_alert_rules() -> dict:
    return {
        "latency_ms": 250,
        "error_burst": 5,
        "refund_limit": 1,
        "webhook_url": "",
        "cooldown_seconds": 60,
    }
