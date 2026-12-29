"""Offline license checks for the commercial suite.

CTronik Studio software production. Ivan Rovano, ctronikstudio@gmail.com.
"""

from __future__ import annotations

import hashlib
import hmac
import json
import time
from pathlib import Path

PRODUCT_SECRET = b"synapse-enterprise-commercial-2026"
TRIAL_SECONDS = 14 * 24 * 3600


def _sign(payload: str) -> str:
    return hmac.new(PRODUCT_SECRET, payload.encode("utf-8"), hashlib.sha256).hexdigest()[:20]


def issue_license(customer: str, seats: int = 5, days: int = 365) -> str:
    expires = int(time.time()) + days * 24 * 3600
    payload = f"{customer}|{seats}|{expires}"
    return f"SE-{payload}-{_sign(payload)}"


def parse_license(key: str) -> dict | None:
    if not key.startswith("SE-"):
        return None
    try:
        body, signature = key[3:].rsplit("-", 1)
        customer, seats, expires = body.split("|")
    except ValueError:
        return None
    if not hmac.compare_digest(signature, _sign(body)):
        return None
    expires_at = int(expires)
    return {
        "customer": customer,
        "seats": int(seats),
        "expires_at": expires_at,
        "valid": expires_at > time.time(),
        "kind": "commercial",
    }


class LicenseStore:
    def __init__(self, path: Path) -> None:
        self.path = path
        self.path.parent.mkdir(parents=True, exist_ok=True)
        self.state = self._load()

    def _load(self) -> dict:
        if self.path.exists():
            return json.loads(self.path.read_text(encoding="utf-8"))
        state = {"trial_started": int(time.time()), "license_key": ""}
        self._save(state)
        return state

    def _save(self, state: dict) -> None:
        self.path.write_text(json.dumps(state, indent=2), encoding="utf-8")
        self.state = state

    def activate(self, key: str) -> dict:
        parsed = parse_license(key.strip())
        if not parsed or not parsed["valid"]:
            raise ValueError("license key is invalid or expired")
        self.state["license_key"] = key.strip()
        self._save(self.state)
        return self.status()

    def status(self) -> dict:
        parsed = parse_license(self.state.get("license_key", ""))
        if parsed and parsed["valid"]:
            return {
                "ok": True,
                "kind": "commercial",
                "customer": parsed["customer"],
                "seats": parsed["seats"],
                "expires_at": parsed["expires_at"],
                "trial_remaining_seconds": 0,
            }
        started = int(self.state.get("trial_started", time.time()))
        remaining = max(0, TRIAL_SECONDS - (int(time.time()) - started))
        return {
            "ok": remaining > 0,
            "kind": "trial",
            "customer": "Evaluation",
            "seats": 1,
            "expires_at": started + TRIAL_SECONDS,
            "trial_remaining_seconds": remaining,
        }
