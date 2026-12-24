"""守りを1つずつ外し、テストが落ちることを確かめる（テストが本当に守りを見ているかの確かめ）。

コンテナの中で流す：docker compose run --rm dev python tests/mutation/mutate.py
元のファイルは変えない。写しを /tmp に作り、そこで壊してビルドし、テストを流す。
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile
from collections.abc import Callable, Iterable
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PARALLEL = 4
SEC = "bsw/secpdu/SecPdu.c"
TX = "bsw/secpdu/SecPdu_Tx.c"
BIND = "bsw/secpdu/SecPdu_Bind.c"
PARSE = "bsw/secpdu/SecPdu_Parse.c"
RUST = "tests/rust/parse.rs"
CHAL = "bsw/challenge/Challenge.c"
SWC = "ecu_b/swc/SmartUnlock.c"
SPEED_SENDER = "ecu_a/swc/SpeedSender.c"
KEY_RECEIVER = "ecu_a/swc/KeyReceiver.c"
ECUM = "bsw/platform/EcuM.c"
NVM = "bsw/platform/NvM.c"
KEYM = "bsw/keym/KeyM.c"
CSM = "bsw/csm/Csm.c"
CANIF = "bsw/platform/CanIf.c"
BSWM = "bsw/bswm/BswM.c"
YAML = "config/system.yaml"
FUZZ = "tests/fuzz/fuzz_rx.c"
MAINTENANCE = "tests/integration/maintenance.py"
RTE = "tools/vecugen/templates/Rte.c.j2"
GENERATE = "tools/vecugen/generate.py"
MODEL = "tools/vecugen/model.py"
RESERVED = "tools/vecugen/reserved.py"
SCHEMA = "config/schema/system.schema.json"
NAME_PATTERNS = 5  # スキーマの中の、名前の形の決まりの数
BSW_CFG = "tools/vecugen/templates/Bsw_Cfg.c.j2"
CHECK = "tools/check.sh"
AUDIT = "tools/audit_native.py"
AUDIT_IMAGE = "tools/audit_image.sh"
AUDIT_YML = ".github/workflows/audit.yml"
VERSIONS = "tools/new_versions.py"
VERSIONS_YML = ".github/workflows/versions.yml"

# （ファイル、元の文、外した文）。元の文が2つ以上あるときは、4つ目に数を書く（全部を置き換える）
Change = tuple[str, str, str] | tuple[str, str, str, int]

# 守りの名前 → 壊し方
MUTANTS: dict[str, Change] = {
    "SWR-010 認証の結果を見ない": (
        "bsw/csm/Csm.c",
        "return (key == NULL) ? E_NOT_OK : Crypto_Decrypt(key, in, output);",
        "(void)Crypto_Decrypt(key, in, output);\n    return E_OK;",
    ),
    "SWR-011 AAD に CAN ID を入れない": (
        BIND,
        "SecPdu_PutBigEndian(&out->aad[0], message->canId, SECPDU_CAN_ID_LENGTH);",
        "SecPdu_PutBigEndian(&out->aad[0], 0U, SECPDU_CAN_ID_LENGTH);",
    ),
    "SWR-012 再送を見ない": (SEC, "if (counter <= last)", "if ((counter == 0U) || (last == UINT64_MAX))"),
    "SWR-012 同じ値を受け入れる": (
        SEC,
        "if (counter <= last)",
        "if (counter < last)",
    ),
    "SWR-012 認証の前にカウンターを進める": (
        SEC,
        "        if (Csm_AeadDecrypt(",
        "        Counter[messageIndex] = counter;\n        if (Csm_AeadDecrypt(",
    ),
    "SWR-013 受け手が保存しない": (
        SEC,
        "    NvM_RequestCounter(Bsw_Messages[messageIndex].dataId, counter,",
        "    NvM_RequestCounter(Bsw_Messages[messageIndex].dataId, Counter[messageIndex],",
    ),
    "SWR-013 壊れた値でも起動する": (SEC, "if (read == E_NOT_OK)", "if (read == 0xFFU)"),
    "SWR-014 送り手が先に保存しない": (
        TX,
        "ready = (current < ReservedTo[messageIndex]);",
        "ready = true;",
    ),
    "SWR-014 使い切りを見ない": (TX, "if (current > (UINT64_MAX - COUNTER_RESERVE))", "if (false)"),
    "SWR-015 値の範囲を見ない": (RTE, "    return valid;", "    (void)valid;\n    return true;"),
    "SWR-016 1周期の上限を下げすぎる": (
        "bsw/platform/CanIf.c",
        "#define MAX_FRAMES_PER_TICK (64U)",
        "#define MAX_FRAMES_PER_TICK (1U)",
    ),
    "SWR-003 1周期早く施錠する": (
        SWC,
        "ElapsedTicks >= RELOCK_TIMEOUT_TICKS",
        "(ElapsedTicks + 1U) >= RELOCK_TIMEOUT_TICKS",
    ),
    "SWR-003 1周期遅く施錠する": (
        SWC,
        "ElapsedTicks >= RELOCK_TIMEOUT_TICKS",
        "ElapsedTicks > RELOCK_TIMEOUT_TICKS",
    ),
    "SWR-005 数え直さない": (SWC, "    ElapsedTicks = 0U;\n    Current = (door", "    Current = (door"),
    "SWR-006 不明でも施錠する": (SWC, "if (door == DOORSTATE_CLOSED)", "if (door != DOORSTATE_OPEN)"),
    "SWR-002 起動時に、分からないドアを施錠する": (
        SWC,
        "(Current == STATE_INIT) && (door == DOORSTATE_CLOSED)",
        "(Current == STATE_INIT) && (door != DOORSTATE_OPEN)",
    ),
    "SWR-002 起動時に、開いたドアを施錠する": (
        SWC,
        "(Current == STATE_INIT) && (door == DOORSTATE_CLOSED)",
        "(Current == STATE_INIT) && (door != DOORSTATE_UNKNOWN)",
    ),
    "SWR-002 要求なしで、待っている要求を消す": (RTE, "{% if p.has_none %}", "{% if false %}"),
    "SWR-003 周期でなく tick で割る": (SWC, "/ SMARTUNLOCK_STEP_PERIOD_MS)", "/ RTE_TICK_MS)"),
    "SWR-006 値の後ろの余分を見ない": (
        ECUM,
        "(fields == SET_WITH_VALUE) ? ParseIoValue(text)",
        "(fields >= SET_WITH_VALUE) ? ParseIoValue(text)",
    ),
    "SWR-006 数字でない文字を見ない": (ECUM, "(*end == '\\0')", "true"),
    "SWR-006 符号つきの値を受け入れる": (
        ECUM,
        "(isdigit((unsigned char)text[0]) != 0)",
        "(isdigit('0') != 0)",
    ),
    "SWR-006 長すぎる行を切り詰めて読む": (ECUM, "line[used - 1U] = '?';", ""),
    "SWR-013 フォルダがなくても起動する": (NVM, "(!CheckFolder(NVM_FOLDER, false))", "false"),
    "SWR-013 フォルダを書き込まない": (NVM, "CheckFolder(name->variable, true)", "true"),
    "SWR-014 保存先の名前に ECU を入れない": (
        NVM,
        "name->kind, Bsw_EcuName, name->id",
        "name->kind, (name->kind[0] == 'c') ? \"ecu_b\" : Bsw_EcuName, name->id",
    ),
    "SWR-019 CAN の口の停止を記録しない": (CANIF, "if (!Failed)", "if (false)"),
    "SWR-019 CAN の口を開き直さない": (CANIF, "|| (Open() == E_OK)", ""),
    "SWR-006 読めない値で前の値を使う": (
        RTE,
        "\n        Buffer_{{ p.id }} = {{ p.type | upper }}_UNKNOWN;",
        "\n        Buffer_{{ p.id }} = {{ p.type | upper }}"
        '_{{ "CLOSED" if p.type == "DoorState" else "UNKNOWN" }};',
    ),
    "SWR-021 問いを認証の計算に入れない": (
        BIND,
        "        (void)memcpy(&out->aad[SECPDU_AAD_BASE_LENGTH], fresh->challenge, CHALLENGE_LENGTH);\n",
        "        (void)memset(&out->aad[SECPDU_AAD_BASE_LENGTH], 0, CHALLENGE_LENGTH);\n",
    ),
    "SWR-021 受け手だけが問いを見ない": (
        SEC,
        "(message->role == BSW_ROLE_COMMAND) ? challenge : NULL",
        "NULL",
    ),
    "SWR-021 有効な問いがなくても受け入れる": (
        SEC,
        "        ready = Challenge_GetValid(messageIndex, challenge);",
        "        (void)Challenge_GetValid(messageIndex, challenge);",
    ),
    "SWR-021 有効な時間を見ない": (
        CHAL,
        "issued->valid && IsWithinTime(commandIndex, issued->startTick)",
        "issued->valid",
    ),
    "SWR-021 期限の切れた問いを片付けない": (
        CHAL,
        "            Issued[i].valid = false;\n",
        "",
    ),
    "SWR-021・022・023 時間の境目を1周期ずらす": (
        CHAL,
        "(Os_GetTick() - startTick) < Bsw",
        "(Os_GetTick() - startTick) <= Bsw",
    ),
    "SWR-022・023 受信のあとで時計を進める": (
        ECUM,
        "    Os_AdvanceTick();      /* 受信のあとに進めると、SWC から数えた時間が1周期長くなる */\n"
        "    SecPdu_MainFunction(); /* 前の周期までに保存できた分。新しく届いた分より先に渡す */\n"
        "    CanIf_MainFunction();\n    Challenge_MainFunction();\n",
        "    SecPdu_MainFunction();\n    CanIf_MainFunction();\n    Challenge_MainFunction();\n"
        "    Os_AdvanceTick();\n",
    ),
    "SWR-021 使い終わりにしない": (
        SEC,
        "        Challenge_Use(messageIndex);",
        "        (void)messageIndex;",
    ),
    "SWR-021 中身の誤りで断るときは、使い終わりにしない": (
        SEC,
        "        Challenge_Use(messageIndex);",
        "        if (payload[0] <= 1U)\n        {\n            Challenge_Use(messageIndex);\n        }",
    ),
    "SWR-021 認証に落ちたら使い終わりにする": (
        SEC,
        '            Dem_Report("AUTH_FAILED", message->name);',
        '            Challenge_Use(messageIndex);\n            Dem_Report("AUTH_FAILED", message->name);',
    ),
    "SWR-020 認証の前に、前の問いを無効にする": (
        SEC,
        "    if (counter <= last)",
        "    if (message->role == BSW_ROLE_START)\n    {\n"
        "        Challenge_Use(message->commandIndex);\n    }\n"
        "    if (counter <= last)",
    ),
    "SWR-020 問いを毎回同じ値にする": (
        "bsw/crypto/Crypto.c",
        "wc_RNG_GenerateBlock(&rng, output, length) == 0",
        "memset(output, 0x5A, length) != NULL",
    ),
    "SWR-020 乱数の失敗を見ない": (
        CHAL,
        "if (Csm_RandomGenerate(issued->value, CHALLENGE_LENGTH) != E_OK)",
        "if (Csm_RandomGenerate(issued->value, CHALLENGE_LENGTH) == 0xFFU)",
    ),
    "SWR-020 送信の失敗を見ない": (
        CHAL,
        "else if (SecPdu_Send(command->challengeIndex, issued->value, NULL) == E_OK)",
        "else if (SecPdu_Send(command->challengeIndex, issued->value, NULL) != 0xFFU)",
    ),
    "SWR-020 失敗しても前の問いを残す": (CHAL, "        issued->valid = false; /* 前の", "        /* 前の"),
    "SWR-015 開始の合図の中身を見ない": (CHAL, "if (bits != 0U)", "if (false)"),
    "SWR-022 頼んでいない問いに答える": (
        CHAL,
        "if (request->pending && request->arrived)",
        "if (true)",
    ),
    "SWR-022 答える時間を見ない": (
        CHAL,
        "request->pending && IsWithinTime(commandIndex, request->startTick);",
        "request->pending;",
    ),
    "SWR-022 1回だけにしない": (CHAL, "        request->pending = false;\n", ""),
    "SWR-022 断った問いで、待ちを取り消す": (
        SEC,
        '            Dem_Report("AUTH_FAILED", message->name);',
        "            if (message->role == BSW_ROLE_CHALLENGE)\n            {\n"
        "                Challenge_Init();\n            }\n"
        '            Dem_Report("AUTH_FAILED", message->name);',
    ),
    "SWR-023 あきらめたことを記録しない": (
        CHAL,
        '                Dem_Report("CHALLENGE_TIMEOUT", Bsw_Messages[i].name);\n',
        "",
    ),
    "SWR-023 2回目の操作で数え直さない": (
        CHAL,
        "    request->pending = (result == E_OK);\n"
        "    request->arrived = false; /* 前の操作への問いには答えない */\n"
        "    request->startTick = Os_GetTick();",
        "    if (!request->pending)\n    {\n        request->startTick = Os_GetTick();\n    }\n"
        "    request->pending = (result == E_OK);\n    request->arrived = false;",
    ),
    "SWR-023 開始の合図を送れなくても待つ": (
        CHAL,
        "request->pending = (result == E_OK);",
        "request->pending = true;",
    ),
    "SWR-030 替える鍵の番号を見ない": (KEYM, "(payload[0] == message->targetKeyId)", "true"),
    "SWR-030 残りの 0 を見ない": (KEYM, "(rest == 0U)", "true"),
    "SWR-030 更新専用の鍵と同じ値を受け入れる": (
        KEYM,
        "(keyId != targetKeyId) && Csm_IsKeyEqual(",
        "(keyId != targetKeyId) && (Bsw_Messages[i].role != BSW_ROLE_KEY_UPDATE) && Csm_IsKeyEqual(",
    ),
    "SWR-030 更新専用の鍵とだけ比べる": (
        KEYM,
        "(keyId != targetKeyId) && Csm_IsKeyEqual(",
        "(targetKeyId != 0U) && (Bsw_Messages[i].role == BSW_ROLE_KEY_UPDATE) && Csm_IsKeyEqual(",
    ),
    "SWR-030 今と同じ鍵の送り直しを断る": (
        KEYM,
        "(keyId != targetKeyId) && Csm_IsKeyEqual(",
        "(targetKeyId != 0U) && Csm_IsKeyEqual(",
    ),
    "SWR-036 車の状態を見ない": (
        KEYM,
        "if (motion == BSWM_MOTION_STOPPED)",
        "motion = BSWM_MOTION_STOPPED;\n    if (false)",
    ),
    "SWR-036 分からないときは替える": (
        KEYM,
        "if (motion == BSWM_MOTION_STOPPED)",
        "motion = (motion == BSWM_MOTION_MOVING) ? BSWM_MOTION_MOVING : BSWM_MOTION_STOPPED;\n    if (false)",
    ),
    "SWR-036 走行中の理由を取り違える": (
        KEYM,
        '"KEY_UPDATE_DENIED_MOVING"',
        '"KEY_UPDATE_DENIED_SPEED_UNKNOWN"',
    ),
    "SWR-036 分からないときの理由を取り違える": (
        KEYM,
        '"KEY_UPDATE_DENIED_SPEED_UNKNOWN"',
        '"KEY_UPDATE_DENIED_MOVING"',
    ),
    "SWR-036 断ったときも、問い・待ちを取り消す": (
        KEYM,
        "    else if (!IsVehicleStopped(messageIndex))\n    {\n",
        "    else if (!IsVehicleStopped(messageIndex))\n    {\n        Challenge_Init();\n",
    ),
    "SWR-036 断ったときに、中身の誤りも記録する": (
        KEYM,
        "    else if (!IsVehicleStopped(messageIndex))\n    {\n",
        "    else if (!IsVehicleStopped(messageIndex))\n    {\n        result = E_NOT_OK;\n",
    ),
    "SWR-036 鍵を保存したあとで確かめる": (
        KEYM,
        "(!IsVehicleStopped(messageIndex))",
        "((Csm_KeyUpdate(message->targetKeyId, &payload[KEY_OFFSET]) == E_OK) &&\n"
        "              (!IsVehicleStopped(messageIndex)))",
    ),
    "SWR-036 中身の確かめより先に見る": (
        KEYM,
        "if (!IsPayloadValid(message, payload))",
        "if (IsVehicleStopped(messageIndex) && (!IsPayloadValid(message, payload)))",
    ),
    "SWR-036 認証の前に見る": (
        SEC,
        "            VerifyAndDeliver(parsed.messageIndex, parsed.counter, data);\n",
        "                    if ((Bsw_Messages[parsed.messageIndex].role == BSW_ROLE_KEY_UPDATE) &&\n"
        "                        (BswM_GetVehicleMotion() != BSWM_MOTION_STOPPED))\n"
        "                    {\n"
        "                        Dem_Report((BswM_GetVehicleMotion() == BSWM_MOTION_MOVING)\n"
        '                                       ? "KEY_UPDATE_DENIED_MOVING"\n'
        '                                       : "KEY_UPDATE_DENIED_SPEED_UNKNOWN",\n'
        "                                   Bsw_Messages[parsed.messageIndex].name);\n"
        "                    }\n"
        "                    else\n"
        "                    {\n"
        "                        VerifyAndDeliver(parsed.messageIndex, parsed.counter, data);\n"
        "                    }\n",
    ),
    "SWR-036 カウンターを保存する前に見る": (
        SEC,
        "    if (held->active)\n",
        "    if ((message->role == BSW_ROLE_KEY_UPDATE) && (BswM_GetVehicleMotion() == BSWM_MOTION_MOVING))\n"
        '    {\n        Dem_Report("KEY_UPDATE_DENIED_MOVING", message->name);\n    }\n'
        "    else if (held->active)\n",
    ),
    "SWR-036 起動の直後を停車中とみなす": (
        BSWM,
        "{\n    Motion = BSWM_MOTION_UNKNOWN;",
        "{\n    Motion = BSWM_MOTION_STOPPED;",
    ),
    "SWR-036 決まりにない値で、前の知らせを残す": (
        BSWM,
        "? motion : BSWM_MOTION_UNKNOWN;",
        "? motion : Motion;",
    ),
    "SWR-036 決まりにない値を、RTE で捨てる": (
        RTE,
        "    BswM_SetVehicleMotion(value);\n",
        "    if (value <= BSWM_MOTION_STOPPED)\n    {\n        BswM_SetVehicleMotion(value);\n    }\n",
    ),
    "SWR-036 ecu_a のしきい値の「以上」を「より大きい」にする": (
        SPEED_SENDER,
        "speed >= SPEEDSENDER_MOVING_SPEED_KMH",
        "speed > SPEEDSENDER_MOVING_SPEED_KMH",
    ),
    "SWR-036 ecu_a が読めない車速で、停車中と知らせる": (
        SPEED_SENDER,
        "        motion = VEHICLEMOTION_UNKNOWN;\n",
        "        motion = VEHICLEMOTION_STOPPED;\n",
    ),
    "SWR-036 ecu_a が 200 ms ごとにだけ知らせる": (
        YAML,
        "SpeedSender_ReportMotion, period_ms: 10 }",
        "SpeedSender_ReportMotion, period_ms: 200 }",
    ),
    "SWR-036 ecu_b が、解錠の要求のある周期だけ知らせる": (
        SWC,
        "    (void)Rte_Write_SmartUnlock_VehicleMotion(motion); /* 失敗しない。BSW が値を確かめる */\n"
        "    requested = (Rte_Receive_SmartUnlock_UnlockRequest(&request) == E_OK) &&"
        " (request == KEYREQUEST_UNLOCK);\n",
        "    requested = (Rte_Receive_SmartUnlock_UnlockRequest(&request) == E_OK) &&"
        " (request == KEYREQUEST_UNLOCK);\n"
        "    if (requested)\n    {\n        (void)Rte_Write_SmartUnlock_VehicleMotion(motion);"
        " /* 失敗しない。BSW が値を確かめる */\n    }\n",
    ),
    "SWR-036 車速を、解錠用の鍵で守る": (YAML, "    key: SPEED\n", "    key: UNLOCK_CMD\n", 3),
    "整備で、鍵より先にカウンターを消す": (
        MAINTENANCE,
        "    yield from _write_keys(bench, keys)\n    yield from _clear_counters(bench, keys)\n",
        "    yield from _clear_counters(bench, keys)\n    yield from _write_keys(bench, keys)\n",
    ),
    "整備で、更新専用の鍵を残す": (
        MAINTENANCE,
        "{**shared, own: secrets.token_bytes(16)}",
        "{**shared, own: bench.update_keys[ecu]}",
    ),
    "SWR-030 鍵の比べ方が、一部のバイトだけになる": (
        CSM,
        "difference |= (uint8_t)(key[i] ^ value[i]);",
        "difference = (uint8_t)(key[i] ^ value[i]);",
    ),
    "SWR-030 断る前に、問い・待ちを取り消す": (
        KEYM,
        "    Std_ReturnType result = E_OK;\n",
        "    Std_ReturnType result = E_OK;\n\n    Challenge_Init();\n",
    ),
    "SWR-030 更新を SWC へ渡す": (
        SEC,
        "result = KeyM_OnUpdate(messageIndex, counter, payload);",
        "(void)counter;\n        result = Rte_OnMessage(messageIndex, payload);",
    ),
    "SWR-037 起動のときに比べない": (ECUM, "KeyM_Init(&first, &second) != E_OK", "(first + second) != 0U"),
    "SWR-037 カウンターを読んだあとで比べる": (
        ECUM,
        "    else if (KeyM_Init(&first, &second) != E_OK)\n",
        "    else if ((SecPdu_Init() == E_OK) && (KeyM_Init(&first, &second) != E_OK))\n",
    ),
    "SWR-037 CAN の口を開いたあとで比べる": (
        ECUM,
        "    else if (KeyM_Init(&first, &second) != E_OK)\n",
        "    else if ((CanIf_Init(interfaceName) == E_OK) && (KeyM_Init(&first, &second) != E_OK))\n",
    ),
    "SWR-037 隣どうしのメッセージの鍵だけを比べる": (
        KEYM,
        "(j < Bsw_MessageCount) && (check == E_OK)",
        "(j < Bsw_MessageCount) && (j == (i + 1U)) && (check == E_OK)",
    ),
    "SWR-037 最後の鍵とだけ比べる": (
        KEYM,
        "(a != b) && Csm_AreKeysEqual(a, b)",
        "(a != b) && (j == (Bsw_MessageCount - 1U)) && Csm_AreKeysEqual(a, b)",
    ),
    "SWR-037 最初の1バイトだけを比べる": (
        CSM,
        "(second != NULL) && Csm_IsKeyEqual(firstKeyId, second)",
        "(second != NULL) && (FindKey(firstKeyId)[0] == second[0])",
    ),
    "SWR-037 違う鍵でも起動しない": (KEYM, "(a != b) && Csm_AreKeysEqual(a, b)", "a != b"),
    # 値を持つ Csm の中で、標準エラー（2）へそのまま書く
    "SWR-037 標準エラーに鍵の値を出す": (
        CSM,
        "    return (second != NULL) && Csm_IsKeyEqual(firstKeyId, second);\n",
        "    extern long write(int file, const void *data, size_t length);\n\n"
        "    return (second != NULL) && Csm_IsKeyEqual(firstKeyId, second) &&\n"
        "           (write(2, second, CSM_KEY_LENGTH) > 0);\n",
    ),
    "SWR-031 保存しないで、使う鍵だけを替える": (
        CSM,
        "result = NvM_WriteKey(keyId, value);",
        "result = E_OK;",
    ),
    "SWR-031 保存の失敗を見ない": (
        CSM,
        "            if (result == E_OK)\n            {\n                (void)memcpy(Slots",
        "            result = E_OK;\n            if (result == E_OK)\n            {\n"
        "                (void)memcpy(Slots",
    ),
    "SWR-031 保存の前に、使う鍵を替える": (
        CSM,
        "            result = NvM_WriteKey(keyId, value);",
        "            (void)memcpy(Slots[i].value, value, CSM_KEY_LENGTH);\n"
        "            result = NvM_WriteKey(keyId, value);",
    ),
    "SWR-031 一時のファイルを使わず、直に上書きする": (
        NVM,
        'MakePath(temporary, name, ".new")',
        'MakePath(temporary, name, ".bin")',
    ),
    "SWR-031 ファイルを記憶装置に書き込まない": (
        NVM,
        "(write(file, record, length) == (ssize_t)length) && (fsync(file) == 0);",
        "(write(file, record, length) == (ssize_t)length);",
    ),
    "SWR-031 鍵のフォルダでなく、カウンターのフォルダを書き込む": (
        NVM,
        "CheckFolder(name->variable, true)",
        "CheckFolder(NVM_FOLDER, true)",
    ),
    "SWR-031 鍵のファイルの名前を、2つの ECU で同じにする": (
        NVM,
        "name->kind, Bsw_EcuName, name->id",
        "name->kind, (name->kind[0] == 'k') ? \"ecu_b\" : Bsw_EcuName, name->id",
    ),
    "SWR-032 反転した値と比べない": (NVM, "if (wrong == 0U)", "if ((wrong == 0U) || (result == E_NOT_OK))"),
    "SWR-033 保存だけして、使う鍵を替えない": (
        CSM,
        "                (void)memcpy(Slots[i].value, value, CSM_KEY_LENGTH);\n",
        "",
    ),
    "SWR-033 問い・待ちを取り消さない": (KEYM, "        Challenge_Init();\n", ""),
    "SWR-033 更新でカウンターを 0 に戻す": (
        SEC,
        "    if (message->role == BSW_ROLE_COMMAND)\n    {\n        /* 認証に通った",
        "    if (message->role == BSW_ROLE_KEY_UPDATE)\n    {\n"
        "        (void)memset(Counter, 0, sizeof(Counter));\n    }\n"
        "    if (message->role == BSW_ROLE_COMMAND)\n    {\n        /* 認証に通った",
    ),
    "SWR-034 返事を、替える前に（前の鍵で）送る": (
        KEYM,
        "    else if (Csm_KeyUpdate(",
        "    else if (SendStatus(message->statusIndex, counter), Csm_KeyUpdate(",
    ),
    "SWR-034 保存に失敗しても返事をする": (
        KEYM,
        '        Dem_Report("KEY_STORE_FAILED", message->name);',
        '        Dem_Report("KEY_STORE_FAILED", message->name);\n'
        "        SendStatus(message->statusIndex, counter);",
    ),
    "SWR-034 返事に、違うカウンターを入れる": (
        KEYM,
        "uint64_t rest = counter;",
        "uint64_t rest = counter + 1U;",
    ),
    "SWR-034 鍵を標準エラーに出す": (
        NVM,
        "    result = Replace(&name, record,",
        "    (void)fwrite(key, 1U, CSM_KEY_LENGTH, stderr);\n    result = Replace(&name, record,",
    ),
    "SWR-034 鍵を 16 進で標準出力に出す": (
        NVM,
        "        record[i] = key[i];\n",
        '        record[i] = key[i];\n        (void)printf("%02x%s", key[i], (i == 15U) ? "\\n" : "");\n',
    ),
    # 走行中の解錠を断る（DTE-18）
    "SWR-043 車速を見ずに解錠する": (
        SWC,
        "requested = IsUnlockAllowed(motion);",
        "(void)IsUnlockAllowed(motion);",
    ),
    "SWR-043 境目を1つずらす": (
        SWC,
        "speed >= SMARTUNLOCK_MOVING_SPEED_KMH",
        "speed > SMARTUNLOCK_MOVING_SPEED_KMH",
    ),
    "SWR-043 分からない車速を停車とみなす": (
        SWC,
        "    bool allowed = false;\n",
        "    bool allowed = false;\n\n    if (motion == VEHICLEMOTION_UNKNOWN)\n    {\n"
        "        return true;\n    }\n",
    ),
    "SWR-043 断ったときにタイマーを数え直す": (
        SWC,
        "(void)Rte_Send_SmartUnlock_UnlockDenied(UNLOCKDENIED_MOVING);",
        "(void)Rte_Send_SmartUnlock_UnlockDenied(UNLOCKDENIED_MOVING);\n        ElapsedTicks = 0U;",
    ),
    "SWR-043 断った要求を持ち越す": (
        SWC,
        "    if (requested)\n    {\n        /* 断った要求は、要求がないのと同じ。",
        "    static bool held = false;\n    requested = requested || held;\n"
        "    held = requested && (speed >= SMARTUNLOCK_MOVING_SPEED_KMH);\n"
        "    if (requested)\n    {\n        /* 断った要求は、要求がないのと同じ。",
    ),
    "SWR-043 走行中の理由を出さない": (
        SWC,
        "(void)Rte_Send_SmartUnlock_UnlockDenied(UNLOCKDENIED_MOVING);",
        "allowed = false;",
    ),
    "SWR-043 車速が分からない理由を出さない": (
        SWC,
        "(void)Rte_Send_SmartUnlock_UnlockDenied(UNLOCKDENIED_SPEED_UNKNOWN);",
        "allowed = false;",
    ),
    "SWR-043 断った周期の残りの処理を飛ばす": (
        SWC,
        "requested = IsUnlockAllowed(motion);",
        "if (!IsUnlockAllowed(motion))\n        {\n            return;\n        }",
    ),
    "SWR-042 要求があるときだけ車速を読む": (
        SWC,
        "    if (Rte_Read_SmartUnlock_VehicleSpeed(&speed) != E_OK)\n    {\n"
        "        speed = VEHICLESPEED_UNKNOWN;\n    }\n"
        "    else\n    {\n        /* 読めた値を使う */\n    }\n"
        "    motion = ToMotion(speed);\n    (void)Rte_Write_SmartUnlock_VehicleMotion(motion);"
        " /* 失敗しない。BSW が値を確かめる */\n"
        "    requested = (Rte_Receive_SmartUnlock_UnlockRequest(&request) == E_OK) && "
        "(request == KEYREQUEST_UNLOCK);\n",
        "    requested = (Rte_Receive_SmartUnlock_UnlockRequest(&request) == E_OK) && "
        "(request == KEYREQUEST_UNLOCK);\n"
        "    if (requested && (Rte_Read_SmartUnlock_VehicleSpeed(&speed) != E_OK))\n    {\n"
        "        speed = VEHICLESPEED_UNKNOWN;\n    }\n"
        "    motion = ToMotion(speed);\n    (void)Rte_Write_SmartUnlock_VehicleMotion(motion);"
        " /* 失敗しない。BSW が値を確かめる */\n",
    ),
    "SWR-042 車速の古さを見ない": (RTE, ">= {{ p.max_age_macro }})", ">= UINT32_MAX)"),
    "SWR-042 古さの境目を1周期ずらす": (
        RTE,
        ">= {{ p.max_age_macro }})",
        "> {{ p.max_age_macro }})",
    ),
    "SWR-042 古くなった値を固定しない": (
        RTE,
        "        Buffer_{{ p.id }} = {{ p.type | upper }}_{{ p.initial }};\n    }\n",
        "        *value = {{ p.type | upper }}_{{ p.initial }};\n        return E_OK;\n    }\n",
    ),
    "SWR-042 最初の車速を 0 km/h にする": (
        RTE,
        "static {{ p.type }}_t Buffer_{{ p.id }} = {{ p.type | upper }}_{{ p.initial }};",
        "static {{ p.type }}_t Buffer_{{ p.id }} = "
        '{{ "0U" if p.type == "VehicleSpeed" else p.type | upper ~ "_" ~ p.initial }};',
    ),
    "SWR-042 範囲外の車速が届いたら、前の値を残す": (
        RTE,
        "\n        Buffer_{{ p.id }} = {{ p.type | upper }}_UNKNOWN;",
        '{{ "" if p.max_age_macro is defined else "Buffer_" ~ p.id ~ " = " ~ p.type | upper ~ "_UNKNOWN;" }}',
    ),
    "SWR-040 読めない車速の入力で、前の値を送る": (
        RTE,
        "\n        Buffer_{{ p.id }} = {{ p.type | upper }}_UNKNOWN;",
        '{{ "" if p.type == "VehicleSpeed" and p.io is defined else '
        '"Buffer_" ~ p.id ~ " = " ~ p.type | upper ~ "_UNKNOWN;" }}',
    ),
    "SWR-040 読めなかった車速をそのまま送る": (
        SPEED_SENDER,
        "        speed = VEHICLESPEED_UNKNOWN;\n",
        "        (void)speed;\n",
    ),
    "SWR-042 範囲の上を1つ広げる": (
        GENERATE,
        'low, high = value_type["range"]["min"], value_type["range"]["max"]',
        'low, high = value_type["range"]["min"], value_type["range"]["max"] + 1',
    ),
    "SWR-041 車速だけ、問いがなくても受け入れる": (
        SEC,
        "        ready = Challenge_GetValid(messageIndex, challenge);",
        "        ready = Challenge_GetValid(messageIndex, challenge) ||\n"
        "                (Bsw_Messages[messageIndex].dataId == 0x140U);",
    ),
    "SWR-041 車速だけ、問いを含めずに計算したものも受け入れる": (
        SEC,
        "if (Csm_AeadDecrypt(message->keyId, &in, payload) != E_OK)",
        "if ((Csm_AeadDecrypt(message->keyId, &in, payload) != E_OK) &&\n"
        "            ((message->dataId != 0x140U) ||\n"
        "             (Csm_AeadDecrypt(message->keyId,\n"
        "                              &(const Csm_AeadInput){.nonce = in.nonce, .aad = in.aad,\n"
        "                                  .aadLength = SECPDU_AAD_BASE_LENGTH, .input = in.input,\n"
        "                                  .inputLength = in.inputLength, .tag = in.tag},\n"
        "                              payload) != E_OK)))",
    ),
    # DTE-36：カバレッジで見つけた、どのテストも通っていなかった守り
    "SWR-013 メッセージの上限を見ない（SecPdu）": (
        SEC,
        "Bsw_MessageCount > BSW_MAX_MESSAGES",
        "Bsw_MessageCount > 200U",
    ),
    "SWR-013 メッセージの上限を見ない（Csm）": (
        CSM,
        "Bsw_MessageCount > BSW_MAX_MESSAGES",
        "Bsw_MessageCount > 200U",
    ),
    "SWR-013 起動の前の受信を通す": (
        SEC,
        "    if (Initialized)\n",
        "    if (Initialized || (length > 0U))\n",
    ),
    "SWR-013 読めないファイルを工場出荷の状態とみなす": (
        NVM,
        "result = (errno == ENOENT) ? E_NO_DATA : E_NOT_OK;",
        "result = E_NO_DATA;",
    ),
    "SWR-014 受信だけのメッセージを送る": (SEC, " && Bsw_Messages[messageIndex].isTx)", ")"),
    "SWR-014 範囲外の番号を見ない（口）": (
        SEC,
        "    if (messageIndex < Bsw_MessageCount)\n",
        "    if (messageIndex < 255U)\n",
    ),
    "SWR-014 範囲外の番号を見ない（送信）": (
        SEC,
        "(Initialized && (messageIndex < Bsw_MessageCount) && ",
        "(Initialized && ",
    ),
    "SWR-010 暗号化に失敗しても送る": (
        TX,
        "    if (result == E_OK)\n    {\n        result = CanIf_Transmit(",
        "    if (result <= E_NOT_OK)\n    {\n        result = CanIf_Transmit(",
    ),
    "SWR-010 知らない鍵の暗号化を成功にする": (CSM, "E_NOT_OK : Crypto_Encrypt", "E_OK : Crypto_Encrypt"),
    "SWR-010 知らない鍵の復号を成功にする": (CSM, "E_NOT_OK : Crypto_Decrypt", "E_OK : Crypto_Decrypt"),
    "SWR-030 知らない鍵で同じと答える": (
        CSM,
        "return (key != NULL) && (difference == 0U);",
        "return (difference == 0U);",
    ),
    "SWR-001 UNLOCK でない値も送る": (
        KEY_RECEIVER,
        " && (request == KEYREQUEST_UNLOCK))",
        ")",
    ),
    "SWR-001 届いていなくても送る": (
        KEY_RECEIVER,
        "KeyInput(&request) == E_OK)",
        "KeyInput(&request) <= E_NO_DATA)",
    ),
    "SWR-015 ecu_a が CAN の値を受け取る": (
        RTE,
        "    (void)messageIndex;\n    (void)payload;\n",
        "    (void)payload;\n    result = (messageIndex == 0U) ? E_OK : E_NOT_OK;\n",
    ),
    "入力が閉じても終わらない": (ECUM, "Running = (size < 0) && (errno == EINTR);", "Running = true;"),
    "終わりの命令のあとの行も実行する": (ECUM, "(i < size) && Running", "i < size"),
    "解析（C） 長さを見ない": (
        PARSE,
        "if (frame->length != (SECPDU_OVERHEAD + entry->payloadLength))",
        "if (frame->length == 255U)",
    ),
    "解析（C） 1つ短い長さを受け入れる": (
        PARSE,
        "if (frame->length != (SECPDU_OVERHEAD + entry->payloadLength))",
        "if ((frame->length + 1U) != (SECPDU_OVERHEAD + entry->payloadLength))",
    ),
    "解析（C） カウンターの並びを逆にする": (PARSE, "| data[i];", "| data[7U - i];"),
    "解析（C） 送る側の ID も受ける": (PARSE, "(!entry->isTx) && ", ""),
    "解析（C） ID を比べない": (PARSE, "(entry->canId == frame->canId)", "(frame->canId != 0U)"),
    # 保存を待つ間も周期を止めない（DTE-47）
    "SWR-024 保存の終わりを待たずに渡す": (
        SEC,
        "const NvM_Status status = NvM_GetStatus(Bsw_Messages[first].dataId);",
        "const NvM_Status status = NVM_DONE;",
    ),
    "SWR-013 保存に失敗しても渡す": (SEC, "Finish(first, status == NVM_DONE);", "Finish(first, ready);"),
    "SWR-012 保存中のカウンターと比べない": (
        SEC,
        "held->active ? held->highest : Counter[messageIndex];",
        "(held == NULL) ? 0U : Counter[messageIndex];",
    ),
    "SWR-024 届いた順でなく、保存できた順に渡す": (
        SEC,
        "        const uint8_t first = Order[0];\n",
        "        if ((HeldCount > 1U) && (NvM_GetStatus(Bsw_Messages[Order[0]].dataId) == NVM_BUSY))\n"
        "        {\n            const uint8_t swap = Order[0];\n\n"
        "            Order[0] = Order[1];\n            Order[1] = swap;\n        }\n"
        "        const uint8_t first = Order[0];\n",
    ),
    "SWR-024 遅れたフレームも渡す": (
        SEC,
        "else if ((Os_GetTick() - held->tick) >= (HOLD_LIMIT_MS / Bsw_TickMs))",
        "else if (false)",
    ),
    "SWR-024 遅れの境目を1周期ずらす": (
        SEC,
        ">= (HOLD_LIMIT_MS / Bsw_TickMs)",
        "> (HOLD_LIMIT_MS / Bsw_TickMs)",
    ),
    "SWR-024 保存中に届いた分を毎回記録する": (SEC, "        held->busyReported = true;\n", ""),
    "SWR-033 替えた鍵で守った、保存中のフレームを渡す": (
        KEYM,
        "        SecPdu_DropHeld(message->targetKeyId);\n",
        "",
    ),
    "SWR-033 ほかの鍵で守った、保存中のフレームも捨てる": (
        SEC,
        "Held[i].active && (Bsw_Messages[i].keyId == keyId)",
        "Held[i].active && (keyId != 0U)",
    ),
    "SWR-036 届いた時点の車の状態を見ない": (
        KEYM,
        "uint8_t motion = MotionAtArrival[messageIndex];",
        "uint8_t motion = (messageIndex == UINT8_MAX) ? MotionAtArrival[0] : BSWM_MOTION_STOPPED;",
    ),
    "SWR-036 保存のあとの車の状態を見ない": (
        KEYM,
        "        motion = BswM_GetVehicleMotion();\n",
        "        motion = BSWM_MOTION_STOPPED;\n",
    ),
    "SWR-036 車速を渡した周期に、鍵の更新も渡す": (
        SEC,
        "                DataDelivered = true;\n",
        "                DataDelivered = false;\n",
    ),
    "SWR-036 問い付きの車速を渡した周期に、鍵の更新も渡す": (
        SEC,
        "(role == BSW_ROLE_PLAIN) || (role == BSW_ROLE_COMMAND)",
        "role == BSW_ROLE_PLAIN",
    ),
    "SWR-012 保存を待つ間に捨てたフレームの番号を覚えない": (
        SEC,
        "    if (newerDropped)",
        "    if (newerDropped && (messageIndex == UINT8_MAX))",
    ),
    "SWR-012 捨てた番号の保存に失敗したら忘れる": (
        SEC,
        "        Counter[messageIndex] = held->counter; /* 捨てた",
        "        /* 捨てた",
    ),
    "SWR-024 遅れて捨てた車速のあとも、前の車速を信じる": (
        SEC,
        "inTime = Release(messageIndex);",
        "(void)Release(messageIndex);",
    ),
    "SWR-024 待つ間に車速を捨てても、前の車速を信じる": (
        SEC,
        "(newerDropped || (!inTime))",
        "(!inTime)",
    ),
    "SWR-024 保存に失敗したときだけ、捨てた車速のあとも前の車速を信じる": (
        SEC,
        "(newerDropped || (!inTime))",
        "((newerDropped && stored) || (!inTime))",
    ),
    "SWR-042 渡せなかった車速を「分からない」にしない": (
        RTE,
        "{% if lost %}",
        "{% if false %}",
    ),
    "SWR-012 捨てたフレームの番号と比べない": (
        SEC,
        "held->active ? held->highest : Counter[messageIndex]",
        "held->active ? held->counter : Counter[messageIndex]",
    ),
    "SWR-024 捨てたフレームの中身を渡す": (
        SEC,
        "    if (held->dropped)\n    {\n        /*",
        "    if (held->dropped && (held->counter == 0U))\n    {\n        /*",
    ),
    "SWR-036 渡したことを、呼び出しのたびに忘れる": (
        SEC,
        "    static uint32_t deliveredTick = 0U;\n    bool ready = true;\n",
        "    static uint32_t deliveredTick = 0U;\n    bool ready = true;\n    DataDelivered = false;\n",
    ),
    "SWR-022 操作の前に届いた問いに答える": (
        CHAL,
        "if (request->pending && request->arrived)",
        "if (request->pending)",
    ),
    "SWR-022 保存を待つ間に時間切れにする": (
        CHAL,
        "if (Waiting[i].pending && (!Waiting[i].arrived))",
        "if (Waiting[i].pending)",
    ),
    "SWR-023 保存できなかった問いを待ち続ける": (
        CHAL,
        "    Waiting[commandIndex].arrived = false;\n",
        "    (void)commandIndex;\n",
    ),
    "SWR-014 起動のときの予約の失敗を見ない": (
        TX,
        "result = NvM_WriteCounter(Bsw_Messages[messageIndex].dataId, ReservedTo[messageIndex]);",
        "(void)NvM_WriteCounter(Bsw_Messages[messageIndex].dataId, ReservedTo[messageIndex]);",
    ),
    "SWR-014 次の予約を、保存が終わる前に使う": (
        TX,
        "        if (status == NVM_DONE)\n",
        "        if (status != NVM_FAILED)\n",
    ),
    "SWR-014 予約を1つの欄にだけ書く": (
        TX,
        "ReservingTo[messageIndex], true);",
        "ReservingTo[messageIndex], false);",
    ),
    "SWR-013 鍵の更新のカウンターを1つの欄にだけ書く": (
        SEC,
        "Bsw_Messages[messageIndex].role == BSW_ROLE_KEY_UPDATE);",
        "Bsw_Messages[messageIndex].role == BSW_ROLE_PLAIN);",
    ),
    "SWR-013 新しいほうの欄に上書きする": (NVM, "job->next = SLOT_COUNT - 1U - i;", "job->next = i;"),
    "SWR-013 失敗したあとで、書く欄を替える": (
        NVM,
        "        if (ok)\n        {\n            job->next",
        "        if (ok || (times > 0U))\n        {\n            job->next",
    ),
    "SWR-013 小さいほうの欄を読む": (NVM, "(stored > *value)", "(stored < *value)"),
    "SWR-013 欄の反転した値と比べない": (
        NVM,
        "return *value == ~inverted;",
        "return (*value == ~inverted) || (inverted != 1U);",
    ),
    "SWR-013 欄を記憶装置に書き込まない": (
        NVM,
        "(ssize_t)sizeof(record)) &&\n                 (fsync(file) == 0);",
        "(ssize_t)sizeof(record));",
    ),
    "SWR-024 頼まれた保存を残して止まる": (
        NVM,
        "if ((sem_wait(&job->wake) == 0) && (atomic_load(&job->status) == NVM_BUSY))",
        "if ((sem_wait(&job->wake) == 0) && (!atomic_load(&Stopping)) &&\n"
        "            (atomic_load(&job->status) == NVM_BUSY))",
    ),
}

# ファジング（tools/fuzz.sh）だけで見つかるかを見る。CI と同じ種・件数で流し、期待した番号で止まれば OK。
# 番号は docs/test-plans/DTE-15.md の F-1〜F-7
# 守りの名前 → （流す ECU、期待する番号、（ファイル、元の文、外した文））
# 流す ECU が parse のものは、C と Rust の解析を比べる版（docs/test-plans/DTE-20.md の #9）。単体は流さない
FUZZ_MUTANTS: dict[str, tuple[str, str, Change]] = {
    # 専用の版でなく、ECU ごとの版でも、違いを見つけられるか
    "Rust カウンターの並びを逆にする（ecu_b のフレーム）": (
        "ecu_b",
        "C-RUST",
        (RUST, "from_be_bytes", "from_le_bytes"),
    ),
    "Rust 長さを見ない": ("parse", "C-RUST", (RUST, "if data.len() == expected =>", "if expected > 0 =>")),
    "Rust 1つ短い長さを受け入れる": (
        "parse",
        "C-RUST",
        (RUST, "if data.len() == expected =>", "if data.len() + 1 == expected =>"),
    ),
    "Rust カウンターの並びを逆にする": ("parse", "C-RUST", (RUST, "from_be_bytes", "from_le_bytes")),
    "Rust 送る側の ID も受ける": ("parse", "C-RUST", (RUST, "entry.is_tx || ", "")),
    "Rust ID を比べない": ("parse", "C-RUST", (RUST, "entry.can_id != can_id", "can_id == 0")),
    "M-1 長さを見ない": (
        "ecu_b",
        "F-2",
        (
            PARSE,
            "if (frame->length != (SECPDU_OVERHEAD + entry->payloadLength))",
            "if (frame->length == 255U)",
        ),
    ),
    "M-2 拡張 ID の印を消してから渡す": (
        "ecu_b",
        "F-2",
        (CANIF, "SecPdu_RxIndication(frame.can_id,", "SecPdu_RxIndication(frame.can_id & CAN_EFF_MASK,"),
    ),
    "M-3 認証の結果を見ない": ("ecu_b", "F-2", MUTANTS["SWR-010 認証の結果を見ない"]),
    "M-4 再送を見ない": ("ecu_a", "F-2", MUTANTS["SWR-012 再送を見ない"]),
    "M-5 問いを1回だけにしない": ("ecu_b", "F-4", MUTANTS["SWR-021 使い終わりにしない"]),
    "M-6a 替える鍵の番号を見ない": ("ecu_a", "F-6", MUTANTS["SWR-030 替える鍵の番号を見ない"]),
    "M-6b 残りの 0 を見ない": (
        "ecu_b",
        "F-6",
        (KEYM, "rest |= payload[i];", "rest |= (uint8_t)(payload[i] & 0U);"),
    ),
    "M-6c 更新専用の鍵と同じ値を受け入れる": (
        "ecu_a",
        "F-6",
        MUTANTS["SWR-030 更新専用の鍵と同じ値を受け入れる"],
    ),
    "M-7 復号した中身の置き場を 23 バイトにする": (
        "ecu_b",
        "F-1",
        (SEC, "uint8_t payload[BSW_MAX_PAYLOAD] = {0};", "uint8_t payload[23] = {0};"),
    ),
    # 予約（1024 回分）は起動のときに取るので、1つの入力の中では使い切れない。使い切る所は test_held で見る
    "M-8 保存した範囲の外のカウンターで送る": (
        "ecu_a",
        "F-3",
        (TX, "LastUsed[messageIndex] + 1U,", "LastUsed[messageIndex] + 1U + COUNTER_RESERVE,"),
    ),
    "M-9 認証の前にカウンターを進める": ("ecu_b", "F-7", MUTANTS["SWR-012 認証の前にカウンターを進める"]),
    "M-10 鍵の保存に失敗しても、新しい鍵を使う": (
        "ecu_a",
        "F-6",
        (
            CSM,
            "            if (result == E_OK)\n            {\n                (void)memcpy(Slots[i].value",
            "            if (result <= E_NOT_OK)\n            {\n                (void)memcpy(Slots[i].value",
        ),
    ),
    "M-11 頼んでいない問いに答える": ("ecu_a", "F-5", MUTANTS["SWR-022 頼んでいない問いに答える"]),
    # 違う問いで作った車速が通るので F-2。F-4 は、車速の問いが出ていない瞬間に当たった種でしか破れない
    "M-12a 解錠の問いを、車速にも使える": (
        "ecu_b",
        "F-2",
        (
            CHAL,
            "const IssuedChallenge *const issued = &Issued[commandIndex];",
            "const IssuedChallenge *const issued = &Issued[0];",
        ),
    ),
    "M-12b 車速の問いで、待っている解錠の要求を送る": (
        "ecu_a",
        "F-5",
        # 届いた時点と答える時点の両方で確かめるので、組の番号を全部取り違えさせる
        (SEC, "(message->commandIndex", "(0U", 4),
    ),
    "M-13 範囲外の車速を断らない": ("ecu_b", "F-7", MUTANTS["SWR-042 範囲の上を1つ広げる"]),
    "M-14 停車中でなくても鍵を替える": ("ecu_b", "F-6", MUTANTS["SWR-036 車の状態を見ない"]),
    "M-15 車速の鍵と同じ値を受け入れる": ("ecu_a", "F-6", MUTANTS["SWR-030 更新専用の鍵とだけ比べる"]),
    # 保存を待つ道（DTE-48）。DTE-47 で直した抜けを、1つずつ戻す
    "L-1a 車速を渡した周期に、鍵の更新も渡す": (
        "ecu_b",
        "F-8",
        MUTANTS["SWR-036 車速を渡した周期に、鍵の更新も渡す"],
    ),
    "L-1b 問い付きの車速を渡した周期に、鍵の更新も渡す": (
        "ecu_b",
        "F-8",
        MUTANTS["SWR-036 問い付きの車速を渡した周期に、鍵の更新も渡す"],
    ),
    "L-1c 渡したことを、呼び出しのたびに忘れる": (
        "ecu_b",
        "F-8",
        MUTANTS["SWR-036 渡したことを、呼び出しのたびに忘れる"],
    ),
    "L-2a 捨てたフレームの番号を覚えない": (
        "ecu_b",
        "F-7",
        MUTANTS["SWR-012 保存を待つ間に捨てたフレームの番号を覚えない"],
    ),
    "L-2b 捨てた番号の保存に失敗したら忘れる": (
        "ecu_b",
        "F-2",
        MUTANTS["SWR-012 捨てた番号の保存に失敗したら忘れる"],
    ),
    "L-2c 捨てた番号と比べない": ("ecu_b", "F-7", MUTANTS["SWR-012 捨てたフレームの番号と比べない"]),
    "L-3a 遅れて捨てた車速のあとも、前の車速を信じる": (
        "ecu_b",
        "F-7",
        MUTANTS["SWR-024 遅れて捨てた車速のあとも、前の車速を信じる"],
    ),
    "L-3b 待つ間に車速を捨てても、前の車速を信じる": (
        "ecu_b",
        "F-7",
        MUTANTS["SWR-024 待つ間に車速を捨てても、前の車速を信じる"],
    ),
    "L-3c 渡せなかった車速を「分からない」にしない": (
        "ecu_b",
        "F-8",
        MUTANTS["SWR-042 渡せなかった車速を「分からない」にしない"],
    ),
    "L-4a 保存できた順に渡す": ("ecu_b", "F-7", MUTANTS["SWR-024 届いた順でなく、保存できた順に渡す"]),
    "L-4b 保存の終わりを待たずに渡す": ("ecu_b", "F-3", MUTANTS["SWR-024 保存の終わりを待たずに渡す"]),
    "L-4c 捨てたフレームの中身を渡す": ("ecu_b", "F-7", MUTANTS["SWR-024 捨てたフレームの中身を渡す"]),
    "L-5 替えた鍵で守った、保存中のフレームを渡す": (
        "ecu_b",
        "F-7",
        MUTANTS["SWR-033 替えた鍵で守った、保存中のフレームを渡す"],
    ),
    # ここからは、試験の側を弱める。奥まで届いていない・途中で止まったことに気づけるか
    "W-1 前の解錠用の鍵で作ったフレームを入れない": (
        "ecu_b",
        "OLD_KEY_REJECTED",
        (
            FUZZ,
            "key = Model.previousKey;",
            "key = (Bsw_Messages[index].keyId == UnlockKeyId) ? key : Model.previousKey;",
        ),
    ),
    "W-2 取っておくフレームを、始めから壊しておく": (
        "ecu_b",
        "STASHED_UNLOCK_REJECTED",
        (
            FUZZ,
            "Stash[StashCount % SLOTS] = made.frame;",
            "made.frame.data[8] ^= 1U; Stash[StashCount % SLOTS] = made.frame;",
        ),
    ),
    "W-3 2回流して比べる所だけで止まる": (
        "ecu_a",
        "比べる前に止まった",
        (
            FUZZ,
            "    (void)atexit(PrintSummary);",
            '    for (int i = 1; i < *argc; i++) { if (!strcmp((*argv)[i], "-runs=5000")) { abort(); } }\n'
            "    (void)atexit(PrintSummary);",
        ),
    ),
    "W-4 保存を、いつもその場で終える": (
        "ecu_b",
        "NVM_BUSY",
        (FUZZ, "    SaveDelay[index] = delay;\n", "    SaveDelay[index] = delay * 0U;\n"),
    ),
}

# 生成器が悪い C を出す・生成した C の検査を外す。GEN_TESTS が落ちれば OK
GEN_TESTS = (
    "tests/ci/test_check_script.py",
    "tests/gen/test_generated_code.py",
    "tests/gen/test_reserved_names.py",
)
GEN_MUTANTS: dict[str, Change] = {
    "else を出さない": (
        RTE,
        "    else\n    {\n        /* 新しいものはない。*value は変えない */\n    }\n",
        "",
    ),
    "else の理由を書かない": (RTE, "        /* 型の決まりにない値。外へ出さない */\n", ""),
    "振り分けの default に、理由を書かずに return する": (
        RTE,
        "            /* 入力でない番号 */\n            break;\n",
        "            return result;\n",
    ),
    "字下げを崩す": (BSW_CFG, "     .canId = ", "  .canId = "),
    "1件を長い1行で出す": (BSW_CFG, "U,\n     .", "U, .", 8),
    "番号をじかに書く": (
        RTE,
        "IoHwAb_Write({{ p.io_macro }}, value)",
        "IoHwAb_Write({{ p.io_index }}U, value)",
    ),
    "使わない定数を出す": (
        RTE,
        "#define {{ p.byte_macro }} ({{ p.byte }}U)\n",
        "#define {{ p.byte_macro }} ({{ p.byte }}U)\n#define UNUSED_{{ p.byte_macro }} (0U)\n",
    ),
    "長すぎる tick_ms を断らない": (
        MODEL,
        'if config["tick_ms"] > MAX_TICK_MS:',
        'if config["tick_ms"] > 1000:',
    ),
    "tick_ms の上限を、待つ上限の半分にする": (MODEL, "MAX_TICK_MS = 66", "MAX_TICK_MS = 100"),
    "メッセージのない ECU を断らない": (MODEL, "    if count == 0:\n", "    if count < 0:\n"),
    "io のない ECU を断らない": (
        MODEL,
        '    if not any("io" in p for p in ports):\n',
        "    if ports is None:\n",
    ),
    "定数の名前の重なりを断らない": (
        MODEL,
        '    problems += _duplicates(f"{ecu_name} の C の定数", macros)\n',
        "",
    ),
    "C の言葉の名前を断らない": (MODEL, "    if name in C_WORDS:\n", "    if name is None:\n"),
    "BSW の名前を断らない": (MODEL, "    if name in BSW_NAMES:\n", "    if name is None:\n"),
    "_t を付けた型の名前を見ない": (
        MODEL,
        """ or _reserved(f"型 {t['name']}", f"{t['name']}_t")""",
        "",
    ),
    "Runnable の名前を見ない": (MODEL, "    for name in runnables:\n", "    for name in runnables[:0]:\n"),
    "定数の名前を見ない": (MODEL, "    for name in macros:\n", "    for name in macros[:0]:\n"),
    "名前の末尾の改行を断らない": (SCHEMA, r"$(?!\\n)", "$", NAME_PATTERNS),
    "BSW の名前の一覧から1つ落とす": (RESERVED, " Os_RunTick ", " "),
    "C の決まりの検査から、生成した C を外す": (
        CHECK,
        """$(find bsw ecu_a ecu_b "$CMAKE_DIR/generated" -name""",
        "$(find bsw ecu_a ecu_b -name",
    ),
    "整形の検査から、生成した C を外す": (CHECK, "find build/cmake/generated -name", "find bsw -name"),
}

# 部品の脆弱性の検査を弱める。tests/ci が落ちれば OK。番号は docs/test-plans/DTE-16.md の A-1〜A-8
AUDIT_MUTANTS: dict[str, tuple[str, str, str]] = {
    "A-4 調べられなくても緑にする": (AUDIT, "        return 2\n", "        return 0\n"),
    "A-4 知らない形の答えを0件とみなす": (
        AUDIT,
        'or not set(answer) <= {"vulns", "next_page_token"}',
        "",
    ),
    "A-4 1ページ目だけを読む": (AUDIT, "        if not token:\n", "        if True:\n"),
    "A-4 イメージの部品が0個でも進む": (AUDIT_IMAGE, "if packages == 0:", "if False:"),
    "A-4 赤を握りつぶす": (AUDIT_YML, "run: uv audit --locked", "run: uv audit --locked || true"),
    "A-4 イメージの赤を緑にする": (AUDIT_IMAGE, " --exit-code 1", ""),
    "A-5 古い版の答えを、件数だけで見る": (
        AUDIT,
        "if known not in ask(query):",
        "if not ask(query):",
    ),
    "A-5 古い uv を聞かない": (AUDIT, '    ("uv 0.8.0", uv_query("0.8.0"), "PYSEC-2026-2001"),\n', ""),
    "A-7 uv を Rust の部品として聞く": (AUDIT, '"ecosystem": "PyPI"', '"ecosystem": "crates.io"'),
    "A-7 今の uv を聞かない": (AUDIT, '    parts[f"uv（{uv}）"] = uv_query(uv)\n', ""),
    "A-7 uv の版を Dockerfile から読まない": (AUDIT, "    return match[1]\n", '    return "0.14.0"\n'),
    "A-7 uv の2つ目の取り方を見ない": (AUDIT, "if len(found) == 1 else None", "if found else None"),
    "A-7 uv の知らない使い方を見ない": (AUDIT, r"\buvx?\b(?!\.lock)", r"\bastral-sh/uv\b"),
    "A-9 直した版があっても、待ちと出す": (AUDIT_IMAGE, "if fixable:", "if False:"),
    "A-9 CRITICAL の番号と部品を出さない": (
        AUDIT_IMAGE,
        """if v["Severity"] == "CRITICAL" or v in fixable:""",
        "if v in fixable:",
    ),
    "A-9 直した版の有無が分からなくても進む": (
        AUDIT_IMAGE,
        'v["Status"] == "fixed"',
        'v.get("Status") == "fixed"',
    ),
    "A-6 期限の当日だけ赤にする": (AUDIT, "today < expires", "today != expires"),
    "A-6 期限の当日も除外する": (AUDIT, "today < expires", "today <= expires"),
    "A-6 1件でも除外があれば全部通す": (
        AUDIT,
        "ignores.get(vulnerability)",
        "max(ignores.values(), default=None)",
    ),
    "A-6 空の理由を受け入れる": (AUDIT, "for value in (name, reason)", "for value in (name,)"),
    "A-7 git clone のほかの取り方を見ない": (AUDIT, "if OTHER_WAYS.search(line):", "if False:"),
    "A-7 読めない git clone を飛ばす": (AUDIT, "if len(clones) != len(", "if len(clones) > len("),
    "A-1 週1回の実行を途中で止める": (
        AUDIT_YML,
        "cancel-in-progress: ${{ github.event_name == 'pull_request' }}",
        "cancel-in-progress: true",
    ),
    "A-6 ずっと先の期限を受け入れる": (AUDIT, "MAX_IGNORE_DAYS = 180", "MAX_IGNORE_DAYS = 9999999"),
    "A-7 失敗しても進む確かめを信じる": (AUDIT, "if clones and re.search(", "if False and re.search("),
    "A-7 字下げした ADD を見ない": (AUDIT, r"^\s*(?:ONBUILD", r"^(?:ONBUILD"),
    "A-7 指定の付いた git fetch を見ない": (AUDIT, r"\bgit\b[^&|;]*\s(?:fetch", r"\bgit (?:fetch"),
    "A-8 uv のハッシュを確かめない": (AUDIT_YML, "require-checksums: true", "require-checksums: false"),
    "A-7 git clone の知らない指定を受け入れる": (
        AUDIT,
        r"(?:--(?:depth|branch) \S+ )*",
        r"(?:-\S+ (?:[\w.=-]+ )?)*",
    ),
    "A-7 最初の部品だけを聞く": (
        AUDIT,
        "found = {name: ask(query) for name, query in parts.items()}",
        "found = {name: ask(next(iter(parts.values()))) for name in parts}",
    ),
    "A-8 Trivy のハッシュを確かめない": (AUDIT_YML, " | sha256sum --check --strict", ""),
    "A-10 古い FreeRTOS を聞かない": (
        AUDIT,
        '    ("FreeRTOS V10.6.1", {"commit": "0264280230aa6a828247b5f05bf57e33f1994581"},'
        ' "CVE-2024-28115"),\n',
        "",
    ),
    "A-11 新しい版があっても緑にする": (VERSIONS, "int(newer)", "0"),
    "A-11 調べられなくても、新しい版なしと同じにする": (
        VERSIONS,
        "2 if failed else int(newer)",
        "int(newer)",
    ),
    "A-11 Dockerfile が読めなくても緑にする": (VERSIONS, "code, messages = 2, [", "code, messages = 0, ["),
    "A-11 今の版がタグになくても進む": (VERSIONS, "if current not in stable.values():", "if not stable:"),
    "A-11 タグの一部だけが一致しても拾う": (VERSIONS, ".fullmatch(tag)", ".match(tag)"),
    "A-11 版を文字で比べる": (VERSIONS, "tuple(map(int, match.groups()))", "match.groups()"),
    "A-11 読めない git clone を飛ばす": (
        VERSIONS,
        "if not found or len(found) != len(",
        "if not found or 0 > len(",
    ),
    "A-11 同じ部品が2回あっても、あとの版だけを見る": (
        VERSIONS,
        "if len(current) != len(found):",
        "if len(current) > len(found):",
    ),
    "A-11 次の行に続く命令をつながない": (VERSIONS, '" ", text)', 'r"\\g<0>", text)'),
    "A-11 git が出した理由を捨てる": (VERSIONS, '"stderr", None', '"none", None'),
    "A-11 失敗を隠す": (VERSIONS_YML, "tools/new_versions.py\n", "tools/new_versions.py || true\n"),
}

OS = "bsw/os/Os.c"
OS_OWN = "bsw/os/OsOwn.c"
OS_FREERTOS = "bsw/os_freertos/OsFreeRtos.c"
LOW_PRIORITY = (OS_FREERTOS, "#define RUNNABLE_PRIORITY (2U)", "#define RUNNABLE_PRIORITY (0U)")
NO_WAIT = (
    OS_FREERTOS,
    "    (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY); /* 期限なしで待つ */\n",
    "",
)
SHIFTED_PERIOD = (
    OS,
    "((Tick % Os_Tasks[i].periodTicks) == 0U)",
    "(((Tick + 1U) % Os_Tasks[i].periodTicks) == 0U)",
)

# OS の層。名前 → （OS の版、結果、変えるもの）。順番の守りは2つあり、片方だけなら、もう片方が守る
OS_MUTANTS: dict[str, tuple[str, str, tuple[tuple[str, str, str], ...]]] = {
    "FreeRTOS 何も外さない": ("freertos", "通った", ()),
    "FreeRTOS 優先度を低くし、終わりも待たない": ("freertos", "落ちた", (LOW_PRIORITY, NO_WAIT)),
    "FreeRTOS 優先度だけを低くする": ("freertos", "通った", (LOW_PRIORITY,)),
    "FreeRTOS 終わりを待たないだけ": ("freertos", "通った", (NO_WAIT,)),
    "FreeRTOS 処理の数の上限を見ない": (
        "freertos",
        "落ちた",
        ((OS_FREERTOS, "bool ready = Os_TaskCount <= OS_MAX_TASKS;", "bool ready = true;"),),
    ),
    "FreeRTOS 時計の合図で中断された書き出しを続けない": (
        "freertos",
        "落ちた",
        ((OS_FREERTOS, "action.sa_flags |= SA_RESTART;", "action.sa_flags |= 0;"),),
    ),
    "FreeRTOS 周期を1つずらす": ("freertos", "落ちた", (SHIFTED_PERIOD,)),
    "自作 処理の数の上限を見ない": (
        "own",
        "落ちた",
        ((OS_OWN, "if (Os_TaskCount <= OS_MAX_TASKS)", "if (true)"),),
    ),
    "自作 周期を1つずらす": ("own", "落ちた", (SHIFTED_PERIOD,)),
}


def make_copy(work: Path, *changes: Change | None) -> str:
    """写しを作り、changes があれば壊す。壊せなければ、その理由を返す。"""
    shutil.copytree(
        ROOT, work, ignore=shutil.ignore_patterns("build", ".git", ".venv", "tmp", ".claude", "docs")
    )
    for change in changes:
        if change is None:
            continue
        file, old, new, *rest = change
        text = (work / file).read_text(encoding="utf-8")
        if text.count(old) != (rest[0] if rest else 1):
            return f"設定の誤り（元の文が {text.count(old)} 個ある）"
        (work / file).write_text(text.replace(old, new), encoding="utf-8")
    return ""


def fuzz_copy(name: str, work: Path) -> str:
    """写しを壊してファジングの短い版を流し、止まった番号か、1回も起きなかった出来事を返す。"""
    ecu, rule, change = FUZZ_MUTANTS[name]
    error = make_copy(work, change)
    if error:
        return error
    env = {**os.environ, "FUZZ_BUILD": str(work / "build/fuzz")}
    if rule.startswith(("F-", "C-RUST")):
        # 期待した決まりだけを見る。ほかの決まりが先に破れた入力は、そこで捨てる
        env["FUZZ_ONLY"] = rule
    run = subprocess.run(
        ["sh", "tools/fuzz.sh", *(["parse"] if ecu == "parse" else ["short", ecu])],
        cwd=work,
        env=env,
        capture_output=True,
        timeout=600,
    )
    output = (run.stdout + run.stderr).decode(errors="replace")
    if run.returncode == 0:
        return "止まらない"
    if "NG fuzz-build" in output:
        return "ビルドできない"
    # メモリーの検査（ASan・UBSan）が止めたものは F-1
    if "ERROR: AddressSanitizer" in output or "runtime error:" in output:
        return "F-1"
    found = re.search(r"^(?:VIOLATION|MISSING) (\S+)", output, re.MULTILINE)
    if not found and "比べるための短い実行で止まった" in output:
        return "比べる前に止まった"
    return found.group(1) if found else f"止まったが、番号が分からない（{output.strip()[-200:]}）"


def test_copy(name: str, work: Path) -> str:
    """写しを作って壊し、テストの結果を返す：通った／落ちた／ビルドできない。"""
    error = make_copy(work, MUTANTS[name] if name else None)
    if error:
        return error
    build = work / "build/cmake"
    env = {
        **os.environ,
        "PYTHONPATH": str(work / "tools"),
        "VECU_BUILD_DIR": str(build),
    }

    def run(*command: str) -> bool:
        return subprocess.run(command, cwd=work, env=env, capture_output=True, timeout=300).returncode == 0

    python = "-DPython3_EXECUTABLE=/opt/venv/bin/python"
    if not (
        run("cmake", "-S", ".", "-B", str(build), "-G", "Ninja", python)
        and run("cmake", "--build", str(build), "-j2")
    ):
        return "ビルドできない"
    # 単体で落ちたら、もう見つかっているので、時間のかかる結合は流さない
    # 壊した版が固まることもある。固まったら、落ちたと数える
    if not run("ctest", "--test-dir", str(build), "--timeout", "60"):
        return "落ちた"
    # 本当の時計で10秒待つテストは、ここでは要らない
    integration = run("python", "-m", "pytest", "tests/integration", "-x", "-q", "-m", "not realtime")
    return "通った" if integration else "落ちた"


def os_copy(name: str, work: Path) -> str:
    """写しで OS の層を壊し、その版のテスト（単体の test_os*.c と、書き出しの中断の結合1件）の結果を返す。"""
    version, _, changes = OS_MUTANTS[name]
    error = make_copy(work, *changes)
    if error:
        return error
    build = str(work / "build/os")
    env = {
        **os.environ,
        "PYTHONPATH": str(work / "tools"),
        "VECU_BUILD_DIR": build,
        "VECU_OS": version,
    }

    def run(*command: str) -> bool:
        return subprocess.run(command, cwd=work, env=env, capture_output=True, timeout=300).returncode == 0

    options = ("-G", "Ninja", "-DPython3_EXECUTABLE=/opt/venv/bin/python", f"-DVECU_OS={version}")
    if not (
        run("cmake", "-S", ".", "-B", build, *options)
        and run("cmake", "--build", build, "--target", "test_os", "test_os_limit", "ecu_b")
    ):
        return "ビルドできない"
    tests = ("ctest", "--test-dir", build, "-R", "^test_os", "--no-tests=error", "--timeout", "60")
    if not run(*tests):
        return "落ちた"
    stalled = ("python", "-m", "pytest", "tests/integration/test_os_version.py", "-q", "-k", "lose_output")
    return "通った" if version == "own" or run(*stalled) else "落ちた"


def run_tests(work: Path, *tests: str) -> str:
    """写しで、ビルドの要らないテストだけを流す。"""
    command = ["python", "-m", "pytest", *tests, "-x", "-q", "-p", "no:cacheprovider"]
    env = {**os.environ, "PYTHONPATH": str(work / "tools")}
    run = subprocess.run(command, cwd=work, env=env, capture_output=True, timeout=300)
    # 1 は「落ちたテストがある」。ほかの番号は、テストを読めないなどの別の失敗
    return {0: "通った", 1: "落ちた"}.get(run.returncode, f"テストを流せない（{run.returncode}）")


def audit_copy(name: str, work: Path) -> str:
    """部品の脆弱性の検査を弱め、tests/ci の結果を返す。

    C の決まり・観点の判定・元の文があるかのテストは、壊しただけで落ちるので除く。
    """
    error = make_copy(work, AUDIT_MUTANTS[name] if name else None)
    return error or run_tests(
        work,
        "tests/ci",
        "--ignore=tests/ci/test_c_rules.py",
        "--ignore=tests/ci/test_judge.py",
        "--ignore=tests/ci/test_mutation_texts.py",
    )


def gen_copy(name: str, work: Path) -> str:
    """写しで生成器を壊し、生成した C を確かめるテストの結果を返す。"""
    error = make_copy(work, GEN_MUTANTS[name] if name else None)
    return error or run_tests(work, *GEN_TESTS)


def fell(names: Iterable[str]) -> dict[str, str]:
    """何も壊さない版は通り、壊した版は全部落ちる、という期待。"""
    return {"": "通った", **dict.fromkeys(names, "落ちた")}


# 引数の名前 → （表示の頭、何も壊さない版の表示、写しを試す関数、壊し方の名前 → 期待する結果）。
# ファジングの何も壊さない版が止まらないことは、tools/check.sh の短い版で確かめている
GROUPS: dict[str, tuple[str, str, Callable[[str, Path], str], dict[str, str]]] = {
    "guard": ("", "何も外さない", test_copy, fell(MUTANTS)),
    "gen": ("生成した C ", "何も壊さない", gen_copy, fell(GEN_MUTANTS)),
    "os": ("OS の層 ", "", os_copy, {name: case[1] for name, case in OS_MUTANTS.items()}),
    "audit": ("脆弱性の検査 ", "何も弱めない", audit_copy, fell(AUDIT_MUTANTS)),
    "fuzz": ("ファジング ", "", fuzz_copy, {name: case[1] for name, case in FUZZ_MUTANTS.items()}),
}


def selected(argument: str) -> dict[str, list[str]]:
    """流すもの（区分 → 壊し方の名前）。空の名前は、何も壊さない版。

    引数なしは全部。GROUPS の名前は、その区分だけ。1/2・2/2 は、CI で同時に流すための前と後の分。
    """
    groups = {group: [*expected] for group, (_, _, _, expected) in GROUPS.items()}
    if not argument:
        return groups
    if argument in groups:
        return {argument: groups[argument]}
    # 似た壊し方は隣に並ぶので、1つおきに分けると、かかる時間がそろう
    if argument == "1/2":
        return {"guard": ["", *[*MUTANTS][0::2]], "gen": groups["gen"]}
    if argument == "2/2":
        del groups["gen"]
        return {**groups, "guard": ["", *[*MUTANTS][1::2]]}
    raise ValueError(f"知らない引数：{argument}")


def main() -> int:
    """引数は selected を見る。"""
    chosen = selected(sys.argv[1] if len(sys.argv) > 1 else "")
    failed = 0
    with tempfile.TemporaryDirectory() as base, ThreadPoolExecutor(PARALLEL) as pool:
        for group, names in chosen.items():
            label, nothing, copy, expected = GROUPS[group]
            works = [Path(base) / f"{group}-{number}" for number in range(len(names))]
            for name, result in zip(names, pool.map(copy, names, works), strict=True):
                ok = result == expected[name]
                failed += not ok
                print(f"{'OK' if ok else 'NG'} {label}{name or nothing}：{result}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
