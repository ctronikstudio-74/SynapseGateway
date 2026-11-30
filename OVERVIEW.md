SynapseGateway
SynapseGateway is a C++ gateway/reverse proxy that enables AI agents to pay for API access via stablecoin transfers (x402 / EIP-3009), prove on-chain identity (ERC-8004), and reach existing backends without modifying application code. It also exposes GET /v1/auth for integration with external ingress/proxies (ext_authz, ForwardAuth, auth_request) and /mcp to expose active routes to agent builders.   
OVERVIEW.txt

Architecture
Plaintext
  [AI Agent]
      │  HTTP + x402 Payment / ERC-8004 Identity
      ▼
┌───────────────────────────────────────────────────────────┐
│                    SynapseGateway (C++20)                 │
│  ┌─────────────┐  ┌───────────────┐  ┌─────────────────┐  │
│  │ HTTP Router │─▶│ Policy & Auth │─▶│ GatewayFilter   │  │
│  │ /api/* /mcp │  │ EIP-3009 /    │  │ (3-phase hook)  │  │
│  │ /v1/auth    │  │ ERC-8004 /    │  └────────┬────────┘  │
│  └──────┬──────┘  │ Denylist/ACL  │           │           │
│         │         └───────┬───────┘           ▼           │
│         │                 │            [Backend API]      │
│         ▼                 ▼                               │
│  [Prometheus / OTLP / payment-state.json]                 │
└─────────┬─────────────────┬───────────────────────────────┘
          │                 │ RPC / CREATE2
          ▼                 ▼
  [Envoy / Traefik /   [Ethereum, Base, Arbitrum,
   nginx ingress]       Polygon, BNB Chain]
   
OVERVIEW.txt

When to use vs. when not to use
When to use	When not to use
You monetize APIs or tools exposed to autonomous AI agents with stablecoin micropayments (USDC, USDT, EURC) without managing static API keys per individual agent.	Traffic comes only from human users authenticated with web sessions, OAuth/OIDC, or traditional fixed subscriptions.
You want to verify ERC-8004 reputation or identity thresholds, per-endpoint policies, and prepaid credit (gas_budget_usdc) at the gateway level.	You have no on-chain verification, micropayment, or agentic identity gating requirements, and a simple HTTP rate limiter is enough.
You need a low-latency C++20 reverse proxy or a centralized auth decision (GET /v1/auth) in front of Envoy, Traefik, or nginx.	You prefer handling payments and identity directly inside the application logic of each individual microservice.
 
OVERVIEW.txt

Quickstart (in under 2 minutes)
Quick launch from source with a local example
Verify the development configuration (does not open ports and does not query RPC nodes):

Bash
./build/linux-gcc-release/SynapseGateway check config/gateway.dev.toml
   
OVERVIEW.txt

Expected output:

Plaintext
[info] Validating configuration: config/gateway.dev.toml
[info] CREATE2 collection address: 0x742d35Cc6634C0532925a3b844Bc454e4438f44e
[info] Configuration valid (0 warnings).
   
OVERVIEW.txt

Start the gateway locally (writes payment state to data/payment-state.json and handles SIGTERM by draining in-flight requests):

Bash
./build/linux-gcc-release/SynapseGateway config/gateway.dev.toml
   
OVERVIEW.txt

Expected output:

Plaintext
[info] Starting SynapseGateway v0.3.0
[info] CREATE2 collection address: 0x742d35Cc6634C0532925a3b844Bc454e4438f44e
[info] Listening on 0.0.0.0:8080
   
OVERVIEW.txt

Verify the auth endpoint and MCP route discovery:

Bash
curl -i http://127.0.0.1:8080/mcp
   
OVERVIEW.txt

Expected output:

HTTP
HTTP/1.1 200 OK
Content-Type: application/json

{"version":"0.3.0","routes":[{"path_pattern":"/api/v1/.*","price_usdc":0.001,"trust_threshold":0.7}]}
   
OVERVIEW.txt

Prerequisites and full build (C++20 + vcpkg)
C++20 compiler: MSVC 2019 16.11+ / MSVC 2022 (Windows), GCC 10+ or Clang 12+ (Linux), Xcode Command Line Tools / Clang 12+ (macOS).   
OVERVIEW.txt

Tools: CMake 3.20+ and vcpkg with VCPKG_ROOT set.   
OVERVIEW.txt

Bash
git clone https://github.com/Microsoft/vcpkg.git && cd vcpkg && ./bootstrap-vcpkg.sh
export VCPKG_ROOT="$(pwd)"
cd -

chmod +x setup-build.sh
./setup-build.sh Release
cmake --build --preset linux-gcc-release
ctest --preset linux-gcc-release
   
OVERVIEW.txt

(On Windows, use .\bootstrap-vcpkg.bat, .\setup-build.ps1 -BuildType Release, and --preset windows-msvc-release; the executable is located at build/windows-msvc/Release/SynapseGateway.exe.)   
OVERVIEW.txt

Concrete use case: agent gating and routing to tools/backends
Imagine an AI agent invoking a search or processing tool exposed on /api/v1/search (price 0.001 USDC, ERC-8004 trust threshold 0.7):   
OVERVIEW.txt

Auth decision without touching the backend (GET /v1/auth): Envoy (ext_authz), Traefik (ForwardAuth), or nginx (auth_request) query GET /v1/auth with the agent's identity and payment. If the wallet is on the denylist, the identity NFT has not reached the minimum age, or the ERC-8004 score is below threshold, the gateway rejects the call before it reaches the downstream service.

x402 / EIP-3009 payment or prepaid credit: The agent authorizes the transfer via an EIP-712 signature on the AgentGateway domain version 1 or consumes prepaid credit when gas_budget_usdc exceeds the call cost. Beyond USDC (used for EIP-3009 collection and on-chain refunds), a network can accept USDT or EURC with their respective decimals.

Low-overhead execution and observability: Verification completes with sub-100ms latency and throughput up to 1000+ req/s/core, passing through the three phases of GatewayFilter toward the backend, with Prometheus metrics, the data/payment-state.json file, and optional OTLP HTTP JSON span export when opentelemetry_enabled = true and otlp_endpoint is set.   
OVERVIEW.txt

Configuration and core features
Ini, TOML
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
   
OVERVIEW.txt

Supported networks: Ethereum, Base, Arbitrum, Polygon, BNB Chain.

Hot-reloadable TOML policies: wallet denylist, minimum identity token/NFT age, and per-endpoint allowlist.

Reference documentation: Dependencies, Deployment, API, Mechanics, Features, and SDKs (C++, Python, TypeScript, Java, C#, Lua).   
OVERVIEW.txt

Repository structure and clean repo
Plaintext
SynapseGateway/
├── cmake/              # Custom CMake modules
├── include/gateway/    # Public headers, including SynapseGateway.h
├── src/                # Implementation (src/SynapseGateway.cpp is the entry point)
├── tests/              # Unit and integration tests
├── config/             # Example, dev, and production TOML configurations
├── deploy/             # systemd units and Prometheus examples
└── docs/               # API, operations, and deployment
   
OVERVIEW.txt

License, contributions, and repository best practices
License: The core and SDK are released under GPL-3.0-only (LICENSE.md). For enterprise adoption with permissive requirements or managed support, enterprise distribution, SynapseMFT, and Synapse Firewall, see [https://c-tronik.com/products/](https://c-tronik.com/products/) (C-TRONIK STUDIO).

Contributions (CONTRIBUTING.md): Explains how to set up the C++20/vcpkg environment, run ctest, and open focused PRs on a single feature or fix.

Well-structured issues and PRs: In issues, request OS/compiler environment, network/TOML configuration (without seeds or private keys), reproduction steps, and expected vs. actual logs/output; in PRs, specify scope, tests run, and compatibility with the x402 / EIP-712 protocol.   
OVERVIEW.txt

Examples of good first issues:

Add unit tests for TOML reload of denylist, minimum identity age, and per-endpoint allowlist.

Improve error messages in SynapseGateway check for invalid TOML fields or unconfigured token decimals.

Add a minimal nginx auth_request or Traefik ForwardAuth configuration example targeting GET /v1/auth in docs/.