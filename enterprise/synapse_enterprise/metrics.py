"""Parse Prometheus text exposition from SynapseGateway.

CTronik Studio software production. Ivan Rovano, ctronikstudio@gmail.com.
"""

from __future__ import annotations


def parse_prometheus(text: str) -> dict[str, float]:
    totals: dict[str, float] = {}
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if " " not in line:
            continue
        name, value = line.rsplit(" ", 1)
        metric = name.split("{", 1)[0]
        try:
            number = float(value)
        except ValueError:
            continue
        totals[metric] = totals.get(metric, 0.0) + number
        totals[name] = number
    return totals


def metric(totals: dict[str, float], name: str) -> float:
    return float(totals.get(name, 0.0))
