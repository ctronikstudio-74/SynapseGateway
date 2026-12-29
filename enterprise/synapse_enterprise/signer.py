"""Optional EIP-712 signer for the Agent Workbench.

CTronik Studio software production. Ivan Rovano, ctronikstudio@gmail.com.
"""

from __future__ import annotations

LAB_KEY = "0xac0974bec39a17e36ba4a6b4d238ff944bacb478cbed5efcae784d7bf4f2ff80"
LAB_WALLET = "0xf39Fd6e51aad88F6F4ce6aB8827279cffFb92266"


def signer_available() -> bool:
    try:
        import eth_account  # noqa: F401
        import eth_hash.auto  # noqa: F401
    except ImportError:
        return False
    return True


def sign_request(
    *,
    method: str,
    path: str,
    body: str,
    wallet: str,
    quote_reference: str,
    expiry_unix: int,
    chain_id: int,
    verifying_contract: str,
    private_key: str = LAB_KEY,
) -> str:
    try:
        from eth_account import Account
        from eth_account.messages import encode_typed_data
        from eth_hash.auto import keccak
    except ImportError as error:
        raise RuntimeError("Install eth-account to sign workbench calls: pip install eth-account") from error

    body_hash = keccak(body.encode("utf-8"))
    message = encode_typed_data(
        full_message={
            "types": {
                "EIP712Domain": [
                    {"name": "name", "type": "string"},
                    {"name": "version", "type": "string"},
                    {"name": "chainId", "type": "uint256"},
                    {"name": "verifyingContract", "type": "address"},
                ],
                "Request": [
                    {"name": "method", "type": "string"},
                    {"name": "path", "type": "string"},
                    {"name": "bodyHash", "type": "bytes32"},
                    {"name": "wallet", "type": "address"},
                    {"name": "quoteRef", "type": "string"},
                    {"name": "expiry", "type": "uint256"},
                ],
            },
            "primaryType": "Request",
            "domain": {
                "name": "AgentGateway",
                "version": "1",
                "chainId": chain_id,
                "verifyingContract": verifying_contract,
            },
            "message": {
                "method": method,
                "path": path,
                "bodyHash": body_hash,
                "wallet": wallet,
                "quoteRef": quote_reference,
                "expiry": expiry_unix,
            },
        }
    )
    signed = Account.sign_message(message, private_key)
    signature = signed.signature.hex()
    return signature if signature.startswith("0x") else "0x" + signature
