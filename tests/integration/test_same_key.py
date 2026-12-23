"""同じ値の鍵が2つあれば、起動しない（SWR-037、TS-007）。

テストの一覧：docs/test-plans/DTE-29.md。
"""

import os
import secrets
import subprocess

import pytest
from conftest import (
    BUILD,
    KEY_IDS,
    UNLOCK_CMD,
    UPDATE_KEY_NAMES,
    Bench,
    Ecu,
    key_record,
    press_and_unlock,
    protect,
)
from key_tool import UPDATE, update_payload

LOCKED, UNLOCKED = 0, 1
ECUS = ["ecu_a", "ecu_b"]


def start_output(bench: Bench, name: str, channel: str | None = None) -> tuple[int, bytes, bytes]:
    """起動だけを試し、終了コード・標準出力・標準エラーを返す。

    出力は文字に直さない。直すと、生のままの鍵が別の形に変わり、出ていても見つからない。
    """
    env = {
        **os.environ,
        "VECU_KEY_DIR": str(bench.keys),
        "VECU_NVM_DIR": str(bench.nvm[name]),
        "VECU_CAN_IF": channel or bench.channel,
    }
    # 入力は閉じておく。起動してしまっても、すぐに正常に終わる（終了コード 0）
    result = subprocess.run(
        [str(BUILD / name), "--manual"], env=env, stdin=subprocess.DEVNULL, capture_output=True, timeout=20
    )
    return result.returncode, result.stdout, result.stderr


def make_keys_same(bench: Bench, name: str) -> bytes:
    """更新専用の鍵のファイルを、解錠用の鍵と同じ値で書く（形は正しい）。前の中身を返す。"""
    path = bench.key_file(name, UPDATE_KEY_NAMES[name])
    before = path.read_bytes()
    path.write_bytes(key_record(bench.key))
    return before


def same_key_message(name: str) -> bytes:
    first, second = sorted((KEY_IDS["UNLOCK_CMD"], KEY_IDS[UPDATE_KEY_NAMES[name]]))
    return f"同じ値の鍵がある（鍵の番号 {first} と {second}）".encode()


def assert_both_start_and_unlock(bench: Bench) -> dict[str, Ecu]:
    door = bench.start("ecu_b")
    door.send("set door_state 0")
    door.tick()
    assert door.io["lock_command"] == LOCKED
    key = bench.start("ecu_a")
    press_and_unlock(key, door)
    assert door.io["lock_command"] == UNLOCKED
    return {"ecu_a": key, "ecu_b": door}


@pytest.mark.parametrize("name", ECUS)
def test_same_keys_stop_start(bench: Bench, name: str) -> None:
    """SWR-037：解錠用と更新専用の鍵が同じ値なら起動しない。鍵の番号を出し、値は出さない。"""
    before = make_keys_same(bench, name)
    code, stdout, stderr = start_output(bench, name)
    assert code == 1, stderr
    assert same_key_message(name) in stderr
    assert b"ready" not in stdout
    for text in (bench.key, bench.key.hex().encode(), bench.key.hex().upper().encode()):
        assert text not in stdout + stderr
    bench.key_file(name, UPDATE_KEY_NAMES[name]).write_bytes(before)
    assert_both_start_and_unlock(bench)


@pytest.mark.parametrize("name", ECUS)
@pytest.mark.parametrize("later", ["カウンターを読めない", "を開けない"])
def test_same_keys_are_found_first(bench: Bench, name: str, later: str) -> None:
    """SWR-037：カウンターを読む前・CAN の口を開く前に比べる。開く前なので、何も送れず、受け取れない。"""
    channel = None
    if later == "を開けない":
        channel = "novcan"
    else:
        (bench.nvm[name] / f"counter_{name}_{UNLOCK_CMD['data_id']}.bin").write_bytes(b"\x01")
    before = make_keys_same(bench, name)
    code, _, stderr = start_output(bench, name, channel)
    assert code == 1
    assert same_key_message(name) in stderr
    # 鍵を直すと、あとの誤りが出る（あとの誤りを、本当に作れていた）
    bench.key_file(name, UPDATE_KEY_NAMES[name]).write_bytes(before)
    code, _, stderr = start_output(bench, name, channel)
    assert code == 1
    assert later.encode() in stderr


@pytest.mark.parametrize("name", ECUS)
def test_restart_after_rejected_same_key(bench: Bench, name: str) -> None:
    """SWR-030・SWR-037：同じ値にする更新は断られるので、次の起動が止まる ECU は作られない。"""
    ecu = bench.start(name)
    update_key = bench.update_keys[name]
    bench.inject(protect(update_key, 1, update_payload(update_key), message=UPDATE[name]), UPDATE[name])
    ecu.tick()
    assert ecu.events == ["PAYLOAD_INVALID"]
    ecu.kill()
    ecu = assert_both_start_and_unlock(bench)[name]  # 前の鍵のまま
    # 断ったのは中身のせいで、更新の道は生きている
    new_key = secrets.token_bytes(16)
    bench.inject(protect(update_key, 2, update_payload(new_key), message=UPDATE[name]), UPDATE[name])
    ecu.tick()
    assert ecu.events[-1] == "KEY_UPDATED"
    ecu.kill()
    bench.start(name)
