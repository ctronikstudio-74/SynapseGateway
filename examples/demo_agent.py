#!/usr/bin/env python3
"""Signed first call against a lab-mode SynapseGateway.

Uses the Hardhat account derived from the development seed. The gateway must
be running with lab.enabled = true, which config/gateway.dev.toml sets.
Install the signer with: pip install eth-account
"""

from __future__ import annotations

import json
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "sdk" / "python"))

from synapse_gateway.signer import EthAccountSigner  # noqa: E402

GATEWAY = "http://127.0.0.1:8080"
PATH = "/api/hello"
PRIVATE_KEY = "0xac0974bec39a17e36ba4a6b4d238ff944bacb478cbed5efcae784d7bf4f2ff80"
WALLET = "0xf39Fd6e51aad88F6F4ce6aB8827279cffFb92266"
CHAIN_ID = 8453


def get_json(url: str) -> dict:
    with urllib.request.urlopen(url, timeout=5) as response:
        return json.loads(response.read().decode("utf-8"))


def main() -> int:
    status = get_json(f"{GATEWAY}/v1/status")
    wallet = status.get("payment_wallet") or status.get("wallet") or ""
    if not wallet:
        print("GET /v1/status did not include the collection wallet", file=sys.stderr)
        return 1
    signer = EthAccountSigner(PRIVATE_KEY)
    signature = signer.sign(
        method="GET",
        path=PATH,
        body="",
        wallet=WALLET,
        quote_reference="",
        expiry_unix=0,
        chain_id=CHAIN_ID,
        verifying_contract=wallet,
    )
    request = urllib.request.Request(
        f"{GATEWAY}{PATH}",
        headers={
            "X-Agent-Signature": signature,
            "X-Agent-Wallet": WALLET,
            "Accept": "application/json",
        },
        method="GET",
    )
    try:
        with urllib.request.urlopen(request, timeout=10) as response:
            print(response.status)
            print(response.read().decode("utf-8"))
            return 0
    except urllib.error.HTTPError as error:
        print(error.code)
        print(error.read().decode("utf-8"))
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
