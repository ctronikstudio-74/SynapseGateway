# AgentGW

Reverse proxy C++20 per la **Machine Economy**: monetizza API e tool MCP con **x402** (HTTP 402) e filtra i caller tramite identità/reputazione **ERC-8004**.

## Cosa fa

1. Un agente chiama la tua API.
2. AgentGW risponde `402 Payment Required` con header `PAYMENT-REQUIRED` (x402 v2, USDC su Base).
3. L’agente firma e ritenta con `PAYMENT-SIGNATURE`.
4. In `devMode` il payload viene validato strutturalmente e la richiesta è inoltrata all’upstream. In produzione va collegato un facilitator on-chain (EIP-3009).

## Build (Windows / Linux / macOS)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

L’eseguibile dei test va lanciato dalla root del repo (legge `examples/agent-card-agentgw.json`).

```bash
./build/agentgw --config config.example.json
```

Health check: `GET http://127.0.0.1:4020/health`  
Agent Card: `GET http://127.0.0.1:4020/.well-known/agent-registration.json`

## Pitch clienti

Apri `presentazione/index.html` nel browser (frecce tastiera o click).
