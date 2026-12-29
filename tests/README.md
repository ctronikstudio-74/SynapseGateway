# SynapseGateway tests

The suite uses GoogleTest. CMake builds one executable per file listed in `CMakeLists.txt`.

## Run

```bash
cmake --preset macos-clang-release
cmake --build --preset macos-clang-release
ctest --preset macos-clang-release
```

Use the preset for your platform (`linux-gcc-release`, `windows-msvc-release`, and the others in `CMakePresets.json`).

A single binary:

```bash
./build/macos-clang-release/gateway_router_test
./build/macos-clang-release/cli_test
./build/macos-clang-release/operator_api_test
```

## Layout

| Directory | Contents |
| --- | --- |
| `tests/core/` | Configuration, router, payments, CLI, operator URLs |
| `tests/blockchain/` | Hex, ABI, CREATE2, signatures, connector |
| `tests/integration/` | HTTP server plus a local backend |
| `tests/monitoring/` | Metrics and OTLP spans |
| `tests/sdk/` | C++ client |
| `tests/perf/` | Throughput floor |
| `tests/support/` | Fake chain and local HTTP helpers |
| `tests/contracts/` | Solidity mocks for the lab registries |

## What the new tests cover

- `cli_test` — `--help`, `--version`, `check`, `routes`, `healthcheck`, unknown flags
- `operator_api_test` — landing page, status, quote, OpenAPI, CORS headers
- `gateway_router_test` — public URLs on the live router, 401 body includes `hint`
