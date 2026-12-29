"""SQLite history for samples, audit, and workbench runs.

CTronik Studio software production. Ivan Rovano, ctronikstudio@gmail.com.
"""

from __future__ import annotations

import json
import sqlite3
import time
from pathlib import Path


class Store:
    def __init__(self, path: Path) -> None:
        self.path = path
        self.path.parent.mkdir(parents=True, exist_ok=True)
        self._init()

    def _connect(self) -> sqlite3.Connection:
        connection = sqlite3.connect(self.path)
        connection.row_factory = sqlite3.Row
        return connection

    def _init(self) -> None:
        with self._connect() as db:
            db.executescript(
                """
                CREATE TABLE IF NOT EXISTS samples (
                    ts INTEGER PRIMARY KEY,
                    live INTEGER,
                    ready INTEGER,
                    health INTEGER,
                    in_flight INTEGER,
                    requests REAL,
                    errors REAL,
                    payments REAL,
                    amount REAL,
                    latency_sum REAL,
                    latency_count REAL
                );
                CREATE TABLE IF NOT EXISTS audit (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    ts INTEGER,
                    actor TEXT,
                    action TEXT,
                    detail TEXT
                );
                CREATE TABLE IF NOT EXISTS runs (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    ts INTEGER,
                    path TEXT,
                    status INTEGER,
                    duration_ms REAL,
                    body TEXT
                );
                CREATE TABLE IF NOT EXISTS settings (
                    key TEXT PRIMARY KEY,
                    value TEXT
                );
                CREATE TABLE IF NOT EXISTS alerts (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    ts INTEGER,
                    severity TEXT,
                    code TEXT,
                    message TEXT,
                    delivered INTEGER
                );
                """
            )
            columns = {row[1] for row in db.execute("PRAGMA table_info(runs)").fetchall()}
            if "wallet" not in columns:
                db.execute("ALTER TABLE runs ADD COLUMN wallet TEXT")

    def add_sample(self, sample: dict) -> None:
        with self._connect() as db:
            db.execute(
                """
                INSERT OR REPLACE INTO samples
                (ts, live, ready, health, in_flight, requests, errors, payments, amount, latency_sum, latency_count)
                VALUES (:ts, :live, :ready, :health, :in_flight, :requests, :errors, :payments, :amount, :latency_sum, :latency_count)
                """,
                sample,
            )
            cutoff = int(time.time()) - 7 * 24 * 3600
            db.execute("DELETE FROM samples WHERE ts < ?", (cutoff,))

    def series(self, minutes: int = 60) -> list[dict]:
        cutoff = int(time.time()) - minutes * 60
        with self._connect() as db:
            rows = db.execute("SELECT * FROM samples WHERE ts >= ? ORDER BY ts", (cutoff,)).fetchall()
        return [dict(row) for row in rows]

    def audit(self, actor: str, action: str, detail: dict | str) -> None:
        payload = detail if isinstance(detail, str) else json.dumps(detail)
        with self._connect() as db:
            db.execute(
                "INSERT INTO audit (ts, actor, action, detail) VALUES (?, ?, ?, ?)",
                (int(time.time()), actor, action, payload),
            )

    def audit_log(self, limit: int = 80) -> list[dict]:
        with self._connect() as db:
            rows = db.execute("SELECT * FROM audit ORDER BY id DESC LIMIT ?", (limit,)).fetchall()
        return [dict(row) for row in rows]

    def add_run(self, path: str, status: int, duration_ms: float, body: str, wallet: str = "") -> None:
        with self._connect() as db:
            db.execute(
                "INSERT INTO runs (ts, path, status, duration_ms, body, wallet) VALUES (?, ?, ?, ?, ?, ?)",
                (int(time.time()), path, status, duration_ms, body[:4000], wallet),
            )

    def runs(self, limit: int = 40) -> list[dict]:
        with self._connect() as db:
            rows = db.execute("SELECT * FROM runs ORDER BY id DESC LIMIT ?", (limit,)).fetchall()
        return [dict(row) for row in rows]

    def set_setting(self, key: str, value: str) -> None:
        with self._connect() as db:
            db.execute("INSERT OR REPLACE INTO settings (key, value) VALUES (?, ?)", (key, value))

    def settings(self) -> dict[str, str]:
        with self._connect() as db:
            rows = db.execute("SELECT key, value FROM settings").fetchall()
        return {row["key"]: row["value"] for row in rows}

    def add_alert(self, severity: str, code: str, message: str, delivered: bool) -> None:
        with self._connect() as db:
            db.execute(
                "INSERT INTO alerts (ts, severity, code, message, delivered) VALUES (?, ?, ?, ?, ?)",
                (int(time.time()), severity, code, message, 1 if delivered else 0),
            )

    def alerts(self, limit: int = 80) -> list[dict]:
        with self._connect() as db:
            rows = db.execute("SELECT * FROM alerts ORDER BY id DESC LIMIT ?", (limit,)).fetchall()
        return [dict(row) for row in rows]

    def last_alert_ts(self, code: str) -> int:
        with self._connect() as db:
            row = db.execute("SELECT ts FROM alerts WHERE code = ? ORDER BY id DESC LIMIT 1", (code,)).fetchone()
        return int(row["ts"]) if row else 0
