"""攻撃のテスト：CAN バスに自由に読み書きできる攻撃者から、解錠を守れるか（TARA の TS-xxx）。

どのテストも、最後に正規の要求が通ることを確かめる。「何も受け取らない ECU」でも通るテストにしないため。
"""

import secrets

import pytest
from conftest import LOCKED, UNLOCK_CMD, UNLOCK_PAYLOAD, UNLOCKED, Bench, Ecu, protect


def assert_rejected(door: Ecu, event: str | None) -> None:
    """断り、理由を記録し、錠への指示を1つも出さない。"""
    before = door.locks
    door.tick()
    assert door.locks == before
    assert door.events == ([event] if event else [])


def assert_still_accepts_valid(bench: Bench, door: Ecu, counter: int = 1000) -> None:
    bench.unlock(door, counter)
    assert door.io["lock_command"] == UNLOCKED


def test_replay(bench: Bench, door: Ecu) -> None:
    """TS-001：録っておいた解錠のフレームを、再ロックのあとに流す。"""
    frame = protect(bench.key, 1, challenge=bench.request_challenge(door))
    bench.inject(frame)
    door.tick()
    assert door.io["lock_command"] == UNLOCKED  # 正規のときは、このフレームで解錠した
    door.tick(1000)
    assert door.io["lock_command"] == LOCKED
    bench.send_speed(door)  # 停車中。車速のために断られたのではないことを見る
    bench.inject(frame)
    assert_rejected(door, "FRESHNESS_FAILED")
    assert door.denials == []
    assert_still_accepts_valid(bench, door)


def test_replay_after_ecu_restart(bench: Bench, door: Ecu) -> None:
    """TS-001：ECU の電源を入れ直しても、前のフレームは通らない。"""
    frame = protect(bench.key, 1, challenge=bench.request_challenge(door))
    bench.inject(frame)
    door.tick()
    assert door.io["lock_command"] == UNLOCKED
    door.kill()
    restarted = bench.start("ecu_b")
    restarted.send("set door_state 0")
    bench.send_speed(restarted)
    bench.inject(frame)
    assert_rejected(restarted, "FRESHNESS_FAILED")
    assert_still_accepts_valid(bench, restarted)


def test_replay_does_not_extend_timer(bench: Bench, door: Ecu) -> None:
    """TS-001：解錠中の再送で、10秒を延ばせない。"""
    frame = protect(bench.key, 1, challenge=bench.request_challenge(door))
    bench.inject(frame)
    door.tick(900)
    assert door.io["lock_command"] == UNLOCKED
    bench.send_speed(door)
    bench.inject(frame)
    door.tick(100)
    assert door.io["lock_command"] == LOCKED
    assert_still_accepts_valid(bench, door)


@pytest.mark.parametrize("position", [0, 8, 31])
def test_tampering(bench: Bench, door: Ecu, position: int) -> None:
    """TS-002：カウンター・暗号文・認証タグのどれを変えても通らない。"""
    frame = bytearray(protect(bench.key, 1, challenge=bench.request_challenge(door)))
    frame[position] ^= 0x01
    bench.inject(bytes(frame))
    assert_rejected(door, "AUTH_FAILED")
    assert_still_accepts_valid(bench, door)


def test_spoofing_without_key(bench: Bench, door: Ecu) -> None:
    """TS-003：鍵を知らない攻撃者が、形の正しいフレームを作る。"""
    bench.inject(protect(secrets.token_bytes(16), 1, challenge=bench.request_challenge(door)))
    assert_rejected(door, "AUTH_FAILED")
    assert_still_accepts_valid(bench, door)


def test_plaintext_command(bench: Bench, door: Ecu) -> None:
    """TS-003：暗号化しない解錠の命令。"""
    bench.request_challenge(door)
    bench.inject(UNLOCK_PAYLOAD)
    assert_rejected(door, "LENGTH_INVALID")
    assert_still_accepts_valid(bench, door)


def test_frame_for_other_message(bench: Bench, door: Ecu) -> None:
    """TS-003：同じ鍵で作った、別の CAN ID・data_id 向けのフレームを付け替える。"""
    challenge = bench.request_challenge(door)
    bench.inject(protect(bench.key, 1, challenge=challenge, can_id=UNLOCK_CMD["can_id"] + 1))
    bench.inject(protect(bench.key, 1, challenge=challenge, data_id=UNLOCK_CMD["data_id"] + 1))
    door.tick()
    assert door.locks == []
    assert door.events == ["AUTH_FAILED", "AUTH_FAILED"]
    assert_still_accepts_valid(bench, door)


def test_fake_large_counter_does_not_lock_out(bench: Bench, door: Ecu) -> None:
    """TS-004：偽の大きなカウンターで、正規の要求を締め出せない。"""
    challenge = bench.request_challenge(door)
    bench.inject(protect(secrets.token_bytes(16), 2**64 - 1, challenge=challenge))
    assert_rejected(door, "AUTH_FAILED")
    assert_still_accepts_valid(bench, door, counter=1)


def test_flood_of_garbage(bench: Bench, door: Ecu) -> None:
    """TS-004：でたらめなフレームを続けて流しても、止まらず、あとの正規の要求が通る。"""
    garbage = 200
    bench.request_challenge(door)
    for _ in range(garbage):
        bench.inject(secrets.token_bytes(32))
    door.tick()
    assert len(door.events) == 64  # SWR-016：1周期に読むのは64個まで。残りは次の周期で読む
    door.tick(4)
    assert door.locks == []
    # でたらめな値のカウンターは大きいので、ほとんどが認証で落ちる
    assert len(door.events) == garbage
    assert "CHALLENGE_MISSING" not in door.events  # 問いが有効な間に、認証まで進めて断っている
    assert_still_accepts_valid(bench, door)


def test_flood_does_not_delay_relock(bench: Bench, door: Ecu) -> None:
    """TS-013：解錠のあと、でたらめなフレームを流し続けられても、10秒ちょうどで施錠する。"""

    def flood() -> None:
        for _ in range(100):  # 1周期に読む数（64個）より多い
            bench.inject(secrets.token_bytes(32))

    bench.unlock(door, 1)
    assert door.io["lock_command"] == UNLOCKED
    for _ in range(9):
        flood()
        door.tick(100)
    door.tick(99)
    assert door.io["lock_command"] == UNLOCKED
    flood()
    door.tick()
    assert door.io["lock_command"] == LOCKED
    door.tick(2)  # たまった残りを読み切る
    assert_still_accepts_valid(bench, door)


def test_other_frame_kinds_are_ignored(bench: Bench, door: Ecu) -> None:
    """TS-003：従来の CAN のフレームと、拡張 ID のフレーム。"""
    challenge = bench.request_challenge(door)
    bench.inject(UNLOCK_PAYLOAD, fd=False)
    bench.inject(protect(bench.key, 1, challenge=challenge), extended=True)
    assert_rejected(door, None)
    assert_still_accepts_valid(bench, door)


def test_authenticated_but_undefined_value(bench: Bench, door: Ecu) -> None:
    """SWR-015：認証に通っても、型の決まりにない値は SWC に渡さない。"""
    challenge = bench.request_challenge(door)
    bench.inject(protect(bench.key, 1, bytes([2]) + bytes(7), challenge=challenge))
    assert_rejected(door, "PAYLOAD_INVALID")
    assert_still_accepts_valid(bench, door)


OLD_FORMAT = (7).to_bytes(8, "little") + bytes([0xF8]) + b"\xff" * 7  # 欄が1つだけの、前の版の形


@pytest.mark.parametrize("content", [b"", OLD_FORMAT, bytes(17), bytes(4096 + 16)])
def test_broken_counter_file_stops_start(bench: Bench, content: bytes) -> None:
    """TS-005・SWR-013：保存したカウンターが壊れていたら、0 から始めずに起動をやめる。"""
    (bench.nvm["ecu_b"] / f"counter_ecu_b_{UNLOCK_CMD['data_id']}.bin").write_bytes(content)
    with pytest.raises(RuntimeError, match="カウンターを読めない"):
        bench.start("ecu_b")


def test_missing_nvm_folder_stops_start(bench: Bench) -> None:
    """TS-005・SWR-013：保存先のフォルダごとないのは、工場出荷の状態ではない。起動をやめる。"""
    bench.nvm["ecu_b"].rmdir()
    with pytest.raises(RuntimeError, match="カウンターを読めない"):
        bench.start("ecu_b")
