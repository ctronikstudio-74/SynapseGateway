# SynapseGateway is a C++ gateway that lets an AI agent pay for an API with a stablecoin transfer, prove an ERC-8004 identity, and reach the existing backend. 
The sources and the project are released under GPL-3.0 and open-sources. This is a beta version -  work in progress....
www.ctronik.com for other info and tools.

BUILD FILES IN UPDATE AND WORK IN PROGRESS !! we are fixing build and docker files on some days.. please wait the 24 december for the release 1.0.0



<<<<<<< HEAD
SynapseGateway sits between AI agents and an existing HTTP API. Agents call the gateway. The gateway checks identity, reputation, and payment, then forwards the request to your backend. Your API stays as it is.

Version **0.3.0**. C++20. GPL-3.0-only.
=======

SYNAPSE AGENTIC GATEWAY :
## Features
>>>>>>> refs/remotes/origin/main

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

## What happens on a call

1. The agent signs the request (`X-Agent-Signature`, EIP-712 domain `AgentGateway` version `1`).
2. The gateway reads the wallet, checks the denylist, then identity and reputation on chain.
3. If the route has a price and the call is unpaid, the gateway answers **HTTP 402** with the amount, the collection wallet, and a quote.
4. The agent pays, retries with the transaction hash, and the gateway forwards the call to `backend_url`.
5. The backend sees the original request plus identity headers such as `X-Agent-Wallet` and `X-Agent-Reputation`.

Public routes that skip the signature:

| Path | Purpose |
| --- | --- |
| `GET /health` | Process and chain health |
| `GET /.well-known/agent-card.json` | Service card: routes, prices, wallet, networks |
| `GET /mcp` | Route catalog for agent builders |

A protected call still needs a valid signature and an identity NFT on the configured registry. The development file sets prices to zero so a first local run can skip payment. Registries in the sample files are placeholders: point them at real ERC-8004 contracts before expecting identity checks to succeed.

## Quick start with Docker

This is the shortest path. The first build compiles the C++ dependencies and takes a while.

```bash
git clone https://github.com/ctronikstudio-74/SynapseGateway.git
cd SynapseGateway
docker compose up --build
```

In another terminal:

```bash
curl -i http://127.0.0.1:8080/health
curl -s http://127.0.0.1:8080/.well-known/agent-card.json
curl -s http://127.0.0.1:8080/mcp
```

The gateway listens on **8080**. Prometheus metrics are on **9090**. Compose also starts Prometheus on **9091** and Grafana on **3000**.

To send traffic to an API on your machine:

```bash
# Linux
TARGET_API_URL=http://172.17.0.1:3000 docker compose up --build

# Docker Desktop
TARGET_API_URL=http://host.docker.internal:3000 docker compose up --build
```

`GET /health` returns 200 only when every enabled RPC answers. Sample RPC URLs need outbound network access.

## Quick start from source

You need a C++20 compiler, CMake 3.20+, and [vcpkg](https://github.com/microsoft/vcpkg).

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
./build/linux-gcc-release/SynapseGateway check config/gateway.dev.toml
./build/linux-gcc-release/SynapseGateway config/gateway.dev.toml
```

**macOS**

```bash
cmake --preset macos-clang-release
cmake --build --preset macos-clang-release
./build/macos-clang-release/SynapseGateway check config/gateway.dev.toml
./build/macos-clang-release/SynapseGateway config/gateway.dev.toml
```

**Windows (PowerShell)**

```powershell
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release
.\build\windows-msvc-release\SynapseGateway.exe check config\gateway.dev.toml
.\build\windows-msvc-release\SynapseGateway.exe config\gateway.dev.toml
```

`check` validates the file and prints the collection wallet. The process stays offline.

`config/gateway.dev.toml` listens on `127.0.0.1:8080` and forwards `/api/.*` to `http://localhost:3000`. Start that backend, or change `backend_url`, before calling a protected path.

Smoke checks:

```bash
curl -i http://127.0.0.1:8080/health
curl -s http://127.0.0.1:8080/.well-known/agent-card.json
curl -s http://127.0.0.1:8080/mcp
```

Tests:

```bash
ctest --preset linux-gcc-release
```

## A paid call

Price lives on each endpoint (`price_usdc`). Zero skips the chain payment. A positive price with no payment proof returns 402:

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
| [docs/funzionamento.md](docs/funzionamento.md) | Same flow, in Italian |
| [config/README.md](config/README.md) | TOML fields |
| [sdk/README.md](sdk/README.md) | Client libraries |
| [BUILD.md](BUILD.md) | Compiler and preset notes |

## License

GNU General Public License v3.0 only. See [LICENSE.md](LICENSE.md).

Production support and the enterprise distribution are listed with SynapseMFT and Synapse Firewall at <https://c-tronik.com/products/>.
