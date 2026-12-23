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
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PARALLEL = 4
SEC = "bsw/secpdu/SecPdu.c"
CHAL = "bsw/challenge/Challenge.c"
SWC = "ecu_b/swc/SmartUnlock.c"
ECUM = "bsw/platform/EcuM.c"
NVM = "bsw/platform/NvM.c"
KEYM = "bsw/keym/KeyM.c"
CSM = "bsw/csm/Csm.c"
CANIF = "bsw/platform/CanIf.c"
FUZZ = "tests/fuzz/fuzz_rx.c"
RTE = "tools/vecugen/templates/Rte.c.j2"
AUDIT = "tools/audit_native.py"
AUDIT_IMAGE = "tools/audit_image.sh"
AUDIT_YML = ".github/workflows/audit.yml"

# 守りの名前 → （ファイル、元の文、外した文）
MUTANTS: dict[str, tuple[str, str, str]] = {
    "SWR-010 認証の結果を見ない": (
        "bsw/csm/Csm.c",
        "return (key == NULL) ? E_NOT_OK : Crypto_Decrypt(key, in, tag, output);",
        "(void)Crypto_Decrypt(key, in, tag, output);\n    return E_OK;",
    ),
    "SWR-011 AAD に CAN ID を入れない": (
        SEC,
        "PutBigEndian(&aad[0], message->canId, 4U);",
        "PutBigEndian(&aad[0], 0U, 4U);",
    ),
    "SWR-012 再送を見ない": (SEC, "if (counter <= Counter[messageIndex])", "if (counter == 0U)"),
    "SWR-012 同じ値を受け入れる": (
        SEC,
        "if (counter <= Counter[messageIndex])",
        "if (counter < Counter[messageIndex])",
    ),
    "SWR-012 認証の前にカウンターを進める": (
        SEC,
        "        if (Csm_AeadDecrypt(",
        "        Counter[messageIndex] = counter;\n        if (Csm_AeadDecrypt(",
    ),
    "SWR-013 受け手が保存しない": (
        SEC,
        "if (NvM_WriteCounter(message->dataId, counter) != E_OK)",
        "if (false)",
    ),
    "SWR-013 壊れた値でも起動する": (SEC, "if (read == E_NOT_OK)", "if (read == 0xFFU)"),
    "SWR-014 送り手が先に保存しない": (
        SEC,
        "else if (current >= ReservedTo[messageIndex])",
        "else if (false)",
    ),
    "SWR-014 使い切りを見ない": (SEC, "if (current > (UINT64_MAX - COUNTER_RESERVE))", "if (false)"),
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
        "(fields == 2) ? ParseIoValue(text)",
        "(fields >= 2) ? ParseIoValue(text)",
    ),
    "SWR-006 数字でない文字を見ない": (ECUM, "(*end == '\\0')", "true"),
    "SWR-006 符号つきの値を受け入れる": (
        ECUM,
        "(isdigit((unsigned char)text[0]) != 0)",
        "(isdigit('0') != 0)",
    ),
    "SWR-006 長すぎる行を切り詰めて読む": (ECUM, "line[used - 1U] = '?';", ""),
    "SWR-013 フォルダがなくても起動する": (NVM, "(!CheckFolder(NVM_FOLDER, false))", "false"),
    "SWR-013 フォルダを書き込まない": (NVM, "CheckFolder(variable, true)", "true"),
    "SWR-014 保存先の名前に ECU を入れない": (
        NVM,
        "directory, kind, Bsw_EcuName, id, suffix",
        "directory, kind, (kind[0] == 'c') ? \"ecu_b\" : Bsw_EcuName, id, suffix",
    ),
    "SWR-019 CAN の口の停止を記録しない": (CANIF, "if (!Failed)", "if (false)"),
    "SWR-019 CAN の口を開き直さない": (CANIF, "|| (Open() == E_OK)", ""),
    "SWR-006 読めない値で前の値を使う": (RTE, "_UNKNOWN;", "_CLOSED;"),
    "SWR-021 問いを認証の計算に入れない": (
        SEC,
        "        (void)memcpy(&aad[AAD_BASE_LENGTH], challenge, CHALLENGE_LENGTH);\n",
        "        (void)memset(&aad[AAD_BASE_LENGTH], 0, CHALLENGE_LENGTH);\n",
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
    "SWR-021・022・023 時間の境目を1周期ずらす": (
        CHAL,
        "(Os_GetTick() - startTick) < Bsw",
        "(Os_GetTick() - startTick) <= Bsw",
    ),
    "SWR-022・023 受信のあとで時計を進める": (
        ECUM,
        "    Os_AdvanceTick(); /* 受信のあとに進めると、SWC から数えた時間が1周期長くなる */\n"
        "    CanIf_MainFunction();\n    Challenge_MainFunction();\n",
        "    CanIf_MainFunction();\n    Challenge_MainFunction();\n    Os_AdvanceTick();\n",
    ),
    "SWR-021 使い終わりにしない": (
        SEC,
        "        Challenge_Use(messageIndex);",
        "        (void)messageIndex;",
    ),
    "SWR-021 成功したときだけ使い終わりにする": (
        SEC,
        """        Challenge_Use(messageIndex);
    }
    if (NvM_WriteCounter(message->dataId, counter) != E_OK)""",
        """    }
    if ((NvM_WriteCounter(message->dataId, counter) == E_OK) &&
        (Deliver(messageIndex, counter, payload) == E_OK))
    {
        Counter[messageIndex] = counter;
        Challenge_Use(messageIndex);
    }
    else if (NvM_WriteCounter(message->dataId, counter) != E_OK)""",
    ),
    "SWR-021 認証に落ちたら使い終わりにする": (
        SEC,
        '            Dem_Report("AUTH_FAILED", message->name);',
        '            Challenge_Use(messageIndex);\n            Dem_Report("AUTH_FAILED", message->name);',
    ),
    "SWR-020 認証の前に、前の問いを無効にする": (
        SEC,
        "    const uint64_t counter = GetCounter(data);",
        "    const uint64_t counter = GetCounter(data);\n\n"
        "    if (message->role == BSW_ROLE_START)\n    {\n"
        "        Challenge_Use(message->commandIndex);\n    }",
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
        "if (request->pending && IsWithinTime(commandIndex, request->startTick))",
        "if (true)",
    ),
    "SWR-022 答える時間を見ない": (
        CHAL,
        "if (request->pending && IsWithinTime(commandIndex, request->startTick))",
        "if (request->pending)",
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
        "    request->pending = (result == E_OK);\n    request->startTick = Os_GetTick();",
        "    if (!request->pending)\n    {\n        request->startTick = Os_GetTick();\n    }\n"
        "    request->pending = (result == E_OK);",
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
        "(!Csm_IsKeyEqual(message->keyId, &payload[KEY_OFFSET]))",
        "true",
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
    "SWR-031 保存しないで、使う鍵だけを替える": (
        CSM,
        "result = NvM_WriteKey(keyId, value);",
        "result = E_OK;",
    ),
    "SWR-031 保存の失敗を見ない": (
        CSM,
        "            if (result == E_OK)\n            {\n                (void)memcpy(Slots",
        "            result = E_OK;\n            {\n                (void)memcpy(Slots",
    ),
    "SWR-031 保存の前に、使う鍵を替える": (
        CSM,
        "            result = NvM_WriteKey(keyId, value);",
        "            (void)memcpy(Slots[i].value, value, CSM_KEY_LENGTH);\n"
        "            result = NvM_WriteKey(keyId, value);",
    ),
    "SWR-031 一時のファイルを使わず、直に上書きする": (
        NVM,
        'MakePath(temporary, variable, kind, id, ".new")',
        'MakePath(temporary, variable, kind, id, ".bin")',
    ),
    "SWR-031 ファイルを記憶装置に書き込まない": (NVM, "(fsync(file) == 0)", "true"),
    "SWR-031 鍵のフォルダでなく、カウンターのフォルダを書き込む": (
        NVM,
        "CheckFolder(variable, true)",
        "CheckFolder(NVM_FOLDER, true)",
    ),
    "SWR-031 鍵のファイルの名前を、2つの ECU で同じにする": (
        NVM,
        "directory, kind, Bsw_EcuName, id, suffix",
        "directory, kind, (kind[0] == 'k') ? \"ecu_b\" : Bsw_EcuName, id, suffix",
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
        "    result = Replace(KEY_FOLDER,",
        "    (void)fwrite(key, 1U, CSM_KEY_LENGTH, stderr);\n    result = Replace(KEY_FOLDER,",
    ),
    "SWR-034 鍵を 16 進で標準出力に出す": (
        NVM,
        "        record[i] = key[i];\n",
        '        record[i] = key[i];\n        (void)printf("%02x%s", key[i], (i == 15U) ? "\\n" : "");\n',
    ),
}

# ファジング（tools/fuzz.sh）だけで見つかるかを見る。CI と同じ種・件数で流し、期待した番号で止まれば OK。
# 番号は docs/test-plans/DTE-15.md の F-1〜F-7
# 守りの名前 → （流す ECU、期待する番号、（ファイル、元の文、外した文））
FUZZ_MUTANTS: dict[str, tuple[str, str, tuple[str, str, str]]] = {
    "M-1 長さを見ない": (
        "ecu_b",
        "F-2",
        (SEC, "if (length != (SECPDU_OVERHEAD + Bsw_Messages[i].payloadLength))", "if (length == 255U)"),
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
    "M-8 送る前にカウンターを保存しない": ("ecu_a", "F-3", MUTANTS["SWR-014 送り手が先に保存しない"]),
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
}


def make_copy(work: Path, change: tuple[str, str, str] | None) -> str:
    """写しを作り、change があれば壊す。壊せなければ、その理由を返す。"""
    shutil.copytree(
        ROOT, work, ignore=shutil.ignore_patterns("build", ".git", ".venv", "tmp", ".claude", "docs")
    )
    if change:
        file, old, new = change
        text = (work / file).read_text(encoding="utf-8")
        if text.count(old) != 1:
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
    if rule.startswith("F-"):
        # 期待した決まりだけを見る。ほかの決まりが先に破れた入力は、そこで捨てる
        env["FUZZ_ONLY"] = rule
    run = subprocess.run(
        ["sh", "tools/fuzz.sh", "short", ecu], cwd=work, env=env, capture_output=True, timeout=600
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
    unit = run("ctest", "--test-dir", str(build))
    # 本当の時計で10秒待つテストは、ここでは要らない
    integration = run("python", "-m", "pytest", "tests/integration", "-x", "-q", "-k", "not real_time")
    return "通った" if unit and integration else "落ちた"


def audit_copy(name: str, work: Path) -> str:
    """写しで部品の脆弱性の検査を弱め、tests/ci の結果を返す。"""
    error = make_copy(work, AUDIT_MUTANTS[name] if name else None)
    if error:
        return error
    command = ["python", "-m", "pytest", "tests/ci", "-x", "-q", "-p", "no:cacheprovider"]
    run = subprocess.run(command, cwd=work, capture_output=True, timeout=300)
    # 1 は「落ちたテストがある」。ほかの番号は、テストを読めないなどの別の失敗
    return {0: "通った", 1: "落ちた"}.get(run.returncode, f"テストを流せない（{run.returncode}）")


def main() -> int:
    """引数に fuzz・audit を付けると、その壊し方だけを流す。"""
    only = sys.argv[1] if len(sys.argv) > 1 else ""
    if only not in ("", "fuzz", "audit"):
        print(f"知らない引数：{only}")
        return 2
    failed = 0
    with tempfile.TemporaryDirectory() as base, ThreadPoolExecutor(PARALLEL) as pool:
        names = [] if only else ["", *MUTANTS]
        results = pool.map(lambda pair: test_copy(pair[1], Path(base) / str(pair[0])), enumerate(names))
        for name, result in zip(names, results, strict=True):
            ok = result == ("落ちた" if name else "通った")
            failed += not ok
            print(f"{'OK' if ok else 'NG'} {name or '何も外さない'}：{result}", flush=True)
        names = [] if only == "fuzz" else ["", *AUDIT_MUTANTS]
        results = pool.map(
            lambda pair: audit_copy(pair[1], Path(base) / f"audit-{pair[0]}"), enumerate(names)
        )
        for name, result in zip(names, results, strict=True):
            ok = result == ("落ちた" if name else "通った")
            failed += not ok
            print(f"{'OK' if ok else 'NG'} 脆弱性の検査 {name or '何も弱めない'}：{result}", flush=True)
        # 何も壊さない版が止まらないことは、tools/check.sh の短い版で確かめている
        names = [] if only == "audit" else [*FUZZ_MUTANTS]
        results = pool.map(lambda pair: fuzz_copy(pair[1], Path(base) / f"fuzz-{pair[0]}"), enumerate(names))
        for name, result in zip(names, results, strict=True):
            ok = result == FUZZ_MUTANTS[name][1]
            failed += not ok
            print(f"{'OK' if ok else 'NG'} ファジング {name}：{result}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
