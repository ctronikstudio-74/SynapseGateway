# Synapse Enterprise commercial terms

CTronik Studio software production.  
Licensor: Ivan Rovano  
Reference: ctronikstudio@gmail.com

Synapse Enterprise is the paid operations suite for teams that already run SynapseGateway. SynapseGateway itself remains open source and free software under GPL-3.0-only.

## Tiers

| Tier | Modules | Indicative annual seat |
| --- | --- | --- |
| Control | Dashboard, history, Alert Relay | Paid |
| Operations | Control + Policy Studio + Ledger Desk + Reputation Board | Paid |
| Studio | Operations + Invoice Mill + Agent Workbench | Paid |

Evaluation is 14 days on one seat. After that the API returns HTTP 402 until a commercial key is activated.

Orders and seat changes: Ivan Rovano, ctronikstudio@gmail.com.

## What the customer receives

- The control plane sources in this directory, under [LICENSE](LICENSE)
- Offline license activation
- Runbooks for every module in the suite
- Gateway configuration notes for `admin.token` and Prometheus

## What stays free software

Identity, payment, and forwarding remain in SynapseGateway. Those sources stay GPL-3.0-only. The enterprise suite never holds the payment seed or treasury key, and it does not replace the gateway license.

See also [../COPYRIGHT.md](../COPYRIGHT.md).
