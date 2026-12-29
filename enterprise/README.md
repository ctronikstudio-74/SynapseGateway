# Synapse Enterprise

CTronik Studio software production. Commercial control plane for SynapseGateway. This is a separate product: it does not replace the gateway. It watches the process, keeps history, and gives operators a paid operations suite.

Version 1.0.0. 

Author: Ivan Rovano  
Reference: ctronikstudio@gmail.com  
License: [LICENSE](LICENSE). SynapseGateway remains GPL-3.0-only and free software.

## Products in this suite

| Module | What operators do |
| --- | --- |
| **Control** | Live, ready, health, request rate, latency, route map, network health, alerts |
| **Alert Relay** | Page on liveness, readiness, latency, error bursts, and refunds. Optional webhook |
| **Policy Studio** | Denylist and allowlist changes through the gateway admin API, with an audit log |
| **Ledger Desk** | Pending, verified, and refundable payments, plus CSV export |
| **Invoice Mill** | Per-wallet USDC statements from verified payments and refunds |
| **Reputation Board** | Wallet scores, deny recommendations, and one-click denylist |
| **Agent Workbench** | Quote preview and signed lab calls against the running gateway |

## Start

```bash
# terminal 1
python3 examples/demo_backend.py

# terminal 2
./build/macos-clang-debug/SynapseGateway config/gateway.enterprise.toml

# terminal 3
cd enterprise
python3 -m venv .venv
.venv/bin/pip install eth-account
./run.sh
```

Open [http://127.0.0.1:8787](http://127.0.0.1:8787).

The enterprise demo config sets `admin.token = enterprise-demo-token`. Policy Studio uses that token. Change it before any shared deployment.

## Screenshots

![Control](../docs/screenshots/dashboard-control.png)

![Policy Studio](../docs/screenshots/dashboard-policy.png)

![Agent Workbench](../docs/screenshots/dashboard-workbench.png)

![Reputation Board](../docs/screenshots/dashboard-reputation.png)

![Alert Relay](../docs/screenshots/dashboard-alerts.png)

![Ledger Desk](../docs/screenshots/dashboard-ledger.png)

## License

Settings shows an evaluation key for this build. Activate it to mark the tenant as licensed. Keys are HMAC-signed and checked offline.

The commercial terms are in [LICENSE](LICENSE) and [COMMERCIAL.md](COMMERCIAL.md). Contact Ivan Rovano at ctronikstudio@gmail.com for seats and production support.

## Further commercial tools

These sit on the same gateway surfaces and can ship as later paid modules:

1. **Fleet** — many gateways, one operations tenant, per-site health and spend.
2. **Edge Director** — generate nginx/Caddy/Envoy auth snippets from live routes.
3. **Quote Desk** — issue and track HTTP 402 references for support teams.
4. **Tenant Portal** — customer-facing usage, invoices, and wallet allowlists.

## Data

History lives in `enterprise/data/enterprise.db`. License state lives in `enterprise/data/license.json`.
