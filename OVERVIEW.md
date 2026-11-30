\# SynapseGateway



\*\*SynapseGateway\*\* è un reverse proxy in C++20 che permette agli agenti AI di pagare per l'accesso alle API tramite trasferimenti in stablecoin (x402 / EIP-3009), dimostrare un'identità on-chain (ERC-8004) e raggiungere backend esistenti senza modificare il codice applicativo. Espone inoltre `GET /v1/auth` per l'integrazione con ingress/proxy esterni (`ext\_authz`, ForwardAuth, `auth\_request`) e `/mcp` per esporre le route attive agli agent builder.



\## Architettura



```text

&#x20; \[AI Agent]

&#x20;     │  HTTP + x402 Payment / ERC-8004 Identity

&#x20;     ▼

┌───────────────────────────────────────────────────────────┐

│                    SynapseGateway (C++20)                 │

│  ┌─────────────┐  ┌───────────────┐  ┌─────────────────┐  │

│  │ HTTP Router │─▶│ Policy \& Auth │─▶│ GatewayFilter   │  │

│  │ /api/\* /mcp │  │ EIP-3009 /    │  │ (3-phase hook)  │  │

│  │ /v1/auth    │  │ ERC-8004 /    │  └────────┬────────┘  │

│  └──────┬──────┘  │ Denylist/ACL  │           │           │

│         │         └───────┬───────┘           ▼           │

│         │                 │            \[Backend API]      │

│         ▼                 ▼                               │

│  \[Prometheus / OTLP / payment-state.json]                 │

└─────────┬─────────────────┬───────────────────────────────┘

&#x20;         │                 │ RPC / CREATE2

&#x20;         ▼                 ▼

&#x20; \[Envoy / Traefik /   \[Ethereum, Base, Arbitrum,

&#x20;  nginx ingress]       Polygon, BNB Chain]



```



\## Quando usarlo vs. quando no



| Quando usarlo | Quando no |

| --- | --- |

| Monetizzi API o tool esposti ad agenti AI autonomi con micropagamenti in stablecoin (USDC, USDT, EURC) senza gestire chiavi API statiche per singolo agente. | Il traffico proviene solo da utenti umani autenticati con sessioni web, OAuth/OIDC o abbonamenti fissi tradizionali. |

| Vuoi verificare soglie di reputazione o identità ERC-8004, policy per endpoint e credito prepagato (`gas\_budget\_usdc`) a livello di gateway. | Non hai alcun requisito di verifica on-chain, micropagamento o gating per identità agentica e ti basta un semplice rate limiter HTTP. |

| Hai bisogno di un reverse proxy C++20 a bassa latenza o di una decisione auth centralizzata (`GET /v1/auth`) davanti a Envoy, Traefik o nginx. | Preferisci gestire pagamenti e identità direttamente dentro la logica applicativa del singolo microservizio. |



\---



\## Quickstart (in meno di 2 minuti)



\### Avvio rapido da sorgente con esempio locale



1\. \*\*Verifica la configurazione di sviluppo\*\* (non apre porte e non interroga nodi RPC):



```bash

./build/linux-gcc-release/SynapseGateway check config/gateway.dev.toml



```



Output atteso:



```text

\[info] Validating configuration: config/gateway.dev.toml

\[info] CREATE2 collection address: 0x742d35Cc6634C0532925a3b844Bc454e4438f44e

\[info] Configuration valid (0 warnings).



```



2\. \*\*Avvia il gateway in locale\*\* (scrive lo stato dei pagamenti in `data/payment-state.json` e gestisce `SIGTERM` con drain delle richieste in corso):



```bash

./build/linux-gcc-release/SynapseGateway config/gateway.dev.toml



```



Output atteso:



```text

\[info] Starting SynapseGateway v0.3.0

\[info] CREATE2 collection address: 0x742d35Cc6634C0532925a3b844Bc454e4438f44e

\[info] Listening on 0.0.0.0:8080



```



3\. \*\*Verifica endpoint auth e scoperta route MCP\*\*:



```bash

curl -i http://127.0.0.1:8080/mcp



```



Output atteso:



```http

HTTP/1.1 200 OK

Content-Type: application/json



{"version":"0.3.0","routes":\[{"path\_pattern":"/api/v1/.\*","price\_usdc":0.001,"trust\_threshold":0.7}]}



```



\### Prerequisiti e build completa (C++20 + vcpkg)



\* \*\*Compilatore C++20:\*\* MSVC 2019 16.11+ / MSVC 2022 (Windows), GCC 10+ o Clang 12+ (Linux), Xcode Command Line Tools / Clang 12+ (macOS).

\* \*\*Strumenti:\*\* CMake 3.20+ e `vcpkg` con `VCPKG\_ROOT` impostato.



```bash

git clone https://github.com/Microsoft/vcpkg.git \&\& cd vcpkg \&\& ./bootstrap-vcpkg.sh

export VCPKG\_ROOT="$(pwd)"

cd -



chmod +x setup-build.sh

./setup-build.sh Release

cmake --build --preset linux-gcc-release

ctest --preset linux-gcc-release



```



\*(Su Windows usa `.\\bootstrap-vcpkg.bat`, `.\\setup-build.ps1 -BuildType Release` e `--preset windows-msvc-release`; l'eseguibile si trova in `build/windows-msvc/Release/SynapseGateway.exe`.)\*



\---



\## Caso d'uso concreto: gating per agenti e routing verso tool/backend



Immagina un agente AI che invoca un tool di ricerca o elaborazione esposto su `/api/v1/search` (prezzo `0.001` USDC, soglia di fiducia ERC-8004 `0.7`):



1\. \*\*Decisione auth senza toccare il backend (`GET /v1/auth`):\*\* Envoy (`ext\_authz`), Traefik (`ForwardAuth`) o nginx (`auth\_request`) interrogano `GET /v1/auth` con identità e pagamento dell'agente. Se il wallet è in denylist, l'NFT di identità non ha l'età minima o il punteggio ERC-8004 è sotto soglia, il gateway rifiuta la chiamata prima che raggiunga il servizio a valle.

2\. \*\*Pagamento x402 / EIP-3009 o credito prepagato:\*\* l'agente autorizza il trasferimento tramite firma EIP-712 sul dominio `AgentGateway` versione `1` oppure consuma credito prepagato quando `gas\_budget\_usdc` supera il costo della chiamata. Oltre a USDC (usato per raccolta EIP-3009 e rimborsi on-chain), una rete può accettare USDT o EURC con i rispettivi decimali.

3\. \*\*Esecuzione a basso overhead e osservabilità:\*\* la verifica avviene con latenza sub-100ms e throughput fino a 1000+ req/s/core, passando per le tre fasi di `GatewayFilter` verso il backend, con metriche Prometheus, file `data/payment-state.json` e export opzionale di span OTLP HTTP JSON quando `opentelemetry\_enabled = true` e `otlp\_endpoint` è valorizzato.



\---



\## Configurazione e funzionalità principali



```toml

\[server]

listen\_address = "0.0.0.0"

listen\_port = 8080



\[blockchain]

payment\_wallet\_seed = "your-seed-here"



\[\[blockchain.networks]]

network = "base"

rpc\_url = "https://mainnet.base.org"

enabled = true



\[\[endpoints]]

path\_pattern = "/api/v1/.\*"

price\_usdc = 0.001

trust\_threshold = 0.7

backend\_url = "http://localhost:3000"



```



\* \*\*Reti supportate:\*\* Ethereum, Base, Arbitrum, Polygon, BNB Chain.

\* \*\*Policy ricaricabili a caldo con il TOML:\*\* denylist wallet, età minima del token/NFT identità e allowlist per endpoint.

\* \*\*Documentazione di riferimento:\*\* \[Dependencies](https://www.google.com/search?q=DEPENDENCIES.md), \[Deployment](https://www.google.com/search?q=docs/deployment.md), \[API](https://www.google.com/search?q=docs/api.md), \[Funzionamento](https://www.google.com/search?q=docs/funzionamento.md), \[Features](https://www.google.com/search?q=docs/features.md) e \[SDK](https://www.google.com/search?q=sdk/README.md) (C++, Python, TypeScript, Java, C#, Lua).



\---



\## Struttura del repository e repo pulito



```text

SynapseGateway/

├── cmake/              # Moduli CMake personalizzati

├── include/gateway/    # Header pubblici, incluso SynapseGateway.h

├── src/                # Implementazione (src/SynapseGateway.cpp è l'entry point)

├── tests/              # Test unitari e di integrazione

├── config/             # Configurazioni TOML di esempio, dev e produzione

├── deploy/             # Unit systemd ed esempi Prometheus

└── docs/               # API, operazioni e deployment



```



\### Licenza, contributi e buone pratiche per la repository



\* \*\*Licenza:\*\* il core e l'SDK sono rilasciati sotto \*\*GPL-3.0-only\*\* (\[LICENSE.md](https://www.google.com/search?q=LICENSE.md)). Per l'adozione aziendale con requisiti permissivi o supporto gestito, distribuzione enterprise, SynapseMFT e Synapse Firewall, consulta \[https://c-tronik.com/products/](https://c-tronik.com/products/) (C-TRONIK STUDIO).

\* \*\*Contributi (`CONTRIBUTING.md`):\*\* indica come impostare l'ambiente C++20/vcpkg, eseguire `ctest` e aprire PR mirate su una singola funzionalità o fix.

\* \*\*Issue e PR ben strutturate:\*\* richiedi nelle issue ambiente OS/compilatore, rete/configurazione TOML (senza seed o chiavi private), passi per riprodurre e log/output atteso vs. ottenuto; nelle PR specifica ambito, test eseguiti e compatibilità con il protocollo x402 / EIP-712.

\* \*\*Esempi di `good first issue`:\*\*

\* Aggiungere test unitari per il reload TOML di denylist, età minima identità e allowlist per endpoint.

\* Migliorare i messaggi di errore in `SynapseGateway check` su campi TOML non validi o decimali di token non configurati.

\* Aggiungere un esempio minimale di configurazione nginx `auth\_request` o Traefik `ForwardAuth` verso `GET /v1/auth` in `docs/`.

