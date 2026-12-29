"""HTTP client for a running SynapseGateway.

CTronik Studio software production. Ivan Rovano, ctronikstudio@gmail.com.
"""

from __future__ import annotations

import json
import urllib.error
import urllib.request
from typing import Any


class GatewayClient:
    def __init__(self, base_url: str, metrics_url: str, admin_token: str = "") -> None:
        self.base_url = base_url.rstrip("/")
        self.metrics_url = metrics_url.rstrip("/")
        self.admin_token = admin_token

    def _request(
        self,
        url: str,
        method: str = "GET",
        body: dict | None = None,
        headers: dict[str, str] | None = None,
        timeout: float = 4.0,
    ) -> tuple[int, str, dict[str, str]]:
        data = None if body is None else json.dumps(body).encode("utf-8")
        request = urllib.request.Request(url, data=data, method=method)
        request.add_header("Accept", "application/json")
        if body is not None:
            request.add_header("Content-Type", "application/json")
        for key, value in (headers or {}).items():
            request.add_header(key, value)
        try:
            with urllib.request.urlopen(request, timeout=timeout) as response:
                payload = response.read().decode("utf-8", errors="replace")
                return response.status, payload, dict(response.headers)
        except urllib.error.HTTPError as error:
            payload = error.read().decode("utf-8", errors="replace")
            return error.code, payload, dict(error.headers)
        except Exception as error:  # noqa: BLE001
            return 0, str(error), {}

    def get_json(self, path: str) -> tuple[int, Any]:
        status, payload, _ = self._request(self.base_url + path)
        try:
            return status, json.loads(payload) if payload else {}
        except json.JSONDecodeError:
            return status, {"raw": payload}

    def get_text(self, url: str) -> tuple[int, str]:
        status, payload, _ = self._request(url)
        return status, payload

    def admin(self, method: str, path: str, body: dict | None = None) -> tuple[int, Any]:
        headers = {}
        if self.admin_token:
            headers["Authorization"] = f"Bearer {self.admin_token}"
            headers["X-Admin-Token"] = self.admin_token
        status, payload, _ = self._request(self.base_url + path, method=method, body=body, headers=headers)
        try:
            return status, json.loads(payload) if payload else {}
        except json.JSONDecodeError:
            return status, {"raw": payload}

    def signed_call(self, method: str, path: str, headers: dict[str, str], body: str = "") -> tuple[int, str, dict[str, str]]:
        data = body.encode("utf-8") if body else None
        request = urllib.request.Request(self.base_url + path, data=data, method=method)
        for key, value in headers.items():
            request.add_header(key, value)
        try:
            with urllib.request.urlopen(request, timeout=15.0) as response:
                return response.status, response.read().decode("utf-8", errors="replace"), dict(response.headers)
        except urllib.error.HTTPError as error:
            return error.code, error.read().decode("utf-8", errors="replace"), dict(error.headers)
        except Exception as error:  # noqa: BLE001
            return 0, str(error), {}
