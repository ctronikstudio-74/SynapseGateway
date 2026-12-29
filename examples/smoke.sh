#!/usr/bin/env bash
# Probe the public SynapseGateway URLs. The process must already be listening.
set -euo pipefail

BASE="${1:-http://127.0.0.1:8080}"

echo "== GET ${BASE}/"
curl -fsS "${BASE}/" | head -n 20
echo
echo "== GET ${BASE}/health"
curl -fsS -i "${BASE}/health" | head -n 20
echo
echo "== GET ${BASE}/v1/status"
curl -fsS "${BASE}/v1/status"
echo
echo "== GET ${BASE}/v1/quote?path=/api/hello"
curl -fsS "${BASE}/v1/quote?path=/api/hello"
echo
echo "== GET ${BASE}/openapi.json"
curl -fsS "${BASE}/openapi.json" | head -c 400
echo
echo
echo "== GET ${BASE}/mcp"
curl -fsS "${BASE}/mcp"
echo
echo "== unsigned protected call (expect 401 and a hint)"
curl -sS -i "${BASE}/api/hello" | head -n 20
