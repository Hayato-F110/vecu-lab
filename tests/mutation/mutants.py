"""守りを外す確かめ（mutate.py）の、壊し方の一覧。守りを足したら、ここに外し方を足す。

元の文は、今のコードにそのままある文を書く（tests/ci/test_mutation_texts.py が確かめる）。
"""

SEC = "bsw/secpdu/SecPdu.c"
HELD = "bsw/secpdu/SecPdu_Held.c"
TX = "bsw/secpdu/SecPdu_Tx.c"
BIND = "bsw/secpdu/SecPdu_Bind.c"
ROUTE = "bsw/secpdu/SecPdu_Route.c"
PARSE = "bsw/secpdu/SecPdu_Parse.c"
RUST = "tests/rust/parse.rs"
CHAL = "bsw/challenge/Challenge.c"
SWC = "ecu_b/swc/SmartUnlock.c"
LOCK = "ecu_b/swc/LockCheck.c"
SPEED_SENDER = "ecu_a/swc/SpeedSender.c"
KEY_RECEIVER = "ecu_a/swc/KeyReceiver.c"
ECUM = "bsw/platform/EcuM.c"
ECUM_INPUT = "bsw/platform/EcuM_Input.c"
ECUM_MEMORY = "bsw/platform/EcuM_Memory.c"
ECUM_PREPARE = "bsw/platform/EcuM_Prepare.c"
ECUM_STANDARD = "bsw/platform/EcuM_Standard.c"
ECUM_STORED = "bsw/platform/EcuM_Stored.c"
ECUM_OUTPUT = "bsw/platform/EcuM_Output.c"
BSW_CFG_H = "bsw/include/Bsw_Cfg.h"
KEYM_H = "bsw/include/KeyM.h"
NVM = "bsw/platform/NvM.c"
NVM_SLOT = "bsw/platform/NvM_Slot.c"
NVM_KEY = "bsw/platform/NvM_Key.c"
NVM_FILE = "bsw/platform/NvM_File.c"
NVM_PLACE = "bsw/platform/NvM_Place.c"
NVM_LOCK = "bsw/platform/NvM_Lock.c"
NVM_MESSAGE = "bsw/platform/NvM_Message.c"
NVM_REPLY = "bsw/platform/NvM_Reply.c"
NVM_PROCESS = "bsw/platform/NvM_Process.c"
NVM_WORKER = "bsw/platform/NvM_Worker.c"
KEYM = "bsw/keym/KeyM.c"
CSM = "bsw/csm/Csm.c"
CRYPTO = "bsw/crypto/Crypto.c"
CANIF = "bsw/platform/CanIf.c"
NVM_SLOT_HEADER = "bsw/platform/NvM_Slot.h"
BSWM = "bsw/bswm/BswM.c"
# 車の状態を、BswM.h を取り込んでいない部品で読む式。値は 1 が走行中、2 が停車中
MOTION = "(__extension__({ extern uint8_t BswM_GetVehicleMotion(void); BswM_GetVehicleMotion(); }))"
# 「届いた」と知らせる文を、Rte_Cbk.h を取り込んでいない部品に足す
ARRIVED = (
    "        __extension__({\n            extern void Rte_OnMessageArrived(uint8_t index);\n"
    "            Rte_OnMessageArrived(messageIndex);\n        });\n"
)
YAML = "config/system.yaml"
FUZZ = "tests/fuzz/fuzz_rx.c"
FUZZ_BUILD = "tests/fuzz/fuzz_build.c"
FUZZ_FRAME = "tests/fuzz/fuzz_frame.c"
FUZZ_START = "tests/fuzz/fuzz_start.c"
MAINTENANCE = "tests/integration/maintenance.py"
KEY_TOOL = "tests/integration/key_tool.py"
RTE = "tools/vecugen/templates/Rte.c.j2"
RTE_VALID = "tools/vecugen/templates/Rte_Valid.c.j2"
GENERATE = "tools/vecugen/generate.py"
MODEL = "tools/vecugen/model.py"
NAMES = "tools/vecugen/names.py"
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
        CSM,
        "        result = Crypto_Decrypt(key, in, output);\n",
        ("        (void)Crypto_Decrypt(key, in, output);\n        result = E_OK;\n"),
    ),
    "SWR-010 復号に失敗した出力を消さない": (
        CRYPTO,
        "Crypto_Wipe(output, in.inputLength);",
        "Crypto_Wipe(output, 0U);",
    ),
    "SWR-011 AAD に CAN ID を入れない": (
        BIND,
        "SecPdu_PutBigEndian(out->aad, message->canId,",
        "SecPdu_PutBigEndian(out->aad, 0U,",
    ),
    "SWR-012 再送を見ない": (
        SEC,
        "if (counter <= last)",
        "if ((counter == 0U) || (last == UINT64_MAX))",
    ),
    "SWR-012 同じ値を受け入れる": (
        SEC,
        "if (counter <= last)",
        "if (counter < last)",
    ),
    "SWR-012 認証の前にカウンターを進める": (
        SEC,
        "        result = Csm_AeadDecrypt(message->keyId, in, DecryptedPayload);\n",
        "        SecPduHeld_SetCounter(messageIndex, fresh.counter);\n"
        "        result = Csm_AeadDecrypt(message->keyId, in, DecryptedPayload);\n",
    ),
    "SWR-013 受け手が保存しない": (
        HELD,
        "    NvM_RequestCounter(Bsw_Messages[messageIndex].dataId, counter,",
        "    NvM_RequestCounter(Bsw_Messages[messageIndex].dataId, AcceptedCounters[messageIndex],",
    ),
    "SWR-013 壊れた値でも起動する": (SEC, "if (read == E_NOT_OK)", "if (read == 0xFFU)"),
    "SWR-014 送り手が先に保存しない": (
        TX,
        "if (current < ReservedTo[messageIndex])",
        "if ((current < ReservedTo[messageIndex]) || (name != NULL))",
    ),
    "SWR-014 使い切りを見ない": (
        TX,
        "if (current > COUNTER_LIMIT)",
        "if (FALSE)",
    ),
    "SWR-015 値の範囲を見ない": (RTE_VALID, "    return valid;", "    (void)valid;\n    return TRUE;"),
    "SWR-016 1周期の上限を下げすぎる": (
        CANIF,
        "#define MAX_FRAMES_PER_TICK (64U)",
        "#define MAX_FRAMES_PER_TICK (1U)",
    ),
    "SWR-016 1周期の上限を外す": (
        CANIF,
        "#define MAX_FRAMES_PER_TICK (64U)",
        "#define MAX_FRAMES_PER_TICK (100000U)",
    ),
    "SWR-003 1周期早く施錠する": (
        SWC,
        "ElapsedTicks >= SMARTUNLOCK_STEP_RELOCK_TIMEOUT_COUNT",
        "(ElapsedTicks + 1U) >= SMARTUNLOCK_STEP_RELOCK_TIMEOUT_COUNT",
    ),
    "SWR-003 1周期遅く施錠する": (
        SWC,
        "ElapsedTicks >= SMARTUNLOCK_STEP_RELOCK_TIMEOUT_COUNT",
        "ElapsedTicks > SMARTUNLOCK_STEP_RELOCK_TIMEOUT_COUNT",
    ),
    "SWR-005 数え直さない": (
        SWC,
        ("    ElapsedTicks = 0U;\n    if (door"),
        "    if (door",
    ),
    "SWR-006 不明でも施錠する": (SWC, "if (door == DOORSTATE_CLOSED)", "if (door != DOORSTATE_OPEN)"),
    "SWR-002 起動のとき、閉まったドアを施錠する": (
        SWC,
        "    else if (Current == STATE_WAITING)\n",
        (
            "    else if ((Current == STATE_HOLD) && (ElapsedTicks == 0U) && (door == DOORSTATE_CLOSED))\n"
            "    {\n"
            "        LockCheck_Order(LOCKCOMMAND_LOCK);\n"
            "        Current = STATE_LOCKED;\n"
            "    }\n"
            "    else if (Current == STATE_WAITING)\n"
        ),
    ),
    "SWR-002 起動のとき、ドアによらず施錠する": (
        SWC,
        "    else if (Current == STATE_WAITING)\n",
        (
            "    else if ((Current == STATE_HOLD) && (ElapsedTicks == 0U))\n"
            "    {\n"
            "        LockCheck_Order(LOCKCOMMAND_LOCK);\n"
            "        Current = STATE_LOCKED;\n"
            "    }\n"
            "    else if (Current == STATE_WAITING)\n"
        ),
    ),
    "SWR-002 初めの状態を「待ち」にする": (
        SWC,
        "    STATE_HOLD = 0,\n    STATE_LOCKED, /* 施錠 */\n    STATE_WAITING /*",
        "    STATE_HOLD = 1,\n    STATE_LOCKED = 2, /* 施錠 */\n    STATE_WAITING = 0 /*",
    ),
    "SWR-002 初めの状態を「施錠」にする": (
        SWC,
        "    STATE_HOLD = 0,\n    STATE_LOCKED, /* 施錠 */\n    STATE_WAITING /*",
        "    STATE_HOLD = 1,\n    STATE_LOCKED = 0, /* 施錠 */\n    STATE_WAITING = 2 /*",
    ),
    "SWR-002 要求なしで、待っている要求を消す": (RTE, "{% if p.has_none %}", "{% if false %}"),
    "SWR-006 値の後ろの余分を見ない": (
        ECUM_INPUT,
        "if (fields == SET_WITH_VALUE)",
        "if (fields >= SET_WITH_VALUE)",
    ),
    "SWR-006 数字でない文字を見ない": (
        ECUM_INPUT,
        "(last == TEXT_END)",
        "((last == TEXT_END) || (end != NULL))",
    ),
    "SWR-006 符号つきの値を受け入れる": (
        ECUM_INPUT,
        "isdigit((unsigned char)text[0])",
        "isdigit('0')",
    ),
    "SWR-006 長すぎる行を切り詰めて読む": (ECUM_INPUT, "Line[Used - 1U] = WRONG_LETTER;", ""),
    "SWR-013 フォルダがなくても起動する": (
        NVM_SLOT,
        "hasFolder = NvMPlace_CheckFolder(NVM_FOLDER, FALSE);",
        "hasFolder = TRUE;",
    ),
    "SWR-013 フォルダを書き込まない": (NVM_FILE, "ok = NvMPlace_CheckFolder(variable, TRUE);", "ok = TRUE;"),
    "SWR-014 保存先の名前に ECU を入れない": (
        NVM_PLACE,
        "directory, name.kind, Bsw_Ecu.name, name.id",
        "directory, name.kind, (name.kind[0] == 'c') ? \"ecu_b\" : Bsw_Ecu.name, name.id",
    ),
    "SWR-019 CAN の口の停止を記録しない": (CANIF, ("    if (Failed == FALSE)\n"), ("    if (FALSE)\n")),
    "SWR-019 CAN の口を開き直さない": (
        CANIF,
        "opened = Open();",
        "opened = E_NOT_OK;",
    ),
    "SWR-006 読めない値で前の値を使う": (
        RTE,
        "\n        Buffer_{{ p.id }} = {{ p.type | upper }}_UNKNOWN;",
        "\n        Buffer_{{ p.id }} = {{ p.type | upper }}"
        '_{{ "CLOSED" if p.type == "DoorState" else "UNKNOWN" }};',
    ),
    "SWR-021 問いを認証の計算に入れない": (
        BIND,
        "(void)memcpy(&out->aad[SECPDU_AAD_BASE_LENGTH], fresh.challenge, CHALLENGE_LENGTH);",
        "(void)memset(&out->aad[SECPDU_AAD_BASE_LENGTH], 0, CHALLENGE_LENGTH);",
    ),
    "SWR-021 受け手だけが問いを見ない": (
        SEC,
        "fresh.challenge = challenge; /*",
        "fresh.challenge = NULL; /*",
    ),
    "SWR-021 有効な問いがなくても受け入れる": (
        SEC,
        "        ready = Challenge_GetValid(messageIndex, challenge);",
        "        (void)Challenge_GetValid(messageIndex, challenge);",
    ),
    "SWR-021 有効な時間を見ない": (
        CHAL,
        "(issued->valid == TRUE) && (within == TRUE)",
        "(issued->valid == TRUE) && ((within == TRUE) || (issued->valid == TRUE))",
    ),
    "SWR-021 期限の切れた問いを片付けない": (
        CHAL,
        "        IssuedChallenges[commandIndex].valid = FALSE;\n",
        "",
    ),
    "SWR-021・022・023 時間の境目を1周期ずらす": (
        CHAL,
        "(elapsed < Bsw",
        "(elapsed <= Bsw",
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
        HELD,
        "        Challenge_Use(messageIndex);",
        "        (void)messageIndex;",
    ),
    "SWR-021 中身の誤りで断るときは、使い終わりにしない": (
        HELD,
        "        Challenge_Use(messageIndex);",
        "        if (payload[0] <= 1U)\n        {\n            Challenge_Use(messageIndex);\n        }",
    ),
    "SWR-021 認証に落ちたら使い終わりにする": (
        SEC,
        ("        Dem_Report(DEM_AUTH_FAILED, Bsw_Messages[messageIndex].name);\n"),
        (
            "        Challenge_Use(messageIndex);\n"
            "        Dem_Report(DEM_AUTH_FAILED, Bsw_Messages[messageIndex].name);\n"
        ),
    ),
    "SWR-020 認証の前に、前の問いを無効にする": (
        SEC,
        "    if (counter <= last)",
        (
            "    if (message->role == BSW_ROLE_START)\n"
            "    {\n"
            "        Challenge_Use(message->commandIndex);\n"
            "    }\n"
            "    if (counter <= last)"
        ),
    ),
    "SWR-020 問いを毎回同じ値にする": (
        CRYPTO,
        "error = wc_RNG_GenerateBlock(&rng, output, length);",
        "(void)memset(output, 0x5A, length);",
    ),
    "SWR-020 乱数の失敗を見ない": (
        CHAL,
        "if (made != E_OK)",
        "if (made == 0xFFU)",
    ),
    "SWR-020 送信の失敗を見ない": (
        CHAL,
        "if (sent == E_OK)",
        "if (sent != 0xFFU)",
    ),
    "SWR-020 失敗しても前の問いを残す": (
        CHAL,
        "    issued->valid = FALSE;\n",
        "",
    ),
    "SWR-015 開始の合図の中身を見ない": (
        CHAL,
        "if (bits == NO_BITS)",
        "if ((bits == NO_BITS) || (payload != NULL))",
    ),
    "SWR-022 頼んでいない問いに答える": (
        CHAL,
        "if ((challenge != NULL) && (request->pending == TRUE) && (request->arrived == TRUE))",
        "if (challenge != NULL)",
    ),
    "SWR-022 答える時間を見ない": (
        CHAL,
        "if ((request->pending == TRUE) && (within == TRUE))",
        "if ((request->pending == TRUE) && ((within == TRUE) || (request->pending == TRUE)))",
    ),
    "SWR-022 1回だけにしない": (
        CHAL,
        ("答えは1回だけ */\n        request->pending = FALSE;\n"),
        ("答えは1回だけ */\n"),
    ),
    "SWR-022 断った問いで、待ちを取り消す": (
        SEC,
        ("        Dem_Report(DEM_AUTH_FAILED, Bsw_Messages[messageIndex].name);\n"),
        (
            "        if (Bsw_Messages[messageIndex].role == BSW_ROLE_CHALLENGE)\n"
            "        {\n"
            "            Challenge_Init();\n"
            "        }\n"
            "        Dem_Report(DEM_AUTH_FAILED, Bsw_Messages[messageIndex].name);\n"
        ),
    ),
    "SWR-023 あきらめたことを記録しない": (
        CHAL,
        ("        Dem_Report(DEM_CHALLENGE_TIMEOUT, Bsw_Messages[commandIndex].name);\n"),
        "",
    ),
    "SWR-023 2回目の操作で数え直さない": (
        CHAL,
        (
            "        if (result == E_OK)\n"
            "        {\n"
            "            request->pending = TRUE;\n"
            "        }\n"
            "        else\n"
            "        {\n"
            "            request->pending = FALSE;\n"
            "        }\n"
            "        request->arrived = FALSE; /* 前の操作への問いには答えない */\n"
            "        request->startTick = Os_GetTick();\n"
        ),
        (
            "        if (request->pending == FALSE)\n"
            "        {\n"
            "            request->startTick = Os_GetTick();\n"
            "        }\n"
            "        if (result == E_OK)\n"
            "        {\n"
            "            request->pending = TRUE;\n"
            "        }\n"
            "        else\n"
            "        {\n"
            "            request->pending = FALSE;\n"
            "        }\n"
            "        request->arrived = FALSE; /* 前の操作への問いには答えない */\n"
        ),
    ),
    "SWR-023 開始の合図を送れなくても待つ": (
        CHAL,
        "            request->pending = FALSE;",
        "            request->pending = TRUE;",
    ),
    "SWR-030 替える鍵の番号を見ない": (KEYM, "(payload[TARGET_AT] == targetKeyId)", "(targetKeyId != 0U)"),
    "SWR-030 残りの 0 を見ない": (KEYM, "(rest == NO_BITS)", "((rest == NO_BITS) || (payload != NULL))"),
    "SWR-030 更新専用の鍵と同じ値を受け入れる": (
        KEYM,
        "(Bsw_Messages[i].keyId != targetKeyId)",
        "(Bsw_Messages[i].keyId != targetKeyId) && (Bsw_Messages[i].role != BSW_ROLE_KEY_UPDATE)",
    ),
    "SWR-030 更新専用の鍵とだけ比べる": (
        KEYM,
        "(Bsw_Messages[i].keyId != targetKeyId)",
        "(targetKeyId != 0U) && (Bsw_Messages[i].role == BSW_ROLE_KEY_UPDATE)",
    ),
    "SWR-030 今と同じ鍵の送り直しを断る": (
        KEYM,
        "(Bsw_Messages[i].keyId != targetKeyId)",
        "(targetKeyId != 0U)",
    ),
    "SWR-036 車の状態を見ない": (
        KEYM,
        ("    if (motion == BSWM_MOTION_STOPPED)\n    {\n        stopped = TRUE;"),
        (
            "    motion = BSWM_MOTION_STOPPED;\n"
            "    if (motion == BSWM_MOTION_STOPPED)\n"
            "    {\n"
            "        stopped = TRUE;"
        ),
    ),
    "SWR-036 分からないときは替える": (
        KEYM,
        ("    if (motion == BSWM_MOTION_STOPPED)\n    {\n        stopped = TRUE;"),
        (
            "    motion = (motion == BSWM_MOTION_MOVING) ? BSWM_MOTION_MOVING : BSWM_MOTION_STOPPED;\n"
            "    if (motion == BSWM_MOTION_STOPPED)\n"
            "    {\n"
            "        stopped = TRUE;"
        ),
    ),
    "SWR-036 走行中の理由を取り違える": (
        KEYM,
        "Dem_Report(DEM_KEY_UPDATE_DENIED_MOVING,",
        "Dem_Report(DEM_KEY_UPDATE_DENIED_SPEED_UNKNOWN,",
    ),
    "SWR-036 分からないときの理由を取り違える": (
        KEYM,
        "Dem_Report(DEM_KEY_UPDATE_DENIED_SPEED_UNKNOWN,",
        "Dem_Report(DEM_KEY_UPDATE_DENIED_MOVING,",
    ),
    "SWR-036 断ったときも、問い・待ちを取り消す": (
        KEYM,
        ("    if (stopped == TRUE)\n    {\n        Replace("),
        (
            "    if (valid && (!stopped))\n"
            "    {\n"
            "        Challenge_Init();\n"
            "    }\n"
            "    if (stopped == TRUE)\n"
            "    {\n"
            "        Replace("
        ),
    ),
    "SWR-036 断ったときに、中身の誤りも記録する": (
        KEYM,
        ("    if (stopped == TRUE)\n    {\n        Replace("),
        (
            "    if (valid && (!stopped))\n"
            "    {\n"
            "        result = E_NOT_OK;\n"
            "    }\n"
            "    if (stopped == TRUE)\n"
            "    {\n"
            "        Replace("
        ),
    ),
    "SWR-036 鍵を保存したあとで確かめる": (
        KEYM,
        "        stopped = IsVehicleStopped(messageIndex);\n",
        (
            "        (void)Csm_KeyUpdate(Bsw_Messages[messageIndex].targetKeyId, &payload[KEY_OFFSET]"
            ");\n"
            "        stopped = IsVehicleStopped(messageIndex);\n"
        ),
    ),
    "SWR-036 中身の確かめより先に見る": (
        KEYM,
        "valid = IsPayloadValid(",
        "valid = (!IsVehicleStopped(messageIndex)) || IsPayloadValid(",
    ),
    "SWR-036 認証の前に見る": (
        SEC,
        "        VerifyAndDeliver(parsed.messageIndex, parsed.counter, data);\n",
        (
            "        uint8_t motion;\n"
            "\n"
            f"        motion = {MOTION};\n"
            "        if ((Bsw_Messages[parsed.messageIndex].role == BSW_ROLE_KEY_UPDATE) &&\n"
            "            (motion != 2U))\n"
            "        {\n"
            '            Dem_Report((motion == 1U) ? "KEY_UPDATE_DENIED_MOVING"\n'
            '                                                      : "KEY_UPDATE_DENIED_SPEED_UNKNOWN'
            '",\n'
            "                       Bsw_Messages[parsed.messageIndex].name);\n"
            "        }\n"
            "        else\n"
            "        {\n"
            "            VerifyAndDeliver(parsed.messageIndex, parsed.counter, data);\n"
            "        }\n"
        ),
    ),
    "SWR-036 カウンターを保存する前に見る": (
        HELD,
        "    else if (held->active == TRUE)\n",
        (
            "    else if ((Bsw_Messages[messageIndex].role == BSW_ROLE_KEY_UPDATE) &&\n"
            f"             ({MOTION} == 1U))\n"
            "    {\n"
            '        Dem_Report("KEY_UPDATE_DENIED_MOVING", Bsw_Messages[messageIndex].name);\n'
            "    }\n"
            "    else if (held->active == TRUE)\n"
        ),
    ),
    "SWR-036 起動の直後を停車中とみなす": (
        BSWM,
        "{\n    CurrentMotion = BSWM_MOTION_UNKNOWN;",
        "{\n    CurrentMotion = BSWM_MOTION_STOPPED;",
    ),
    "SWR-036 決まりにない値で、前の知らせを残す": (
        BSWM,
        "CurrentMotion = BSWM_MOTION_UNKNOWN; /*",
        "/*",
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
    # 入力の期限（200 ms）より短い周期でないと、生成器が断る。その中で、いちばん遅い周期
    "SWR-036 ecu_a が 100 ms ごとにだけ知らせる": (
        YAML,
        "SpeedSender_ReportMotion, period_ms: 10 }",
        "SpeedSender_ReportMotion, period_ms: 100 }",
    ),
    "SWR-036 ecu_b が、解錠の要求のある周期だけ知らせる": (
        SWC,
        (
            "    (void)Rte_Write_SmartUnlock_VehicleMotion(motion); /* 失敗しない。BSW が値を確かめる */\n"
            "    received = Rte_Receive_SmartUnlock_UnlockRequest(&request);\n"
        ),
        (
            "    received = Rte_Receive_SmartUnlock_UnlockRequest(&request);\n"
            "    if ((received == E_OK) && (request == KEYREQUEST_UNLOCK))\n"
            "    {\n"
            "        (void)Rte_Write_SmartUnlock_VehicleMotion(motion);\n"
            "    }\n"
        ),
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
    "SWR-035 終わっていないことを、送ったあとに書く": (
        KEY_TOOL,
        "        for ecu in UPDATE:\n            self._record(ecu, UNFINISHED)\n        try:\n"
        "            for ecu in UPDATE:\n"
        "                if self.update(ecu, new_key, lambda frame, name=ecu: send(name, frame)):\n"
        "                    self._record(ecu, FINISHED)\n",
        "        try:\n            for ecu in UPDATE:\n"
        "                done = self.update(ecu, new_key, lambda frame, name=ecu: send(name, frame))\n"
        "                self._record(ecu, FINISHED if done else UNFINISHED)\n",
    ),
    "SWR-035 送る直前に、その ECU だけを終わっていないと書く": (
        KEY_TOOL,
        "        for ecu in UPDATE:\n            self._record(ecu, UNFINISHED)\n        try:\n"
        "            for ecu in UPDATE:\n",
        "        try:\n            for ecu in UPDATE:\n                self._record(ecu, UNFINISHED)\n",
    ),
    "SWR-035 鍵を確かめる前に、終わっていないと書く": (
        KEY_TOOL,
        "        self._refuse_other_keys(new_key)\n        # 1台目の鍵を",
        "        # 1台目の鍵を",
    ),
    "SWR-035 両方の鍵がそろっているかを確かめない": (
        KEY_TOOL,
        "        self._refuse_missing_keys()\n",
        "",
    ),
    "SWR-035 送る前に、両方のカウンターを確かめない": (
        KEY_TOOL,
        "        for ecu in UPDATE:\n            self._used_counter(ecu)\n",
        "",
    ),
    "SWR-035 終わっていないことを書けなくても送る": (
        KEY_TOOL,
        "            self._record(ecu, UNFINISHED)\n",
        "            try:\n                self._record(ecu, UNFINISHED)\n"
        "            except OSError:\n                pass\n",
    ),
    "SWR-035 片方の成功で、両方を終わったことにする": (
        KEY_TOOL,
        "                    self._record(ecu, FINISHED)\n",
        "                    self.mark_replaced()\n",
    ),
    "SWR-035 終わったことを書かない": (
        KEY_TOOL,
        "                    self._record(ecu, FINISHED)\n",
        "                    pass\n",
    ),
    "SWR-035 記録に、新しい鍵を足す": (
        KEY_TOOL,
        "            self._record(ecu, UNFINISHED)\n",
        "            self._record(ecu, UNFINISHED + new_key.hex())\n",
    ),
    "SWR-035 ない・壊れた記録を、終わったとみなす": (
        KEY_TOOL,
        "            return list(UPDATE)\n",
        "            return []\n",
    ),
    "SWR-035 やり直すとき、前に替わった ECU を飛ばす": (
        KEY_TOOL,
        "        for ecu in UPDATE:\n            self._record(ecu, UNFINISHED)\n        try:\n"
        "            for ecu in UPDATE:\n",
        "        rest = self.unfinished() or list(UPDATE)\n"
        "        for ecu in rest:\n            self._record(ecu, UNFINISHED)\n        try:\n"
        "            for ecu in rest:\n",
    ),
    "SWR-035 更新に失敗しても知らせない": (
        KEY_TOOL,
        "        finally:\n            self._warn()\n",
        "        finally:\n            pass\n",
    ),
    "SWR-035 道具を始めたときに知らせない": (
        KEY_TOOL,
        "        self.speed_key = speed_key\n        self._warn()\n",
        "        self.speed_key = speed_key\n",
    ),
    "SWR-030 鍵の比べ方が、一部のバイトだけになる": (
        CSM,
        "difference |= (uint8_t)(key[i] ^ value[i]);",
        "difference = (uint8_t)(key[i] ^ value[i]);",
    ),
    "SWR-030 断る前に、問い・待ちを取り消す": (
        KEYM,
        "        /* 決まりと違う中身。何も変えない */",
        "        Challenge_Init();",
    ),
    "SWR-030 更新を SWC へ渡す": (
        ROUTE,
        "result = KeyM_OnUpdate(messageIndex, counter, payload);",
        ("(void)counter;\n        result = Rte_OnMessage(messageIndex, payload);"),
    ),
    "SWR-044 出力の読み手がいないと終わる": (ECUM, "    (void)signal(SIGPIPE, SIG_IGN);\n", ""),
    "SWR-044 起動の準備の間は設定しない": (
        ECUM,
        ("    ready = EcuMPrepare_All(ManualMode);\n"),
        (
            "    (void)signal(SIGPIPE, SIG_DFL);\n"
            "    ready = EcuMPrepare_All(ManualMode);\n"
            "    (void)signal(SIGPIPE, SIG_IGN);\n"
        ),
    ),
    "SWR-044 読まれない出力で待つ": (
        ECUM_OUTPUT,
        "(uint32_t)current | (uint32_t)O_NONBLOCK",
        "(uint32_t)current",
    ),
    "SWR-044 切れた行の残りを書かない": (ECUM_OUTPUT, "sent += advanced;", "sent = end;"),
    "SWR-044 書けなかった値を覚えない": (
        ECUM_OUTPUT,
        "unsent->isWaiting = TRUE;",
        "unsent->isWaiting = FALSE;",
    ),
    "SWR-049 遅れを見ない": (
        ECUM,
        "#define LATE_LIMIT_MS (100U)",
        "#define LATE_LIMIT_MS (UINT32_MAX)",
    ),
    "SWR-049 入力を読んでいる間の遅れを見ない": (
        ECUM,
        "(now >= Deadline) && (tooLate == FALSE)",
        "(now >= Deadline) && (tooLate <= TRUE)",
    ),
    "SWR-049 番号を進めず、締め切りだけを直す": (
        ECUM,
        "        Os_SkipTicks(missed);",
        "        (void)missed;",
    ),
    "SWR-049 進める数を1つ減らす": (ECUM, "Os_SkipTicks(missed);", "Os_SkipTicks(missed - 1U);"),
    "SWR-049 ちょうど今の締め切りを数えない": (ECUM, "end = late + 1U;", "end = late;"),
    "SWR-049 1秒で打ち切らず、半分で打ち切る": (
        ECUM,
        "#define SKIP_LIMIT_MS (1000U)",
        "#define SKIP_LIMIT_MS (500U)",
    ),
    "SWR-049 番号を、1秒を超えて進める": (
        ECUM,
        "#define SKIP_LIMIT_MS (1000U)",
        "#define SKIP_LIMIT_MS (2000U)",
    ),
    "SWR-049 入力を読んだあとに、番号を進める": (
        ECUM,
        """    SkipMissedCycles(); /* 読む前に進める。読んだ値に、進めたあとの番号が付く */
    if ((count > NO_EVENT) && (input.revents != NO_EVENT))
    {
        Running = EcuMInput_Read(ManualMode);
    }
    else
    {
        /* 入力がない。または、時間が来た */
    }
""",
        """    if ((count > NO_EVENT) && (input.revents != NO_EVENT))
    {
        Running = EcuMInput_Read(ManualMode);
    }
    else
    {
        /* 入力がない。または、時間が来た */
    }
    SkipMissedCycles();
""",
    ),
    "SWR-049 締め切りを直さない": (ECUM, "        Deadline = now;\n        AdvanceDeadline();\n", ""),
    "SWR-049 次の締め切りを、今にする": (
        ECUM,
        "        Deadline = now;\n        AdvanceDeadline();\n",
        "        Deadline = now;\n",
    ),
    "SWR-049 飛ばしたことを記録しない": (ECUM, "        Dem_Report(DEM_CYCLES_SKIPPED, CLOCK_NAME);\n", ""),
    "SWR-049 締め切りの前でも、遅れを計算する": (
        ECUM,
        "    if (now > Deadline)\n",
        "    if (now != Deadline)\n",
    ),
    "SWR-049 遅れの境目を、1周期長くする": (
        ECUM,
        "#define LATE_LIMIT_MS (100U)",
        "#define LATE_LIMIT_MS (110U)",
    ),
    "SWR-049 遅れの境目を、1周期短くする": (
        ECUM,
        "#define LATE_LIMIT_MS (100U)",
        "#define LATE_LIMIT_MS (90U)",
    ),
    "SWR-049 番号の一周で、1つずれる": (
        "bsw/os/Os.c",
        "        Tick = count - left - 1U; /* いちばん大きい番号の次は 0 */\n",
        "        Tick = count - left;\n",
    ),
    "SWR-044 毎周期の出し直しをしない": (ECUM, "    EcuMOutput_MainFunction();\n", ""),
    "SWR-044 記録の行を、待っている値より先に書く": (
        ECUM_OUTPUT,
        "    ready = SendUnsent();\n",
        "    ready = TRUE;\n",
        2,
    ),
    "SWR-044 書けた値を忘れない": (ECUM_OUTPUT, "unsent->isWaiting = FALSE;", "unsent->isWaiting = TRUE;"),
    "SWR-045 閉じた標準入力を埋めない": (
        ECUM_STANDARD,
        "number = STDIN_FILENO;",
        "number = STDOUT_FILENO;",
    ),
    "SWR-045 閉じた標準出力と標準エラーを埋めない": (
        ECUM_STANDARD,
        "number < NUMBER_COUNT;",
        "number < STDOUT_FILENO;",
    ),
    "SWR-046 残った仮のファイルを消さない": (
        NVM_FILE,
        "        ok = RemoveLeftover(path);\n",
        "        (void)RemoveLeftover;\n",
    ),
    "SWR-046 すでにある仮のファイルに書く": (NVM_FILE, "(uint32_t)O_EXCL", "(uint32_t)O_TRUNC"),
    "SWR-046 リンクをたどる": (NVM_FILE, "access | (uint32_t)O_NOFOLLOW", "access"),
    "SWR-046 名前付きパイプの相手を待つ": (
        NVM_FILE,
        "(uint32_t)O_NOFOLLOW | (uint32_t)O_NONBLOCK",
        "(uint32_t)O_NOFOLLOW",
    ),
    "SWR-046 ふつうのファイルかを見ない": (NVM_FILE, "plainKind = (uint32_t)S_IFREG;", "plainKind = kind;"),
    "SWR-046 ふつうのファイルでないものを、工場出荷の状態とみなす": (
        NVM_FILE,
        ("失うものはない */\n        result = E_NOT_OK;\n"),
        ("失うものはない */\n        result = E_NO_DATA;\n"),
    ),
    "SWR-015 行の中の値0の文字を見ない": (ECUM_INPUT, ("        replaced = WRONG_LETTER;\n"), ""),
    "SWR-015 時計を進める回数に上限を付けない": (
        ECUM_INPUT,
        "if (*count > MAX_TICKS)",
        "if ((*count > MAX_TICKS) && (text == NULL))",
    ),
    "SWR-047 終わるときに鍵を消さない": (ECUM, "    Csm_DeInit();\n", ""),
    "SWR-047 終わるときに、待っている中身を消さない": (ECUM, "    SecPdu_DeInit();\n", ""),
    "SWR-047 待つ列を空にするだけで、中身を消さない": (
        HELD,
        ("    SecPdu_Wipe((uint8_t *)HeldFrames, length);\n"),
        (
            "    (void)length;\n"
            "    for (uint32_t i = 0U; i < BSW_MAX_MESSAGES; i++) { HeldFrames[i].active = FALSE; }\n"
        ),
    ),
    "SWR-047 鍵の表を消さずに、数だけを戻す": (
        CSM,
        "        Crypto_Wipe(Slots[i].value, CSM_KEY_LENGTH);\n",
        "",
    ),
    "SWR-047 異常終了の記録を取らせる": (ECUM_MEMORY, "SetVisibility(HIDDEN)", "SetVisibility(VISIBLE)"),
    "SWR-037 起動のときに比べない": (
        ECUM_STORED,
        "result = KeyM_Init(&first, &second);",
        "result = ((first + second) != 0U) ? E_NOT_OK : E_OK;",
    ),
    "SWR-037 カウンターを読んだあとで比べる": (
        ECUM_STORED,
        "result = KeyM_Init(&first, &second);",
        (
            "result = SecPdu_Init();\n        if (result == E_OK) {\n"
            "            result = KeyM_Init(&first, &second);\n        }"
        ),
    ),
    "SWR-037 CAN の口を開いたあとで比べる": (
        ECUM_STORED,
        "result = KeyM_Init(&first, &second);",
        (
            "{ extern Std_ReturnType CanIf_Init(const char *); extern char *getenv(const char *);\n"
            '        result = CanIf_Init(getenv("VECU_CAN_IF")); }\n        if (result == E_OK) {\n'
            "            result = KeyM_Init(&first, &second);\n        }"
        ),
    ),
    "SWR-037 隣どうしのメッセージの鍵だけを比べる": (
        KEYM,
        "(same == TRUE) && (check == E_OK)",
        "(same == TRUE) && (i == (messageIndex + 1U)) && (check == E_OK)",
    ),
    "SWR-037 最後の鍵とだけ比べる": (
        KEYM,
        "(same == TRUE) && (check == E_OK)",
        "(same == TRUE) && (i == (Bsw_Ecu.messageCount - 1U)) && (check == E_OK)",
    ),
    "SWR-037 最初の1バイトだけを比べる": (
        CSM,
        "        equal = Csm_IsKeyEqual(firstKeyId, second);\n",
        "        equal = (FindKey(firstKeyId)[0] == second[0]);\n",
    ),
    "SWR-037 違う鍵でも起動しない": (
        KEYM,
        "same = Csm_AreKeysEqual(firstKeyId, secondKeyId);",
        "same = TRUE;",
    ),
    # 値を持つ Csm の中で、標準エラー（2）へそのまま書く
    "SWR-037 標準エラーに鍵の値を出す": (
        CSM,
        "        equal = Csm_IsKeyEqual(firstKeyId, second);\n",
        (
            "        extern long write(int file, const void *data, size_t length);\n"
            "\n"
            "        equal = Csm_IsKeyEqual(firstKeyId, second) && (write(2, second, CSM_KEY_LENGTH) "
            "> 0);\n"
        ),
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
        NVM_FILE,
        "NvMPlace_MakePath(NewPath, name, NEW_FILE)",
        "NvMPlace_MakePath(NewPath, name, NVM_STORED)",
    ),
    "SWR-031 ファイルを記憶装置に書き込まない": (
        NVM_FILE,
        "synced = fsync(file);",
        "synced = 0;",
    ),
    "SWR-031 鍵のフォルダでなく、カウンターのフォルダを書き込む": (
        NVM_FILE,
        "ok = NvMPlace_CheckFolder(variable, TRUE);",
        'ok = NvMPlace_CheckFolder("VECU_NVM_DIR", TRUE);',
    ),
    "SWR-031 鍵のファイルの名前を、2つの ECU で同じにする": (
        NVM_PLACE,
        "directory, name.kind, Bsw_Ecu.name, name.id",
        "directory, name.kind, (name.kind[0] == 'k') ? \"ecu_b\" : Bsw_Ecu.name, name.id",
    ),
    "SWR-032 反転した値と比べない": (
        NVM_KEY,
        "(result == E_OK) && (ok == TRUE)",
        "(result == E_OK) && ((ok == TRUE) || (key != NULL))",
    ),
    "SWR-033 保存だけして、使う鍵を替えない": (
        CSM,
        "                (void)memcpy(Slots[i].value, value, CSM_KEY_LENGTH);\n",
        "",
    ),
    "SWR-033 問い・待ちを取り消さない": (KEYM, "        Challenge_Init();\n", ""),
    "SWR-033 更新でカウンターを 0 に戻す": (
        HELD,
        "    if (Bsw_Messages[messageIndex].role == BSW_ROLE_COMMAND)\n    {\n        /* 認証に通った",
        "    if (Bsw_Messages[messageIndex].role == BSW_ROLE_KEY_UPDATE)\n    {\n"
        "        (void)memset(AcceptedCounters, 0, sizeof(AcceptedCounters));\n    }\n"
        "    if (Bsw_Messages[messageIndex].role == BSW_ROLE_COMMAND)\n    {\n        /* 認証に通った",
    ),
    "SWR-034 返事を、替える前に（前の鍵で）送る": (
        KEYM,
        "stored = Csm_KeyUpdate(",
        ("SendStatus(message->statusIndex, counter);\n        stored = Csm_KeyUpdate("),
    ),
    "SWR-034 保存に失敗しても返事をする": (
        KEYM,
        "        Dem_Report(DEM_KEY_STORE_FAILED, message->name);",
        (
            "        Dem_Report(DEM_KEY_STORE_FAILED, message->name);\n"
            "        SendStatus(message->statusIndex, counter);"
        ),
    ),
    "SWR-034 返事に、違うカウンターを入れる": (KEYM, "    rest = counter;\n", "    rest = counter + 1U;\n"),
    "SWR-034 鍵を標準エラーに出す": (
        NVM_KEY,
        "        result = NvMFile_Replace(",
        (
            "        extern long write(int file, const void *data, size_t length);\n"
            "\n"
            "        (void)write(2, key, CSM_KEY_LENGTH);\n"
            "        result = NvMFile_Replace("
        ),
    ),
    "SWR-034 鍵を 16 進で標準出力に出す": (
        NVM_KEY,
        ("Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key)\n{\n"),
        (
            "#include <stdio.h>\n"
            "Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key)\n"
            "{\n"
            "    for (uint32_t j = 0U; j < 16U; j++)\n"
            "    {\n"
            '        (void)printf("%02x%s", key[j], (j == 15U) ? "\\n" : "");\n'
            "    }\n"
        ),
    ),
    # 走行中の解錠を断る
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
        "    allowed = FALSE;\n",
        "    allowed = FALSE;\n    if (motion == VEHICLEMOTION_UNKNOWN)\n    {\n"
        "        return TRUE;\n    }\n",
    ),
    "SWR-043 断ったときにタイマーを数え直す": (
        SWC,
        "(void)Rte_Send_SmartUnlock_UnlockDenied(UNLOCKDENIED_MOVING);",
        "(void)Rte_Send_SmartUnlock_UnlockDenied(UNLOCKDENIED_MOVING);\n        ElapsedTicks = 0U;",
    ),
    "SWR-043 断った要求を持ち越す": (
        SWC,
        ("    if ((received == E_OK) && (request == KEYREQUEST_UNLOCK))\n    {\n"),
        (
            "    static uint8_t held = FALSE;\n"
            "    if ((received == E_OK) && (request == KEYREQUEST_UNLOCK))\n"
            "    {\n"
            "        held = TRUE;\n"
            "    }\n"
            "    if (held == TRUE)\n"
            "    {\n"
            "        held = (speed >= SMARTUNLOCK_MOVING_SPEED_KMH) ? TRUE : FALSE;\n"
        ),
    ),
    "SWR-043 走行中の理由を出さない": (
        SWC,
        "(void)Rte_Send_SmartUnlock_UnlockDenied(UNLOCKDENIED_MOVING);",
        "allowed = FALSE;",
    ),
    "SWR-043 車速が分からない理由を出さない": (
        SWC,
        "(void)Rte_Send_SmartUnlock_UnlockDenied(UNLOCKDENIED_SPEED_UNKNOWN);",
        "allowed = FALSE;",
    ),
    "SWR-043 断った周期の残りの処理を飛ばす": (
        SWC,
        "requested = IsUnlockAllowed(motion);",
        "if (!IsUnlockAllowed(motion))\n        {\n            return;\n        }",
    ),
    "SWR-042 要求があるときだけ車速を読む": (
        SWC,
        (
            "    speed = ReadSpeed();\n"
            "    motion = ToMotion(speed);\n"
            "    (void)Rte_Write_SmartUnlock_VehicleMotion(motion); /* 失敗しない。BSW が値を確かめる */\n"
            "    received = Rte_Receive_SmartUnlock_UnlockRequest(&request);\n"
        ),
        (
            "    received = Rte_Receive_SmartUnlock_UnlockRequest(&request);\n"
            "    speed = VEHICLESPEED_UNKNOWN;\n"
            "    if ((received == E_OK) && (request == KEYREQUEST_UNLOCK))\n"
            "    {\n"
            "        speed = ReadSpeed();\n"
            "    }\n"
            "    motion = ToMotion(speed);\n"
            "    (void)Rte_Write_SmartUnlock_VehicleMotion(motion); /* 失敗しない。BSW が値を確かめる */\n"
        ),
    ),
    "SWR-007 ドアの入力に期限を付けない": (
        YAML,
        "io: door_state, initial: UNKNOWN, max_age_ms: 200 }",
        "io: door_state, initial: UNKNOWN }",
    ),
    "SWR-007 ドアの期限を1周期のばす": (
        YAML,
        "io: door_state, initial: UNKNOWN, max_age_ms: 200 }",
        "io: door_state, initial: UNKNOWN, max_age_ms: 210 }",
    ),
    "SWR-007 古くなったドアの値を固定しない": (
        RTE,
        "        Buffer_{{ p.id }} = {{ p.type | upper }}_{{ p.initial }};\n    }\n",
        "        if ((value != NULL) && {{ 'TRUE' if p.type == 'DoorState' else 'FALSE' }})\n        {\n"
        "            *value = {{ p.type | upper }}_{{ p.initial }};\n            return E_OK;\n        }\n"
        "        Buffer_{{ p.id }} = {{ p.type | upper }}_{{ p.initial }};\n    }\n",
    ),
    # 型が同じ口は、ecu_a の入力（io）と ecu_b の受信（signal）の2つ。つなぎ先で選び、片方だけを壊す
    "SWR-042 車速の古さを見ない": (
        RTE,
        "age >= {{ p.max_age_macro }})",
        'age >= {{ "UINT32_MAX" if p.signal is defined else p.max_age_macro }})',
    ),
    "SWR-042 古さの境目を1周期ずらす": (
        RTE,
        "age >= {{ p.max_age_macro }})",
        'age {{ ">" if p.signal is defined else ">=" }} {{ p.max_age_macro }})',
    ),
    "SWR-042 古くなった値を固定しない": (
        RTE,
        "        Buffer_{{ p.id }} = {{ p.type | upper }}_{{ p.initial }};\n    }\n",
        "{% if p.signal is defined %}\n        if (value != NULL)\n        {\n"
        "            *value = {{ p.type | upper }}_{{ p.initial }};\n"
        "            return CheckArrival_{{ p.id }}(now);\n        }\n{% endif %}\n"
        "        Buffer_{{ p.id }} = {{ p.type | upper }}_{{ p.initial }};\n    }\n",
    ),
    "SWR-042 最初の車速を 0 km/h にする": (
        RTE,
        "{% else %}\n    Buffer_{{ p.id }} = {{ p.type | upper }}_{{ p.initial }};\n",
        "{% else %}\n    Buffer_{{ p.id }} = "
        '{{ "0U" if p.signal is defined else p.type | upper ~ "_" ~ p.initial }};\n',
    ),
    "SWR-040 車速の入力に期限を付けない": (
        YAML,
        "io: vehicle_speed, initial: UNKNOWN, max_age_ms: 200, report_lost: true }",
        "io: vehicle_speed, initial: UNKNOWN, max_age_ms: 60000, report_lost: true }",
    ),
    "SWR-040 車速の入力の期限を1周期のばす": (
        YAML,
        "io: vehicle_speed, initial: UNKNOWN, max_age_ms: 200, report_lost: true }",
        "io: vehicle_speed, initial: UNKNOWN, max_age_ms: 210, report_lost: true }",
    ),
    "SWR-051 飛ばした数を、RTE に渡さない": (
        ECUM,
        "        Rte_OnCyclesSkipped(missed);\n",
        "",
    ),
    "SWR-051 渡す数を1つ減らす": (
        ECUM,
        "Rte_OnCyclesSkipped(missed);",
        "Rte_OnCyclesSkipped(missed - 1U);",
    ),
    "SWR-051 打ち切る前の数を渡す": (
        ECUM,
        "Rte_OnCyclesSkipped(missed);",
        "Rte_OnCyclesSkipped((uint32_t)(delay / 10000000U) + 1U);",
    ),
    "SWR-051 止まっていた時間も、届かない時間に数える": (
        RTE,
        "    ArrivedTick_{{ p.id }} = now - (now - count - ArrivedTick_{{ p.id }});\n",
        "    (void)count;\n    (void)now;\n",
    ),
    "SWR-051 止まるたびに、0 から数え直す": (
        RTE,
        "    ArrivedTick_{{ p.id }} = now - (now - count - ArrivedTick_{{ p.id }});\n",
        "    (void)count;\n    ArrivedTick_{{ p.id }} = now;\n",
    ),
    "SWR-042 止まっていた時間を、車速の値の古さに数えない": (
        RTE,
        "    ArrivedTick_{{ p.id }} = now - (now - count - ArrivedTick_{{ p.id }});\n",
        (
            "    ArrivedTick_{{ p.id }} = now - (now - count - ArrivedTick_{{ p.id }});\n"
            "    ReceivedTick_{{ p.id }} += count;\n"
        ),
    ),
    "SWR-051 止まると、届かない印を消す": (
        RTE,
        "    ArrivedTick_{{ p.id }} = now - (now - count - ArrivedTick_{{ p.id }});\n",
        (
            "    ArrivedTick_{{ p.id }} = now - (now - count - ArrivedTick_{{ p.id }});\n"
            "    Arrival_{{ p.id }} = E_OK;\n"
        ),
    ),
    "SWR-007 止まっていた時間を、ドアの値の古さに数えない": (
        RTE,
        "    ArrivedTick_{{ p.id }} = now - (now - count - ArrivedTick_{{ p.id }});\n{% endfor %}\n",
        (
            "    ArrivedTick_{{ p.id }} = now - (now - count - ArrivedTick_{{ p.id }});\n{% endfor %}\n"
            '{% for p in ports %}\n{% if "max_age_ticks" in p and "report_lost" not in p %}\n'
            "    ReceivedTick_{{ p.id }} += count;\n{% endif %}\n{% endfor %}\n"
        ),
    ),
    "SWR-051 「届いた」で、値の古さも新しくする": (
        RTE,
        "    ArrivedTick_{{ p.id }} = Os_GetTick();\n",
        "    ArrivedTick_{{ p.id }} = Os_GetTick();\n    ReceivedTick_{{ p.id }} = Os_GetTick();\n",
    ),
    "SWR-051 期限が切れても、ふつうの戻り値を返す": (
        RTE,
        "        Arrival_{{ p.id }} = RTE_E_MAX_AGE_EXCEEDED;\n",
        "        Arrival_{{ p.id }} = E_OK;\n",
    ),
    "SWR-051 一度も届いていなくても、ふつうの戻り値を返す": (
        RTE,
        "    Arrival_{{ p.id }} = RTE_E_NEVER_RECEIVED;\n",
        "    Arrival_{{ p.id }} = E_OK;\n",
    ),
    "SWR-051 届かない印を、次に届くまで持たない": (
        RTE,
        "        Arrival_{{ p.id }} = RTE_E_MAX_AGE_EXCEEDED;\n",
        "        return RTE_E_MAX_AGE_EXCEEDED;\n",
    ),
    "SWR-050 決まりにない入力を「届いた」とする": (
        RTE,
        "        /* 読めない値は、前の値のままにせず「分からない」にする（安全側） */\n",
        "{% if p.report_lost is defined %}\n        MarkArrived_{{ p.id }}();\n{% endif %}\n",
    ),
    "SWR-051 保存の結果を待ってから「届いた」とする": (
        HELD,
        "    SecPduRoute_NotifyAlive(messageIndex, firstSeen);\n",
        "",
    ),
    "SWR-051 開始の合図の保存の失敗を、相手のせいにする": (
        HELD,
        "        /* カウンターを進めない。送り直したフレームを、もう一度確かめられる */\n"
        "        SecPduRoute_NotifyUnanswered(messageIndex, held->firstSeen);\n",
        "",
    ),
    "SWR-051 開始の合図の保存の遅れを、相手のせいにする": (
        HELD,
        "            SecPduRoute_NotifyUnanswered(i, HeldFrames[i].firstSeen);\n",
        "",
    ),
    "SWR-051 保存を待つ間に捨てた開始の合図を、相手のせいにする": (
        HELD,
        "        SecPduRoute_NotifyUnanswered(messageIndex, firstSeen);\n",
        "",
    ),
    "SWR-051 録った開始の合図の再送で、届かない故障を消す": (
        ROUTE,
        "    if ((message->role == BSW_ROLE_START) && (firstSeen == TRUE))\n",
        "    if ((message->role == BSW_ROLE_START) && (firstSeen <= TRUE))\n",
    ),
    "SWR-051 保存できずに断ったフレームの再送で、届かない故障を消す": (
        ROUTE,
        "    if ((forSwc == TRUE) && (firstSeen == TRUE))\n",
        "    if ((forSwc == TRUE) && (firstSeen <= TRUE))\n",
    ),
    "SWR-051 見た番号を覚えない": (
        ROUTE,
        "        SeenCounters[messageIndex] = counter;\n        firstSeen = TRUE;\n",
        "        firstSeen = TRUE;\n",
    ),
    "SWR-051 期限の間際に返した問いの遅れを、相手のせいにする": (
        HELD,
        "(waited >= Bsw_Ecu.answerLimitTicks))\n",
        "((waited >= Bsw_Ecu.answerLimitTicks) && (waited == 0U)))\n",
    ),
    "SWR-051 間に合う問いでも、この ECU の都合とする": (
        HELD,
        "(waited >= Bsw_Ecu.answerLimitTicks))\n",
        "((waited + 1U) >= Bsw_Ecu.answerLimitTicks))\n",
    ),
    "SWR-051 問いを出せないことを、相手のせいにする": (
        HELD,
        "(delivered == E_NO_DATA) || ",
        "(delivered > E_NO_DATA) || ",
    ),
    "SWR-051 問いを返せない間の再送で、届かない故障を消す": (
        HELD,
        "        SecPduRoute_NotifyUnanswered(messageIndex, HeldFrames[messageIndex].firstSeen);\n",
        "        SecPduRoute_NotifyUnanswered(messageIndex, TRUE);\n",
    ),
    "SWR-051 問いを返せた開始の合図でも「届いた」とする": (
        ROUTE,
        "        result = Challenge_OnStart(message->commandIndex, payload);\n",
        "        result = Challenge_OnStart(message->commandIndex, payload);\n"
        "        Rte_OnMessageArrived(message->commandIndex);\n",
    ),
    "SWR-051 認証に失敗しても「届いた」とする": (
        SEC,
        "        Dem_Report(DEM_AUTH_FAILED, Bsw_Messages[messageIndex].name);\n",
        "        Dem_Report(DEM_AUTH_FAILED, Bsw_Messages[messageIndex].name);\n" + ARRIVED,
    ),
    "SWR-051 再送でも「届いた」とする": (
        SEC,
        "        Dem_Report(DEM_FRESHNESS_FAILED, message->name);\n",
        "        Dem_Report(DEM_FRESHNESS_FAILED, message->name);\n" + ARRIVED,
    ),
    "SWR-051 問いがなくても「届いた」とする": (
        SEC,
        "        Dem_Report(DEM_CHALLENGE_MISSING, message->name);\n",
        "        Dem_Report(DEM_CHALLENGE_MISSING, message->name);\n" + ARRIVED,
    ),
    "SWR-050 入力の故障を、起動の直後に待たない": (
        SPEED_SENDER,
        "        if (WaitedCount >= SPEEDSENDER_REPORTMOTION_INPUT_START_WAIT_COUNT)\n",
        "        if (WaitedCount >= 1U)\n",
    ),
    "SWR-050 入力の故障を、毎周期知らせる": (
        SPEED_SENDER,
        "    if (now != InputFault)\n",
        "    if ((now != InputFault) || (now == FAULTSTATE_ACTIVE))\n",
    ),
    "SWR-050 入力が戻っても知らせない": (
        SPEED_SENDER,
        "    if (now != InputFault)\n",
        "    if (now > InputFault)\n",
    ),
    "SWR-051 届かない故障を、起動の直後に待たない": (
        SWC,
        "        if (SpeedWaitedCount >= SMARTUNLOCK_STEP_SPEED_START_WAIT_COUNT)\n",
        "        if (SpeedWaitedCount >= 1U)\n",
    ),
    "SWR-051 起動の待ちを、届いたあとにも当てる": (
        SWC,
        "    if (result == RTE_E_MAX_AGE_EXCEEDED)\n",
        "    if ((result == RTE_E_MAX_AGE_EXCEEDED) &&\n"
        "        (++SpeedWaitedCount >= SMARTUNLOCK_STEP_SPEED_START_WAIT_COUNT))\n",
    ),
    "SWR-051 届かない故障を、毎周期知らせる": (
        SWC,
        "    if (now != SpeedLost)\n",
        "    if ((now != SpeedLost) || (now == FAULTSTATE_ACTIVE))\n",
    ),
    "SWR-051 届くようになっても知らせない": (
        SWC,
        "    if (now != SpeedLost)\n",
        "    if (now > SpeedLost)\n",
    ),
    # 錠が動いたかの確かめと、出し直し
    "SWR-053 錠への指示も、BSW が覚えて出し直す": (
        YAML,
        "type: LockCommand, io: lock_command, keep_last: false }",
        "type: LockCommand, io: lock_command }",
    ),
    "SWR-053 出し直すとき、待つ間のドアを見ない": (
        LOCK,
        "    if (IsDoorSafe == FALSE)\n",
        "    if ((IsDoorSafe == FALSE) && (Tries == 0U))\n",
    ),
    "SWR-053 出し直すとき、待つ間の車速を見ない": (
        LOCK,
        ("    if (DropReason != NO_REASON)\n    {\n        IsChecking"),
        ("    if ((DropReason != NO_REASON) && (Tries == 0U))\n    {\n        IsChecking"),
    ),
    "SWR-053 錠の状態を見ず、いつも動いたとみなす": (
        LOCK,
        "    else if (moved == TRUE)\n",
        "    else if ((moved == TRUE) || (lock != LOCKSTATE_UNKNOWN))\n",
    ),
    "SWR-053 施錠の回数の上限を外す": (
        LOCK,
        "    else if (Tries < limit)\n",
        "    else if ((Tries < limit) || (IsRelock == FALSE))\n",
    ),
    "SWR-053 解錠の回数の上限を外す": (
        LOCK,
        "    else if (Tries < SMARTUNLOCK_LOCK_TRIES)\n",
        "    else if (Tries > 0U)\n",
    ),
    "SWR-053 10秒ごとの施錠も、3回ずつ出す": (
        LOCK,
        "            IsRelock = TRUE;\n",
        "            IsRelock = FALSE;\n",
    ),
    "SWR-053 10秒ごとの施錠を、1回だけにする": (
        LOCK,
        "        limit = SMARTUNLOCK_RELOCK_TRIES;\n",
        "        limit = 1U;\n",
    ),
    "SWR-053 最後の周期だけ分からなくても、動いたとみなす": (
        LOCK,
        (
            "        if (HasNotMoved == TRUE)\n"
            "        {\n            IsStuck = TRUE;\n            IsRelock = TRUE;\n"
        ),
        (
            "        if ((HasNotMoved == TRUE) && (IsUnknown == FALSE))\n"
            "        {\n            IsStuck = TRUE;\n            IsRelock = TRUE;\n"
        ),
    ),
    "SWR-054 施錠の指示の前からの「施錠」でも、300 ms の終わりまで待つ": (
        LOCK,
        "    else if (Target == LOCKSTATE_UNLOCKED)\n    {\n        /* もう「解錠」",
        "    else if (LastKnown == Target)\n    {\n        /* もう「解錠」",
    ),
    "SWR-053 指示の前からの状態を、すぐ動いた証拠にする": (
        LOCK,
        "        MustSettle = TRUE;\n",
        "",
    ),
    "SWR-054 手で開けた錠に、施錠の指示を出す": (
        SWC,
        "        Current = STATE_HOLD; /* 中の人が開けた錠を、自動で閉め直さない */\n",
        "        LockCheck_Order(LOCKCOMMAND_LOCK);\n",
    ),
    "SWR-054 手で開けた錠を、10秒後に施錠する": (
        SWC,
        "        Current = STATE_HOLD; /* 中の人が開けた錠を、自動で閉め直さない */\n",
        ("        Current = STATE_WAITING;\n        ElapsedTicks = 0U;\n"),
    ),
    "SWR-054 施錠を指示した周期に手で開けると、解錠のままにする": (
        SWC,
        "(result == LOCKRESULT_HAND_UNLOCKED) && (before == STATE_LOCKED)",
        ("(result == LOCKRESULT_HAND_UNLOCKED) && ((before == STATE_LOCKED) || (Current == STATE_LOCKED))"),
    ),
    "SWR-052 分からない錠を「施錠」とみなす": (
        LOCK,
        ("        lock = LOCKSTATE_UNKNOWN;\n    }\n    received = 0U;\n"),
        (
            "        lock = LOCKSTATE_LOCKED;\n"
            "    }\n"
            "    if (lock == LOCKSTATE_UNKNOWN)\n"
            "    {\n"
            "        lock = LOCKSTATE_LOCKED;\n"
            "    }\n"
            "    received = 0U;\n"
        ),
    ),
    "SWR-053 錠が分からないとき、出し直さない": (
        LOCK,
        "    else if (moved == TRUE)\n",
        "    else if ((moved == TRUE) || (lock == LOCKSTATE_UNKNOWN))\n",
    ),
    "SWR-053 300 ms 後の値だけを見る": (
        LOCK,
        "    else if (moved == TRUE)\n",
        "    else if ((moved == TRUE) && ((CheckTicks + 1U) >= SMARTUNLOCK_STEP_LOCK_CHECK_COUNT))\n",
    ),
    "SWR-053 前の指示を替えたあとも、すぐに動いたとみなす": (
        LOCK,
        "    MustSettle = IsChecking;\n",
        "    MustSettle = FALSE;\n",
    ),
    "SWR-053 解錠を出し直すときに、状態も決め直す": (
        SWC,
        ("            ElapsedTicks = 0U;\n            break;\n"),
        ("            ElapsedTicks = 0U;\n            Current = STATE_WAITING;\n            break;\n"),
    ),
    "SWR-053 10秒を、1回目の解錠から数える": (
        SWC,
        ("            ElapsedTicks = 0U;\n            break;\n"),
        "            break;\n",
    ),
    "SWR-052 錠の故障の原因を1つにまとめる": (
        LOCK,
        ("    IsUnknown = FALSE;\n    if ("),
        (
            "    IsUnknown = FALSE;\n"
            "    if ((lock != LOCKSTATE_UNKNOWN) && (LastKnown == lock))\n"
            "    {\n"
            "        IsStuck = FALSE;\n"
            "    }\n"
            "    if ("
        ),
    ),
    "SWR-052 錠が動いても、故障を消さない": (
        LOCK,
        "    if (HasToMove == TRUE)\n",
        "    if (HasToMove > TRUE)\n",
    ),
    "SWR-052 動いた証拠がなくても、故障を消す": (
        LOCK,
        "    if (HasToMove == TRUE)\n",
        "    if (HasToMove <= TRUE)\n",
    ),
    "SWR-052 起動の直後に、錠の状態を待たない": (
        LOCK,
        "    if ((lock == LOCKSTATE_UNKNOWN) && (StartTicks >= SMARTUNLOCK_STEP_LOCK_START_WAIT_COUNT))\n",
        "    if (lock == LOCKSTATE_UNKNOWN)\n",
    ),
    "SWR-053 試せなかった指示を残す": (
        ECUM_OUTPUT,
        "        DropUnsent(ioIndex);\n",
        ("        if (ioIndex == 0U)\n        {\n            DropUnsent(ioIndex);\n        }\n"),
    ),
    "SWR-053 空けておく 500 ms の期限を外す": (
        ECUM_OUTPUT,
        "    if (elapsedMs >= KEEP_SPACE_MS)\n",
        "    if (elapsedMs > UINT64_MAX - 1U)\n",
    ),
    "SWR-052 錠の状態の期限を外す": (
        YAML,
        "io: lock_state, initial: UNKNOWN, max_age_ms: 200 }",
        "io: lock_state, initial: UNKNOWN }",
    ),
    "SWR-053 新しい要求で、前の確かめを捨てない": (
        SWC,
        "        LockCheck_Cancel(); /* 前の指示を、この周期に出し直させない */\n",
        "        ;\n",
    ),
    "SWR-053 場所を空けずに、記録の行を書く": (
        ECUM_OUTPUT,
        "        KeepsSpace = TRUE;\n",
        "        KeepsSpace = FALSE;\n",
    ),
    "SWR-053 解錠をあきらめたら「施錠」にする": (
        LOCK,
        "            (void)Rte_Send_SmartUnlock_UnlockDenied(UNLOCKDENIED_LOCK_STUCK); /* 上と同じ */\n",
        (
            "            (void)Rte_Send_SmartUnlock_UnlockDenied(UNLOCKDENIED_LOCK_STUCK);\n"
            "            result = LOCKRESULT_HAND_LOCKED;\n"
        ),
    ),
    "SWR-042 起動で、受け渡す値を初めの値にしない": (ECUM_PREPARE, ("    Rte_Start();\n"), ""),
    "SWR-006 起動で、ドアを「分からない」にしない": (
        RTE,
        "{% else %}\n    Buffer_{{ p.id }} = {{ p.type | upper }}_{{ p.initial }};\n",
        "{% elif p.type != 'DoorState' %}\n    Buffer_{{ p.id }} = {{ p.type | upper }}_{{ p.initial }};\n",
    ),
    "SWR-002 起動で、前の要求を消さない": (
        RTE,
        "    Buffer_{{ p.id }} = 0U;\n    Fresh_{{ p.id }} = FALSE;\n",
        "",
    ),
    "SWR-015 中身のないメッセージを見ない": (RTE, "    if (payload != NULL)\n", "    if (TRUE)\n"),
    "SWR-042 範囲外の車速が届いたら、前の値を残す": (
        RTE,
        "\n        Buffer_{{ p.id }} = {{ p.type | upper }}_UNKNOWN;",
        '{{ "" if p.type == "VehicleSpeed" and p.signal is defined else '
        '"Buffer_" ~ p.id ~ " = " ~ p.type | upper ~ "_UNKNOWN;" }}',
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
    "SWR-042 範囲の上を1つ広げる": (NAMES, 'ends["max"], "<="', 'ends["max"] + 1, "<="'),
    "SWR-041 車速だけ、問いがなくても受け入れる": (
        SEC,
        "        ready = Challenge_GetValid(messageIndex, challenge);",
        "        ready = Challenge_GetValid(messageIndex, challenge) ||\n"
        "                (Bsw_Messages[messageIndex].dataId == 0x140U);",
    ),
    "SWR-041 車速だけ、問いを含めずに計算したものも受け入れる": (
        SEC,
        "        result = Csm_AeadDecrypt(message->keyId, in, DecryptedPayload);\n",
        "        result = Csm_AeadDecrypt(message->keyId, in, DecryptedPayload);\n"
        "        if ((result != E_OK) && (message->dataId == 0x140U))\n        {\n"
        "            in.aadLength = SECPDU_AAD_BASE_LENGTH;\n"
        "            result = Csm_AeadDecrypt(message->keyId, in, DecryptedPayload);\n        }\n",
    ),
    # カバレッジで見つけた、テストが通りにくい守り
    "SWR-013 メッセージの上限を見ない（SecPdu）": (
        SEC,
        "Bsw_Ecu.messageCount > BSW_MAX_MESSAGES",
        "Bsw_Ecu.messageCount > 200U",
    ),
    "SWR-013 メッセージの上限を見ない（Csm）": (
        CSM,
        "Bsw_Ecu.messageCount > BSW_MAX_MESSAGES",
        "Bsw_Ecu.messageCount > 200U",
    ),
    "SWR-013 起動の前の受信を通す": (
        SEC,
        "if ((Initialized == TRUE) && (data != NULL))",
        "if (((Initialized == TRUE) || (length > 0U)) && (data != NULL))",
    ),
    "SWR-013 読めないファイルを工場出荷の状態とみなす": (NVM_FILE, "if (errno == ENOENT)", "if (errno != 0)"),
    "SWR-014 受信だけのメッセージを送る": (
        SEC,
        "(unprotected == FALSE) && (Bsw_Messages[messageIndex].isTx == TRUE)",
        "(unprotected == FALSE)",
    ),
    "SWR-014 範囲外の番号を見ない（口）": (
        SEC,
        "if ((payload != NULL) && (messageIndex < Bsw_Ecu.messageCount))",
        "if ((payload != NULL) && (messageIndex < 255U))",
    ),
    "SWR-014 範囲外の番号を見ない（送信）": (
        SEC,
        "(Initialized == TRUE) && (payload != NULL) && (messageIndex < Bsw_Ecu.messageCount)",
        "(Initialized == TRUE) && (payload != NULL)",
    ),
    "SWR-010 暗号化に失敗しても送る": (
        TX,
        "    if (result == E_OK)\n    {\n        result = CanIf_Transmit(",
        "    if (result <= E_NOT_OK)\n    {\n        result = CanIf_Transmit(",
    ),
    "SWR-010 知らない鍵の暗号化を成功にする": (
        CSM,
        "/* 鍵がない。平文のまま送らせない */",
        "result = E_OK;",
    ),
    "SWR-010 知らない鍵の復号を成功にする": (
        CSM,
        "/* 鍵か、書く所がない。認証に失敗したのと同じ扱いにする */",
        "result = E_OK;",
    ),
    "SWR-030 知らない鍵で同じと答える": (
        CSM,
        "if ((usable == TRUE) && (difference == NO_BITS))",
        "if (((usable == TRUE) || (value != NULL)) && (difference == NO_BITS))",
    ),
    "SWR-001 UNLOCK でない値も送る": (
        KEY_RECEIVER,
        "(received == E_OK) && (request == KEYREQUEST_UNLOCK)",
        "(received == E_OK)",
    ),
    "SWR-001 届いていなくても送る": (
        KEY_RECEIVER,
        "(received == E_OK)",
        "(received <= E_NO_DATA)",
    ),
    "SWR-015 ecu_a が CAN の値を受け取る": (
        RTE,
        "    (void)messageIndex;\n    (void)payload;\n",
        "    (void)payload;\n    result = (messageIndex == 0U) ? E_OK : E_NOT_OK;\n",
    ),
    "入力が閉じても終わらない": (
        ECUM_INPUT,
        "KeepRunning = FALSE; /* 入力が閉じたか",
        "KeepRunning = TRUE; /* 入力が閉じたか",
    ),
    "終わりの命令のあとの行も実行する": (
        ECUM_INPUT,
        "        if (KeepRunning == TRUE)\n",
        "        if (i < count)\n",
    ),
    "解析（C） 長さを見ない": (
        PARSE,
        "if (frame.length != expected)",
        "if ((frame.length == 255U) || (expected == 0U))",
    ),
    "解析（C） 1つ短い長さを受け入れる": (
        PARSE,
        "if (frame.length != expected)",
        "if ((frame.length + 1U) != expected)",
    ),
    "解析（C） カウンターの並びを逆にする": (PARSE, "| data[i];", "| data[7U - i];"),
    "解析（C） 送る側の ID も受ける": (PARSE, "(entry->isTx == FALSE) && ", ""),
    "解析（C） ID を比べない": (PARSE, "(entry->canId == canId)", "(canId != 0U)"),
    # 保存を待つ間も周期を止めない
    "SWR-024 保存の終わりを待たずに渡す": (
        HELD,
        "status = NvM_GetStatus(Bsw_Messages[first].dataId);",
        "status = NVM_DONE;",
    ),
    "SWR-013 保存に失敗しても渡す": (HELD, "if (status == NVM_DONE)", "if (status != NVM_BUSY)"),
    "SWR-012 保存中のカウンターと比べない": (
        HELD,
        "last = held->highest; /*",
        "/*",
    ),
    "SWR-024 届いた順でなく、保存できた順に渡す": (
        HELD,
        ("    empty = SecPduQueue_IsEmpty();\n"),
        (
            "    empty = SecPduQueue_IsEmpty();\n"
            "    if ((empty == FALSE) && (NvM_GetStatus(Bsw_Messages[first].dataId) == NVM_BUSY))\n"
            "    {\n"
            "        SecPduQueue_RemoveFirst();\n"
            "        SecPduQueue_Add(first);\n"
            "        first = SecPduQueue_GetFirst();\n"
            "    }\n"
        ),
    ),
    "SWR-022 要求を、問いなしでも送る": (SEC, "        unprotected = TRUE;", "        unprotected = FALSE;"),
    "SWR-024 遅れたフレームも渡す": (
        HELD,
        "(waited >= Bsw_Ecu.holdLimitTicks)",
        "(waited == UINT32_MAX)",
    ),
    "SWR-024 遅れの境目を1周期ずらす": (
        HELD,
        ">= Bsw_Ecu.holdLimitTicks",
        "> Bsw_Ecu.holdLimitTicks",
    ),
    "SWR-024 遅れを、列の先頭だけ見る": (
        HELD,
        "(waited >= Bsw_Ecu.holdLimitTicks)",
        "(waited >= Bsw_Ecu.holdLimitTicks) && (i == SecPduQueue_GetFirst())",
    ),
    "SWR-024 遅れて捨てたフレームを、もう一度捨てる": (
        HELD,
        "(HeldFrames[i].dropped == FALSE) &&\n            (waited",
        "(waited",
    ),
    "SWR-047 捨てたフレームの中身を、保存が終わるまで残す": (
        HELD,
        "    SecPdu_Wipe(held->payload, BSW_MAX_PAYLOAD);\n    held->dropped = TRUE;\n",
        "    held->dropped = TRUE;\n",
    ),
    "SWR-033 もう捨てたフレームを、鍵が替わったときにまた捨てる": (
        HELD,
        "(HeldFrames[i].dropped == FALSE) &&\n            (Bsw_Messages",
        "(Bsw_Messages",
    ),
    "SWR-024 保存中に届いた分を毎回記録する": (
        HELD,
        "        HeldFrames[messageIndex].busyReported = TRUE;\n",
        "",
    ),
    "SWR-033 替えた鍵で守った、保存中のフレームを渡す": (
        KEYM,
        "        SecPdu_DropHeld(message->targetKeyId);\n",
        "",
    ),
    "SWR-033 ほかの鍵で守った、保存中のフレームも捨てる": (
        HELD,
        "(Bsw_Messages[i].keyId == keyId)",
        "(keyId != 0U)",
    ),
    "SWR-036 届いた時点の車の状態を見ない": (
        KEYM,
        "motion = MotionAtArrival[messageIndex];",
        "motion = (messageIndex == UINT8_MAX) ? MotionAtArrival[0] : BSWM_MOTION_STOPPED;",
    ),
    "SWR-036 保存のあとの車の状態を見ない": (
        KEYM,
        "        motion = BswM_GetVehicleMotion();\n",
        "        motion = BSWM_MOTION_STOPPED;\n",
    ),
    "SWR-036 車速を渡した周期に、鍵の更新も渡す": (
        HELD,
        "        DataDelivered = TRUE;\n",
        "        DataDelivered = FALSE;\n",
    ),
    "SWR-036 問い付きの車速を渡した周期に、鍵の更新も渡す": (
        ROUTE,
        "if ((role == BSW_ROLE_PLAIN) || (role == BSW_ROLE_COMMAND))",
        "if (role == BSW_ROLE_PLAIN)",
    ),
    "SWR-012 保存を待つ間に捨てたフレームの番号を覚えない": (
        HELD,
        "if (newerDropped == TRUE)",
        "if (newerDropped && (messageIndex == UINT8_MAX))",
    ),
    "SWR-012 捨てた番号の保存に失敗したら忘れる": (
        HELD,
        "        AcceptedCounters[messageIndex] = held->counter; /* 捨てた",
        "        /* 捨てた",
    ),
    "SWR-024 遅れて捨てた車速のあとも、前の車速を信じる": (
        HELD,
        "            TellLost(i);\n",
        "",
    ),
    "SWR-024 待つ間に車速を捨てても、前の車速を信じる": (HELD, ("        TellLost(messageIndex);\n"), ""),
    "SWR-024 保存に失敗したときだけ、捨てた車速のあとも前の車速を信じる": (
        HELD,
        ("        TellLost(messageIndex);\n"),
        ("        if (stored == TRUE) { TellLost(messageIndex); }\n"),
    ),
    "SWR-042 渡せなかった車速を「分からない」にしない": (
        RTE,
        "{% if lost %}",
        "{% if false %}",
    ),
    "SWR-012 捨てたフレームの番号と比べない": (
        HELD,
        "last = held->highest;",
        "last = held->counter;",
    ),
    "SWR-024 捨てたフレームの中身を渡す": (
        HELD,
        ("    if (held->dropped == TRUE)\n    {\n        /*"),
        ("    if (held->dropped && (held->counter == 0U))\n    {\n        /*"),
    ),
    "SWR-036 渡したことを、呼び出しのたびに忘れる": (
        HELD,
        "    more = TRUE;\n",
        ("    more = TRUE;\n    DataDelivered = FALSE;\n"),
    ),
    "SWR-022 操作の前に届いた問いに答える": (
        CHAL,
        "if ((challenge != NULL) && (request->pending == TRUE) && (request->arrived == TRUE))",
        "if ((challenge != NULL) && (request->pending == TRUE))",
    ),
    "SWR-022 保存を待つ間に時間切れにする": (
        CHAL,
        ("(Waiting[commandIndex].arrived == FALSE) &&\n        (within == FALSE)"),
        "(within == FALSE)",
    ),
    "SWR-023 保存できなかった問いを待ち続ける": (
        CHAL,
        "    Waiting[commandIndex].arrived = FALSE;\n",
        "    (void)commandIndex;\n",
    ),
    "SWR-014 起動のときの予約の失敗を見ない": (
        TX,
        "result = NvM_WriteCounter(Bsw_Messages[messageIndex].dataId, ReservedTo[messageIndex]);",
        "(void)NvM_WriteCounter(Bsw_Messages[messageIndex].dataId, ReservedTo[messageIndex]);",
    ),
    "SWR-014 次の予約を、保存が終わる前に使う": (
        TX,
        "if (status == NVM_DONE)",
        "if ((status == NVM_DONE) || Reserving[messageIndex])",
    ),
    "SWR-014 予約を1つの欄にだけ書く": (
        TX,
        "ReservingTo[messageIndex], TRUE);",
        "ReservingTo[messageIndex], FALSE);",
    ),
    "SWR-013 鍵の更新のカウンターを1つの欄にだけ書く": (
        HELD,
        "if (Bsw_Messages[messageIndex].role == BSW_ROLE_KEY_UPDATE)",
        "if (Bsw_Messages[messageIndex].role == BSW_ROLE_PLAIN)",
    ),
    "SWR-013 起動で作るファイルに、前に読んだ中身を写す": (NVM_SLOT, "Content[i] = 0U;", "(void)Content[i];"),
    "SWR-013 新しいほうの欄に上書きする": (
        NVM_SLOT,
        "slot->next = NVM_SLOT_COUNT - 1U - i;",
        "slot->next = i;",
    ),
    "SWR-013 失敗したあとで、書く欄を替える": (
        NVM,
        "if (reply.written == ONE_SLOT)",
        "if (reply.written <= ONE_SLOT)",
    ),
    "SWR-013 小さいほうの欄を読む": (
        NVM_SLOT,
        "(stored > *value)",
        "(stored < *value)",
    ),
    "SWR-013 欄の反転した値と比べない": (
        NVM_SLOT,
        "if (wrong == NO_BITS)",
        "if ((wrong == NO_BITS) || (record != NULL))",
    ),
    "SWR-013 欄を記憶装置に書き込まない": (NVM_FILE, "synced = fsync(file);", "synced = POSIX_OK;"),
    "SWR-024 頼まれた保存を残して止まる": (
        NVM_WORKER,
        "    error = errno;\n    if ((request != NULL)",
        # 0x2000 は POLLRDHUP。相手が閉じていたら、届いている頼みごとを捨てる
        (
            "    error = errno;\n"
            "    {\n"
            "        extern int poll(void *, unsigned long, int);\n"
            "        struct { int file; short want; short got; } look = {port.file, 0x2000, 0};\n"
            "        (void)poll(&look, 1UL, 0);\n"
            "        if (look.got != 0) { size = 0; }\n"
            "    }\n"
            "    if ((request != NULL)"
        ),
    ),
    "SWR-024 返事を待たずに、保存できたことにする": (
        NVM,
        "            job->status = NVM_BUSY;\n",
        "            job->status = NVM_DONE;\n",
    ),
    "SWR-024 返事が来るまで、周期を止めて待つ": (
        NVM_REPLY,
        "(uint32_t)MSG_DONTWAIT | (uint32_t)MSG_TRUNC",
        "(uint32_t)MSG_TRUNC",
    ),
    "SWR-024 終わるときに、返事を待つ時間の上限がない": (
        NVM,
        "    for (looks = 0U; looks < LONGEST_LOOKS; looks++)\n    {\n        if (finished == TRUE)",
        "    for (looks = 0U; looks < 100000U; looks++)\n    {\n        if (finished == TRUE)",
    ),
    "SWR-024 頼んだ所で待つ時間の上限がない": (
        NVM,
        "    for (looks = 0U; looks < LONGEST_LOOKS; looks++)\n    {\n        if ((Waits",
        "    for (looks = 0U; looks < 100000U; looks++)\n    {\n        if ((Waits",
    ),
    # 「保存中のまま」にする外し方では、口を閉じたあとの読み込みが失敗し、結果が変わらない
    "SWR-024 終わるときに、返事が来なくても、保存できたことにする": (
        NVM,
        "            job->status = NVM_FAILED; /* 時間内に",
        "            job->status = NVM_DONE; /* 時間内に",
    ),
    "SWR-024 終わるときに、返事を待たずに口を閉じる": (
        NVM,
        "        if (Jobs[i].status == NVM_BUSY)\n        {\n            finished = FALSE;",
        "        if (Jobs[i].status == NVM_BUSY)\n        {",
    ),
    "SWR-024 終わるときに、プロセスの終わりを待たない": (
        NVM,
        "    finished = NvMProcess_HaveEnded();\n",
        "    finished = TRUE;\n    (void)NvMProcess_HaveEnded();\n",
    ),
    "SWR-013 返事の長さを見ない": (
        NVM_MESSAGE,
        "(length == NVM_REPLY_LENGTH)",
        "(length > 0U)",
    ),
    "SWR-013 返事の番号を見ない": (
        NVM,
        "(reply.blockId == job->request.blockId) && ",
        "",
    ),
    "SWR-013 返事の値を見ない": (
        NVM,
        "(reply.value == job->request.value) &&",
        "(job->request.count > 0U) &&",
    ),
    "SWR-013 返事の、書けた欄の数を見ない": (
        NVM,
        "(reply.written <= job->request.count))",
        "(job->request.count > 0U))",
    ),
    "SWR-013 壊れた返事のあとも、そのプロセスを使う": (
        NVM,
        "        job->isLost = TRUE;\n        job->status = NVM_FAILED;\n",
        "        job->status = NVM_FAILED;\n",
    ),
    "SWR-013 頼む前の、余分な返事を見ない": (
        NVM,
        "    if (step != REPLY_NONE)\n",
        "    if (step == REPLY_LOST)\n",
    ),
    "SWR-013 保存のプロセスが終わっても、待ち続ける": (
        NVM,
        "    else if (step == REPLY_LOST)\n    {\n        Lose(job);\n",
        "    else if (step == REPLY_LOST)\n    {\n        (void)job;\n",
    ),
    "SWR-013 片方の欄だけ書けても、保存できたことにする": (
        NVM,
        "if (reply.written == job->request.count)",
        "if (reply.written > 0U)",
    ),
    "SWR-013 書き込む前に返事をする": (
        NVM_WORKER,
        "            reply.written = Save(request);\n            canReply = SendReply(port, reply);\n",
        (
            "            reply.written = request.count;\n"
            "            canReply = SendReply(port, reply);\n"
            "            (void)Save(request);\n"
        ),
    ),
    "SWR-013 頼みごとの長さを見ない": (
        NVM_MESSAGE,
        "(length == NVM_REQUEST_LENGTH)",
        "(length > 0U)",
    ),
    "SWR-013 頼みごとの、欄の番号を見ない": (
        NVM_MESSAGE,
        "(request->first < NVM_SLOT_COUNT) && ",
        "",
    ),
    "SWR-013 頼みごとの、欄の数を見ない": (
        NVM_MESSAGE,
        " &&\n            (request->count <= NVM_SLOT_COUNT))",
        ")",
    ),
    "SWR-047 鍵を読んだあとに、保存のプロセスを分ける": (
        ECUM_PREPARE,
        "        ready = EcuMStored_StartSaving(manual);\n",
        "        { extern Std_ReturnType Csm_Init(void); (void)Csm_Init(); }\n"
        "        ready = EcuMStored_StartSaving(manual);\n",
    ),
    "SWR-024 ほかの保存のプロセスの口を閉じない": (
        NVM_PROCESS,
        "(void)close(Workers[i].port.file);",
        "(void)Workers[i].port.file;",
    ),
    "SWR-024 保存のプロセスが、頼む側の口を持ち続ける": (
        NVM_PROCESS,
        "        (void)close(ends[ASK_END]); /* 頼む側の口",
        "        /* 頼む側の口",
    ),
    "SWR-024 保存のプロセスが、ECU の入力と出力を持ち続ける": (
        NVM_PROCESS,
        "    input = dup2(Nothing, STDIN_FILENO);\n    output = dup2(Nothing, STDOUT_FILENO);\n",
        "    input = STDIN_FILENO;\n    output = STDOUT_FILENO;\n",
    ),
    "SWR-024 プロセスを分けられなくても起動する": (
        NVM_PROCESS,
        "    else if (saver.process > NEW_PROCESS)\n",
        "    else if (saver.process != NEW_PROCESS)\n",
    ),
    "SWR-024 /dev/null を開けなくても起動する": (
        NVM_PROCESS,
        "    if (Nothing >= FIRST_FILE)\n",
        "    if (Nothing >= POSIX_FAILED)\n",
    ),
    "SWR-024 分けたあとも、/dev/null を開いたままにする": (
        NVM_PROCESS,
        "        (void)close(Nothing); /* 新しいプロセスには",
        "        /* 新しいプロセスには",
    ),
    "SWR-024 保存の処理を始められなくても起動する": (
        ECUM_STORED,
        "        result = NvM_Start(waits);\n",
        "        (void)NvM_Start(waits);\n        result = E_OK;\n",
    ),
    "SWR-048 保存のプロセスが、錠を手放す": (
        NVM_PROCESS,
        "    CloseOthers();\n    ready",
        "    CloseOthers();\n    { extern void NvM_Unlock(void); NvM_Unlock(); }\n    ready",
    ),
    "SWR-048 錠をかけない": (
        NVM_LOCK,
        "locked = flock(LockFile, (int)how);",
        "locked = 0;\n        (void)how;",
    ),
    "SWR-048 錠を取れなくても起動する": (
        NVM_LOCK,
        "        ok = WaitForLock();\n",
        "        (void)WaitForLock();\n",
    ),
    "SWR-048 錠のファイルが、リンクでも開く": (
        NVM_LOCK,
        "(uint32_t)O_CREAT | (uint32_t)O_NOFOLLOW |",
        "(uint32_t)O_CREAT |",
    ),
    "SWR-048 錠のファイルが、ふつうのファイルかを見ない": (
        NVM_LOCK,
        "plainKind = (uint32_t)S_IFREG;",
        "plainKind = kind;",
    ),
    # 数で書いた定数。ビルドは止まらないので、ずれたらテストが落ちることを確かめる（規約の C08-02）
    "C08-02 鍵の更新の中の、鍵の位置をずらす": (KEYM, "#define KEY_OFFSET (8U)", "#define KEY_OFFSET (7U)"),
    "C08-02 口の名前の長さをずらす": (CANIF, "#define NAME_LENGTH (16U)", "#define NAME_LENGTH (17U)"),
    "C08-02 フレーム1つ分の長さをずらす": (CANIF, "#define WHOLE_FRAME (72)", "#define WHOLE_FRAME (71)"),
    "C08-02 行の終わりの印の位置をずらす": (ECUM_INPUT, "#define LINE_END (127U)", "#define LINE_END (128U)"),
    "C08-02 時計を進める行の、命令の長さをずらす": (
        ECUM_INPUT,
        "#define TICK_LENGTH (5U)",
        "#define TICK_LENGTH (4U)",
    ),
    "C08-02 標準の入出力の数をずらす": (
        ECUM_STANDARD,
        "#define NUMBER_COUNT (3)",
        "#define NUMBER_COUNT (2)",
    ),
    "C08-02 鍵の記録の長さをずらす": (
        NVM_KEY,
        "#define KEY_RECORD_LENGTH (32U)",
        "#define KEY_RECORD_LENGTH (31U)",
    ),
    "C08-02 カウンターの反転の位置をずらす": (
        NVM_SLOT,
        "#define INVERTED_AT (8U)",
        "#define INVERTED_AT (7U)",
    ),
    "C08-02 カウンターのファイルの長さをずらす": (
        NVM_SLOT,
        "#define COUNTER_FILE_LENGTH (4112U)",
        "#define COUNTER_FILE_LENGTH (4111U)",
    ),
    "C08-02 カウンターの記録の長さをずらす": (
        NVM_SLOT_HEADER,
        "#define NVM_RECORD_LENGTH (16U)",
        "#define NVM_RECORD_LENGTH (15U)",
    ),
    "C08-02 nonce の中の、カウンターの位置をずらす": (
        BIND,
        "#define NONCE_COUNTER_AT (4U)",
        "#define NONCE_COUNTER_AT (3U)",
    ),
    "C08-02 カウンターを予約する量をずらす": (
        TX,
        "#define COUNTER_RESERVE (1024U)",
        "#define COUNTER_RESERVE (1023U)",
    ),
    "C08-02 カウンターを予約できる上限をずらす": (
        TX,
        "#define COUNTER_LIMIT (18446744073709550591U)",
        "#define COUNTER_LIMIT (18446744073709550592U)",
    ),
    # 別々に決めた定数どうしの関係を破る。初めの3つは tests/unit/test_constants.c が見る。
    # 鍵の更新の長さを鍵の長さ以下にする壊し方は、いつも偽になる条件の警告で、ビルドが止まるので入れない
    "定数 いちばん長いフレームが、CAN FD に入らない": (
        BSW_CFG_H,
        "#define BSW_MAX_PAYLOAD (40U)",
        "#define BSW_MAX_PAYLOAD (41U)",
    ),
    "定数 鍵の更新が、中身の入れ物に入らない": (
        KEYM_H,
        "#define KEYM_UPDATE_LENGTH (24U)",
        "#define KEYM_UPDATE_LENGTH (41U)",
    ),
    "定数 nonce の中で、カウンターがメッセージの番号と重なる": (
        BIND,
        "#define NONCE_COUNTER_AT (4U)",
        "#define NONCE_COUNTER_AT (1U)",
    ),
    "定数 保存の2つの置き場所が重なる": (
        NVM_SLOT,
        "#define SLOT_DISTANCE (4096U)",
        "#define SLOT_DISTANCE (8U)",
    ),
    "定数 入力の行が、時計の命令より短い": (
        ECUM_INPUT,
        "#define LINE_LENGTH (128U)",
        "#define LINE_LENGTH (5U)",
    ),
}

# ファジング（tools/fuzz.sh）だけで見つかるかを見る。CI と同じ種・件数で流し、期待した番号で止まれば OK。
# 番号は docs/test-plans/DTE-15.md の F-1〜F-8
# 守りの名前 → （流す ECU、期待する番号、（ファイル、元の文、外した文））
# 流す ECU が parse のものは、C と Rust の解析を比べる版（docs/test-plans/DTE-20.md の #9）。
# line のものは、入力の行の版。どちらも、単体は流さない
FUZZ_MUTANTS: dict[str, tuple[str, str, Change]] = {
    "入力の行 時計の行の、回数の上限を見ない": (
        "line",
        "LINE",
        (ECUM_INPUT, "if (*count > MAX_TICKS)", "if ((*count > MAX_TICKS) && (text == NULL))"),
    ),
    "入力の行 値 0 の文字を、そのまま読む": (
        "line",
        "LINE",
        (ECUM_INPUT, "        replaced = WRONG_LETTER;", "        replaced = letter;"),
    ),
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
    "Rust 送る側の ID も受ける": ("parse", "C-RUST", (RUST, "entry.is_tx != 0 || ", "")),
    "解析（C） フレームの始まりの、1つ前を読む": (
        "parse",
        "F-1",
        (
            PARSE,
            "            result->counter = GetCounter(frame.data);\n",
            "            result->counter = GetCounter(frame.data);\n"
            "            (void)*(const volatile uint8_t *)(frame.data - 1);\n",
        ),
    ),
    "解析（C） フレームの終わりの、1つ先を読む": (
        "parse",
        "F-1",
        (
            PARSE,
            "            result->counter = GetCounter(frame.data);\n",
            "            result->counter = GetCounter(frame.data);\n"
            "            (void)*(const volatile uint8_t *)(frame.data + frame.length);\n",
        ),
    ),
    "Rust ID を比べない": ("parse", "C-RUST", (RUST, "entry.can_id != can_id", "can_id == 0")),
    "M-1 長さを見ない": (
        "ecu_b",
        "F-2",
        MUTANTS["解析（C） 長さを見ない"],
    ),
    "M-2 拡張 ID の印を消してから渡す": (
        "ecu_b",
        "F-2",
        (CANIF, "SecPdu_RxIndication(frame->can_id,", "SecPdu_RxIndication(frame->can_id & CAN_EFF_MASK,"),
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
        (SEC, "static uint8_t DecryptedPayload[BSW_MAX_PAYLOAD];", "static uint8_t DecryptedPayload[23];"),
    ),
    # 予約（1024 回分）は起動のときに取るので、1つの入力の中では使い切れない。使い切る所は test_held で見る
    "M-8 保存した範囲の外のカウンターで送る": (
        "ecu_a",
        "F-3",
        (
            TX,
            "next.counter = LastUsed[messageIndex] + 1U;",
            "next.counter = LastUsed[messageIndex] + 1U + COUNTER_RESERVE;",
        ),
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
            ("    issued = &IssuedChallenges[commandIndex];\n    within"),
            ("    issued = &IssuedChallenges[0];\n    within"),
        ),
    ),
    "M-12b 車速の問いで、待っている解錠の要求を送る": (
        "ecu_a",
        "F-5",
        # 届いた時点と答える時点の両方で確かめるので、組の番号を全部取り違えさせる
        (ROUTE, "(message->commandIndex", "(0U", 4),
    ),
    "M-13 範囲外の車速を断らない": ("ecu_b", "F-7", MUTANTS["SWR-042 範囲の上を1つ広げる"]),
    "M-14 停車中でなくても鍵を替える": ("ecu_b", "F-6", MUTANTS["SWR-036 車の状態を見ない"]),
    "M-15 車速の鍵と同じ値を受け入れる": ("ecu_a", "F-6", MUTANTS["SWR-030 更新専用の鍵とだけ比べる"]),
    # 保存を待つ道。前に見つけた抜けを、1つずつ戻す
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
            FUZZ_BUILD,
            "key = model->previousKey;",
            "key = (Bsw_Messages[index].keyId == Fuzz_GetSetup()->unlockKeyId) ? key : model->previousKey;",
        ),
    ),
    "W-2 取っておくフレームを、始めから壊しておく": (
        "ecu_b",
        "STASHED_UNLOCK_REJECTED",
        (
            FUZZ_FRAME,
            "    judged = Fuzz_Judge(&made);\n",
            "    made.frame.data[8] ^= 1U;\n    judged = Fuzz_Judge(&made);\n",
        ),
    ),
    "W-3 2回流して比べる所だけで止まる": (
        "ecu_a",
        "比べる前に止まった",
        (
            FUZZ,
            "    (void)atexit(&Fuzz_PrintSummary);",
            '    for (int i = 1; i < *argc; i++) { if (!strcmp((*argv)[i], "-runs=5000")) { abort(); } }\n'
            "    (void)atexit(&Fuzz_PrintSummary);",
        ),
    ),
    "W-4 保存を、いつもその場で終える": (
        "ecu_b",
        "NVM_BUSY",
        (
            FUZZ_START,
            "    world->saveDelay[index] = delay;\n",
            "    world->saveDelay[index] = delay * 0U;\n",
        ),
    ),
    # 見ない決まり（F-7）が先に破れた入力は捨て、次の入力で F-3 を見つける
    "W-5 余分な記録を並べたあと、保存した範囲の外のカウンターで送る": (
        "ecu_a",
        "F-3",
        (
            TX,
            "        next.counter = LastUsed[messageIndex] + 1U;\n",
            "        static int sent;\n"
            '        for (int i = 0; (i < 32) && (sent < 3); i++) { Dem_Report("EXTRA", "EXTRA"); }\n'
            "        next.counter = LastUsed[messageIndex] + 1U + ((sent < 3) ? 0U : COUNTER_RESERVE);\n"
            "        sent++;\n",
        ),
    ),
}

# 生成器が悪い C を出す・生成した C の検査を外す。GEN_TESTS が落ちれば OK
GEN_MUTANTS: dict[str, Change] = {
    "範囲の上限が 0 のとき、上限を確かめない": (NAMES, 'if "max" in ends:', 'if ends.get("max"):'),
    "SWR-003 呼ぶ回数を、周期でなく tick で割って作る": (NAMES, '// r["period_ms"])', "// 10)"),
    "else を出さない": (
        RTE,
        "    else\n    {\n        /* 新しいものはない。*value は変えない */\n    }\n",
        "",
    ),
    "else の理由を書かない": (RTE, "        /* 型の決まりにない値。送らない */\n", ""),
    "振り分けの default に、理由を書かずに return する": (
        RTE,
        "            /* 入力でない番号 */\n            break;\n",
        "            return result;\n",
    ),
    "字下げを崩す": (BSW_CFG, "     .canId = ", "  .canId = "),
    "1件を長い1行で出す": (BSW_CFG, "U,\n     .", "U, .", 8),
    "番号をじかに書く": (
        RTE,
        "WriteIo({{ p.io_macro }}, value, valid)",
        "WriteIo({{ p.io_index }}U, value, valid)",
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
    "tick_ms の上限を、待つ上限の半分にする": (MODEL, "HOLD_LIMIT_MS // 3", "HOLD_LIMIT_MS // 2"),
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
        """$(find bsw ecu_a ecu_b tests "$CMAKE_DIR/generated" -path""",
        "$(find bsw ecu_a ecu_b tests -path",
    ),
    "C の決まりの検査から、テストの C を外す": (
        CHECK,
        """$(find bsw ecu_a ecu_b tests "$CMAKE_DIR/generated" -path""",
        """$(find bsw ecu_a ecu_b "$CMAKE_DIR/generated" -path""",
    ),
    "整形の検査から、生成した C を外す": (CHECK, "find build/cmake/generated -name", "find bsw -name"),
}

# 部品の脆弱性の検査を弱める。tests/ci が落ちれば OK。番号は docs/test-plans/DTE-16.md の A-1〜A-9。
# A-10 は、FreeRTOS も調べていること。A-11 は、部品の新しい版の知らせ（tools/new_versions.py）が、
# 調べられなかったことを隠さないこと（docs/test-plans/DTE-43.md）
AUDIT_MUTANTS: dict[str, tuple[str, str, str]] = {
    "A-4 調べられなくても緑にする": (AUDIT, "        return 2\n", "        return 0\n"),
    "A-4 知らない形の答えを0件とみなす": (
        AUDIT,
        'or not set(answer) <= {"vulns", "next_page_token"}',
        "",
    ),
    "A-4 1ページ目だけを読む": (AUDIT, "        if not token:\n", "        if True:\n"),
    "A-4 イメージの部品が0個でも進む": (AUDIT_IMAGE, "if packages == 0:", "if False:"),
    "A-4 赤を握りつぶす": (AUDIT_YML, "run: uv audit --locked", "run: uv audit --locked || TRUE"),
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
        "cancel-in-progress: TRUE",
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
    "A-11 失敗を隠す": (VERSIONS_YML, "tools/new_versions.py\n", "tools/new_versions.py || TRUE\n"),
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
    "if (next < Os_Tasks[i].periodTicks)",
    "if ((next + 1U) < Os_Tasks[i].periodTicks)",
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
        (
            (
                OS_FREERTOS,
                "if (Bsw_Ecu.taskCount <= OS_MAX_TASKS)",
                "if (Bsw_Ecu.taskCount <= (OS_MAX_TASKS + 1U))",
            ),
        ),
    ),
    "FreeRTOS 時計の合図で中断された書き出しを続けない": (
        "freertos",
        "落ちた",
        ((OS_FREERTOS, "flags = (uint32_t)SA_RESTART;", "flags = 0U;"),),
    ),
    "FreeRTOS 周期を1つずらす": ("freertos", "落ちた", (SHIFTED_PERIOD,)),
    "自作 処理の数の上限を見ない": (
        "own",
        "落ちた",
        (
            (
                OS_OWN,
                "if (Bsw_Ecu.taskCount <= OS_MAX_TASKS)",
                "if (Bsw_Ecu.taskCount <= (OS_MAX_TASKS + 1U))",
            ),
        ),
    ),
    "自作 周期を1つずらす": ("own", "落ちた", (SHIFTED_PERIOD,)),
}
