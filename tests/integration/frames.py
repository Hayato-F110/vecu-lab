"""結合テストが使う、暗号化したフレームと鍵のファイルの中身の作り方。

暗号は Python の cryptography（中身は OpenSSL）で作り、ECU 側（wolfSSL）と別の実装で突き合わせる。
設定の値（CAN ID など）は、正本の YAML から読む。
"""

import struct
from pathlib import Path

import yaml
from cryptography.hazmat.primitives.ciphers.aead import AESGCM

ROOT = Path(__file__).resolve().parents[2]
SYSTEM = yaml.safe_load((ROOT / "config/system.yaml").read_text(encoding="utf-8"))
MESSAGES = {m["name"]: m for m in SYSTEM["messages"]}
UNLOCK_PAYLOAD = bytes([1]) + bytes(7)


def protect(
    key: bytes,
    counter: int,
    payload: bytes = UNLOCK_PAYLOAD,
    *,
    message: str = "UnlockCmd",
    challenge: bytes = b"",
    can_id: int | None = None,
    data_id: int | None = None,
) -> bytes:
    """docs/standard/02-requirements.md「フレームの形」から書いた、送り手の独立した実装。

    challenge（問い）は、UnlockCmd と VehicleSpeed だけで使う。フレームには入れず、認証の計算にだけ含める。
    """
    can_id = MESSAGES[message]["can_id"] if can_id is None else can_id
    data_id = MESSAGES[message]["data_id"] if data_id is None else data_id
    nonce = struct.pack(">HHQ", data_id, 0, counter)
    aad = struct.pack(">IH", can_id, data_id) + challenge
    return struct.pack(">Q", counter) + AESGCM(key).encrypt(nonce, payload, aad)


def unprotect(key: bytes, frame: bytes, message: str, challenge: bytes = b"") -> tuple[int, bytes]:
    counter = struct.unpack(">Q", frame[:8])[0]
    nonce = struct.pack(">HHQ", MESSAGES[message]["data_id"], 0, counter)
    aad = struct.pack(">IH", MESSAGES[message]["can_id"], MESSAGES[message]["data_id"]) + challenge
    return counter, AESGCM(key).decrypt(nonce, frame[8:], aad)


def key_record(key: bytes) -> bytes:
    """鍵のファイルの形：鍵 16 バイトと、全ビットを反転した 16 バイト。"""
    return key + bytes(b ^ 0xFF for b in key)
