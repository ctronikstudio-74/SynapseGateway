# Examples

These files are for a first local run. They do not replace the gateway.

## Demo backend

`config/gateway.dev.toml` forwards `/api/.*` to `http://localhost:3000`. Start the demo backend first:

```bash
python3 examples/demo_backend.py
```

It answers every path with JSON and repeats the identity headers added by the gateway.

## Smoke checks

With the gateway listening on port 8080:

```bash
bash examples/smoke.sh
```

The public URLs need no signature. A call to `/api/hello` without headers returns HTTP 401 and a hint.

## Paid call

A priced route needs an EIP-712 signature. Use an SDK in [`sdk/`](../sdk/README.md) rather than a bare `curl`, because the signature covers method, path, body, wallet, quote reference, and expiry.
