import json
import tempfile
import time
import unittest
from pathlib import Path

from synapse_enterprise.analytics import evaluate_alerts, invoices_from_ledger, reputation_board
from synapse_enterprise.license import LicenseStore, issue_license, parse_license
from synapse_enterprise.metrics import parse_prometheus
from synapse_enterprise.store import Store


class LicenseTest(unittest.TestCase):
    def test_issue_and_parse(self):
        key = issue_license("Acme", seats=3, days=30)
        parsed = parse_license(key)
        self.assertIsNotNone(parsed)
        self.assertTrue(parsed["valid"])
        self.assertEqual(parsed["customer"], "Acme")

    def test_trial_then_activate(self):
        with tempfile.TemporaryDirectory() as folder:
            store = LicenseStore(Path(folder) / "license.json")
            self.assertEqual(store.status()["kind"], "trial")
            status = store.activate(issue_license("Acme"))
            self.assertEqual(status["kind"], "commercial")


class MetricsTest(unittest.TestCase):
    def test_parse_counters(self):
        text = """
# HELP gateway_requests_total requests
gateway_requests_total{endpoint="/api/hello",status="200"} 4
gateway_requests_total{endpoint="/live",status="200"} 2
gateway_errors_total{error_type="backend_timeout"} 1
"""
        totals = parse_prometheus(text)
        self.assertEqual(totals["gateway_requests_total"], 6)
        self.assertEqual(totals["gateway_errors_total"], 1)


class StoreTest(unittest.TestCase):
    def test_sample_and_audit(self):
        with tempfile.TemporaryDirectory() as folder:
            store = Store(Path(folder) / "enterprise.db")
            store.add_sample({
                "ts": int(time.time()), "live": 1, "ready": 1, "health": 1, "in_flight": 0,
                "requests": 3, "errors": 0, "payments": 0, "amount": 0,
                "latency_sum": 0.1, "latency_count": 2,
            })
            store.audit("operator", "policy.deny", {"wallet": "0xabc"})
            store.add_alert("warning", "latency_high", "slow", False)
            self.assertEqual(len(store.series(minutes=60)), 1)
            self.assertEqual(store.audit_log()[0]["action"], "policy.deny")
            self.assertEqual(store.alerts()[0]["code"], "latency_high")
            json.dumps(store.audit_log())


class AnalyticsTest(unittest.TestCase):
    def test_invoices_and_reputation(self):
        ledger = {
            "verified": [
                {"wallet": "0xabc", "path": "/api/hello", "price_usdc": 0.02},
                {"wallet": "0xabc", "path": "/api/hello", "price_usdc": 0.02},
            ],
            "pending": [],
            "refunds": [{"wallet": "0xdef", "amount_usdc": 0.05, "reason": "backend"}],
        }
        invoices = invoices_from_ledger(ledger)
        self.assertEqual(invoices["wallets"], 2)
        self.assertAlmostEqual(invoices["gross_usdc"], 0.04)
        board = reputation_board(ledger, ["0xdef"], [{"wallet": "0xabc", "status": 200}])
        scores = {row["wallet"]: row for row in board}
        self.assertEqual(scores["0xdef"]["recommendation"], "blocked")
        self.assertGreater(scores["0xabc"]["score"], scores["0xdef"]["score"])

    def test_alert_rules(self):
        snapshot = {
            "ok": True,
            "live_status": 200,
            "ready_status": 503,
            "health_status": 200,
            "metrics": {"avg_latency_ms": 10, "errors": 0},
            "ledger": {"refunds": []},
        }
        alerts = evaluate_alerts(snapshot, None, {"latency_ms": 250, "error_burst": 5, "refund_limit": 1})
        self.assertTrue(any(item["code"] == "ready_down" for item in alerts))


if __name__ == "__main__":
    unittest.main()
