# SynapseGateway overview

SynapseGateway is a C++20 reverse proxy. AI agents pay for API access with a stablecoin transfer (x402 / EIP-3009), prove an on-chain identity (ERC-8004), and reach an existing backend. The process also answers `GET /v1/auth` for Envoy, Traefik, and nginx, and `GET /mcp` for agent builders.

Start with the [README](README.md). After the process is listening, open `http://127.0.0.1:8080/`.

## Architecture

```text
[AI Agent]
   |  HTTP + x402 payment / ERC-8004 identity
   v
+-----------------------------------------------------------+
|                    SynapseGateway (C++20)                 |
|  HTTP router     Policy and auth      GatewayFilter       |
|  /  /health      EIP-3009 / ERC-8004  (3-phase hook)      |
|  /v1/status      denylist / allowlist                     |
|  /mcp /v1/auth                                            |
+----------+------------------+-----------------------------+
           |                  |
           v                  v
   Prometheus / OTLP    payment-state.json
           |
           +-- JSON-RPC --> Ethereum, Base, Arbitrum, Polygon, BNB Chain
           +-- optional --> Envoy / Traefik / nginx
```

## When to use it

| Use it when | Prefer another tool when |
| --- | --- |
| Agents should pay per call with USDC, USDT, or EURC, without a static API key per agent | Traffic is only human users with sessions, OAuth, or a fixed subscription |
| You want ERC-8004 identity, reputation, per-route policy, and prepaid credit at the gateway | A simple HTTP rate limiter is enough |
| You need a C++ reverse proxy or a `GET /v1/auth` decision in front of Envoy, Traefik, or nginx | Each microservice should own payment and identity itself |

## First run

```bash
python3 examples/demo_backend.py
./build/macos-clang-release/SynapseGateway check config/gateway.dev.toml
./build/macos-clang-release/SynapseGateway routes config/gateway.dev.toml
./build/macos-clang-release/SynapseGateway config/gateway.dev.toml
```

Then open `/`, `/v1/status`, and `/v1/quote?path=/api/hello`.

`check` validates the file and prints the CREATE2 collection address. It does not open a port.

## Public URLs

| Path | Purpose |
| --- | --- |
| `GET /` | Landing page |
| `GET /health` | Health |
| `GET /v1/status` | Runtime status |
| `GET /v1/quote?path=` | Price preview |
| `GET /openapi.json` | OpenAPI |
| `GET /.well-known/agent-card.json` | Agent card |
| `GET /mcp` | Route catalog |

Protected paths need `X-Agent-Signature` and `X-Agent-Wallet`.

## Configuration sketch

```toml
[server]
listen_address = "0.0.0.0"
listen_port = 8080

[blockchain]
payment_wallet_seed = "your-seed-here"

[[blockchain.networks]]
network = "base"
rpc_url = "https://mainnet.base.org"
enabled = true

[[endpoints]]
path_pattern = "/api/v1/.*"
price_usdc = 0.001
trust_threshold = 0.7
backend_url = "http://localhost:3000"
```

Supported networks: Ethereum, Base, Arbitrum, Polygon, BNB Chain.

## Repository

```text
SynapseGateway/
├── cmake/              Custom CMake modules
├── include/gateway/    Public headers
├── src/                Implementation. src/SynapseGateway.cpp is the entry point
├── tests/              GoogleTest binaries
├── config/             Example, development, and production TOML
├── examples/           Demo backend and smoke checks
├── sdk/                C++, Python, TypeScript, Java, C#, Lua clients
├── deploy/             systemd, Prometheus, Grafana
└── docs/               API, operations, deployment
```

## License

CTronik Studio software production. Ivan Rovano, ctronikstudio@gmail.com.

SynapseGateway is GPL-3.0-only free software. See [LICENSE.md](LICENSE.md) and [COPYRIGHT.md](COPYRIGHT.md). Synapse Enterprise is a separate paid product: [enterprise/LICENSE](enterprise/LICENSE). Distribution: <https://c-tronik.com/products/>.
