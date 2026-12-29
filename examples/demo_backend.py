#!/usr/bin/env python3
"""Minimal backend for a first SynapseGateway run.

Listens on 127.0.0.1:3000 and echoes the path plus the identity headers the
gateway adds after a successful check. Start this before the gateway when
config/gateway.dev.toml still points backend_url at http://localhost:3000.
"""

from __future__ import annotations

import json
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer


HOST = "127.0.0.1"
PORT = 3000
IDENTITY_HEADERS = (
    "X-Agent-Wallet",
    "X-Agent-Identity-Token",
    "X-Agent-Identity-Type",
    "X-Agent-Reputation",
    "X-Agent-Network",
    "X-Agent-Requests",
    "X-Request-Id",
)


class DemoHandler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def _send(self) -> None:
        length = int(self.headers.get("Content-Length", "0") or "0")
        body = self.rfile.read(length).decode("utf-8", errors="replace") if length else ""
        payload = {
            "ok": True,
            "service": "synapse-demo-backend",
            "method": self.command,
            "path": self.path,
            "body": body,
            "agent": {name: self.headers.get(name, "") for name in IDENTITY_HEADERS},
        }
        encoded = json.dumps(payload, indent=2).encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(encoded)))
        self.end_headers()
        self.wfile.write(encoded)

    def do_GET(self) -> None:  # noqa: N802
        self._send()

    def do_POST(self) -> None:  # noqa: N802
        self._send()

    def do_PUT(self) -> None:  # noqa: N802
        self._send()

    def log_message(self, format: str, *args) -> None:  # noqa: A003
        print("[demo-backend]", format % args)


def main() -> None:
    server = ThreadingHTTPServer((HOST, PORT), DemoHandler)
    print(f"Demo backend listening on http://{HOST}:{PORT}")
    print("Leave this process running, then start SynapseGateway.")
    server.serve_forever()


if __name__ == "__main__":
    main()
