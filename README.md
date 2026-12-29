# SynapseGateway

SynapseGateway sits between AI agents and an HTTP API you already run. Agents call the gateway. The gateway checks identity, reputation, and payment, then forwards the request to your backend. Your API stays as it is.

Version 0.3.1. C++20. GPL-3.0-only. CTronik Studio software production.

```text
  AI agent                         Your API
     |                                 ^
     |  HTTPS + signature              |
     v                                 |
 +---+---------------------------------+---+
 |              SynapseGateway             |
 |  identity · reputation · x402 payment   |
 +---+------------------+------------------+
     |                  |
     | JSON-RPC         | metrics
     v                  v
  Base / Ethereum    Prometheus
  Arbitrum / ...
```

Use it when agents should pay per call with a stablecoin, prove an ERC-8004 identity, and reach a service you already run. Kong, Envoy, and nginx can stay in front: SynapseGateway also answers `GET /v1/auth` as the allow/deny decision for those proxies.

## Dashboard

Synapse Enterprise will be the commercial control panel for a running gateway. This is a prototype version, free and opensource to test the Synapse Gateway... To run the Synapse Enterprise App, Open `http://127.0.0.1:8787` after starting the real backend, the gateway, and the suite. 
See [enterprise/README.md](enterprise/README.md).

![Synapse Enterprise Control dashboard](docs/screenshots/dashboard-control.png)

![Policy Studio](docs/screenshots/dashboard-policy.png)

![Agent Workbench](docs/screenshots/dashboard-workbench.png)

![Reputation Board](docs/screenshots/dashboard-reputation.png)

![Alert Relay](docs/screenshots/dashboard-alerts.png)

![Ledger Desk](docs/screenshots/dashboard-ledger.png)

## What happens on a call

1. The agent signs the request (`X-Agent-Signature`, EIP-712 domain `AgentGateway` version `1`).
2. The gateway reads the wallet, checks the denylist, then identity and reputation on chain.
3. If the route has a price and the call is unpaid, the gateway answers **HTTP 402** with the amount, the collection wallet, and a quote.
4. The agent pays, retries with the transaction hash, and the gateway forwards the call to `backend_url`.
5. The backend sees the original request plus identity headers such as `X-Agent-Wallet` and `X-Agent-Reputation`.

Open `http://127.0.0.1:8080/` after start. That page lists the public URLs and the configured routes.

Public routes that skip the signature:

| Path | Purpose |
| --- | --- |
| `GET /` | Operator landing page. Send `Accept: application/json` for JSON |
| `GET /health` | Process and chain health |
| `GET /live` | Process is accepting requests. Docker healthcheck uses this path |
| `GET /ready` | Ready for paid traffic. Lab mode is ready without a live registry |
| `GET /v1/status` | Runtime status, routes, networks, collection wallet |
| `GET /v1/quote?path=/api/hello` | Price and trust threshold for a path, no signature |
| `GET /v1/ledger` | Pending, verified, and refundable payments |
| `GET /openapi.json` | OpenAPI document of this process |
| `GET /.well-known/agent-card.json` | Service card: routes, prices, wallet, networks |
| `GET /mcp` | Route catalog for agent builders |

A protected call still needs a valid signature. The development file sets `lab.enabled = true`, so identity, reputation, and well-formed payment hashes settle locally. Turn lab mode off and point the registries at real ERC-8004 contracts before production.

Error responses keep the `error` field and add a `hint` that says what to send next. Every response carries `X-Request-Id`.

## First local run

You need a C++20 compiler, CMake 3.20+, and [vcpkg](https://github.com/microsoft/vcpkg). After the binary exists:

```bash
# terminal 1: the API the gateway will call
python3 examples/demo_backend.py

# terminal 2: validate, list routes, start
./build/macos-clang-release/SynapseGateway check config/gateway.dev.toml
./build/macos-clang-release/SynapseGateway routes config/gateway.dev.toml
./build/macos-clang-release/SynapseGateway config/gateway.dev.toml
```

Then:

```bash
curl -s http://127.0.0.1:8080/
curl -s http://127.0.0.1:8080/v1/status
bash examples/smoke.sh
pip install eth-account
python3 examples/demo_agent.py
```

`SynapseGateway --help` prints every command. With no argument the process reads `config/gateway.dev.toml`. `check --online` pings RPC and backends. `ledger` prints `data/payment-state.json`. `import-openapi` prints `[[endpoints]]` from `openapi.backend_document`.

The development file listens on `127.0.0.1:8080` with lab mode on. Start the demo backend, or change `backend_url`, before calling a protected path.

## Quick start with Docker

The first build compiles the C++ dependencies and takes a while.

```bash
git clone https://github.com/ctronikstudio-74/SynapseGateway.git
cd SynapseGateway
docker compose up --build
```

In another terminal:

```bash
curl -s http://127.0.0.1:8080/
curl -i http://127.0.0.1:8080/health
curl -s http://127.0.0.1:8080/v1/status
```

The gateway listens on **8080**. Prometheus metrics are on **9090**. Compose also starts Prometheus on **9091** and Grafana on **3000**. Grafana occupies host port 3000, so a local demo backend on 3000 needs another port when Compose is running.

To send traffic to an API on your machine:

```bash
# Linux
TARGET_API_URL=http://172.17.0.1:3000 docker compose up --build

# Docker Desktop
TARGET_API_URL=http://host.docker.internal:3000 docker compose up --build
```

`GET /health` returns 200 only when every enabled RPC answers. Sample RPC URLs need outbound network access.

## Quick start from source

```bash
git clone https://github.com/microsoft/vcpkg.git
./vcpkg/bootstrap-vcpkg.sh          # Windows: .\vcpkg\bootstrap-vcpkg.bat
export VCPKG_ROOT="$PWD/vcpkg"      # Windows: $env:VCPKG_ROOT = "$PWD\vcpkg"

git clone https://github.com/ctronikstudio-74/SynapseGateway.git
cd SynapseGateway
```

**Linux**

```bash
cmake --preset linux-gcc-release
cmake --build --preset linux-gcc-release
./build/linux-gcc-release/SynapseGateway --help
```

**macOS**

```bash
cmake --preset macos-clang-release
cmake --build --preset macos-clang-release
./build/macos-clang-release/SynapseGateway --help
```

**Windows (PowerShell)**

```powershell
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release
.\build\windows-msvc-release\SynapseGateway.exe --help
```

`check` validates the file and prints the collection wallet. The process stays offline.

Tests:

```bash
ctest --preset macos-clang-release
```

## Commands

| Command | Effect |
| --- | --- |
| `SynapseGateway [config.toml]` | Start the proxy |
| `SynapseGateway check [config.toml]` | Validate the file, print the collection wallet |
| `SynapseGateway routes [config.toml]` | Print paths, prices, trust, backends |
| `SynapseGateway healthcheck [port]` | Probe `GET /health` on localhost |
| `SynapseGateway --help` | Usage |
| `SynapseGateway --version` | Version |

## A paid call

Price lives on each endpoint (`price_usdc`). Zero skips the chain payment. Preview the price without signing:

```bash
curl -s "http://127.0.0.1:8080/v1/quote?path=/api/v1/chat"
```

A positive price with no payment proof returns 402:

```bash
curl -i http://127.0.0.1:8080/api/v1/chat \
  -H "X-Agent-Signature: <eip-712-signature>" \
  -H "X-Agent-Wallet: 0xYourAgentWallet"
```

The body includes `payTo`, `amount`, `network`, and `transaction_reference`. The agent pays that quote, then retries:

```bash
curl -i http://127.0.0.1:8080/api/v1/chat \
  -H "X-Agent-Signature: <eip-712-signature>" \
  -H "X-Agent-Wallet: 0xYourAgentWallet" \
  -H "X-Payment-Tx: 0x..." \
  -H "X-Payment-Reference: txref-..."
```

`x-402-payment` and `PAYMENT-SIGNATURE` are accepted as aliases of `X-Payment-Tx`. Clients in [`sdk/`](sdk/README.md) sign and retry for C++, Python, TypeScript, Java, C#, and Lua.

## Put it in front of your API

Point agents at SynapseGateway. Point SynapseGateway at your API:

```toml
[[endpoints]]
path_pattern = "/api/v1/.*"
price_usdc = 0.001
trust_threshold = 0.7
backend_url = "http://localhost:3000"
```

Or keep nginx, Traefik, or Envoy as the public edge and ask SynapseGateway only for the decision:

```text
Agent → nginx / Traefik / Envoy → /v1/auth on SynapseGateway
                              ↘ your API, if the decision is 200
```

Details: [docs/features.md](docs/features.md).

## Configuration

| File | Use |
| --- | --- |
| [`config/gateway.dev.toml`](config/gateway.dev.toml) | Local run, free routes, backend on port 3000 |
| [`config/gateway.example.toml`](config/gateway.example.toml) | Every field, commented |
| [`config/gateway.prod.toml`](config/gateway.prod.toml) | Production template, values from the environment |

`${NAME}` in the TOML is replaced from the environment. After load, these variables overlay the file:

| Variable | Effect |
| --- | --- |
| `PORT` | Listen port |
| `TARGET_API_URL` | Backend URL for every route |
| `MERCHANT_WALLET` | Collection address |
| `RPC_URL` | RPC of the first enabled network |
| `PRICE_PER_CALL_USDC` | Price of every route |
| `MIN_REPUTATION_SCORE` | Trust threshold. `70` means `0.70` |

`blockchain.erc8004_abi` is `mock` (lab registry ABI) or `standard` (`ownerOf`, `tokenURI`, `getSummary`).

The collection wallet is derived with CREATE2 from `payment_wallet_seed`. Keep the seed out of git. Refunds and EIP-3009 collection need `blockchain.treasury_private_key`.

## Documentation

| Document | Contents |
| --- | --- |
| [docs/features.md](docs/features.md) | Request path, payments, refunds, filters, MCP |
| [docs/api.md](docs/api.md) | Headers, 402 body, status codes, curl |
| [docs/deployment.md](docs/deployment.md) | Build, Docker, systemd, Prometheus |
| [docs/how-it-work.md](docs/how-it-work.md) | Same flow, in Italian |
| [config/README.md](config/README.md) | TOML fields |
| [sdk/README.md](sdk/README.md) | Client libraries |
| [examples/README.md](examples/README.md) | Demo backend and smoke checks |
| [COPYRIGHT.md](COPYRIGHT.md) | CTronik Studio production mark, author, and license split |
| [enterprise/README.md](enterprise/README.md) | Paid control plane: Control, Policy Studio, Ledger Desk, Workbench |
| [enterprise/LICENSE](enterprise/LICENSE) | Commercial license for Synapse Enterprise |
| [BUILD.md](BUILD.md) | Compiler and preset notes |

## License

CTronik Studio software production. Author: Ivan Rovano. Reference: ctronikstudio@gmail.com.

SynapseGateway, the SDK, examples, and documentation outside `enterprise/` are free software under the GNU General Public License v3.0 only. See [LICENSE.md](LICENSE.md) and [COPYRIGHT.md](COPYRIGHT.md).

Synapse Enterprise in `enterprise/` is a separate paid product under the CTronik Studio commercial license. See [enterprise/LICENSE](enterprise/LICENSE). Buying or evaluating that suite does not change the GPL rights in the gateway.

Production support and the enterprise distribution are listed with SynapseMFT and Synapse Firewall at <https://c-tronik.com/products/>.

This is a beta version. Other tools: [www.ctronik.com](https://www.ctronik.com).
