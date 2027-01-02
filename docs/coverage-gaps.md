# 通っていない行と分岐の仕分け

カバレッジ（テストが通った行と分岐の割合）で、どのテストも通っていない所の表。

- 場所と数は、CI の実行の画面に「通っていない行と分岐」として出る。ここにない所が新しくできると「未仕分け」と出て、**1件でもあれば CI が落ちる**。落ちたときの一覧は、そのステップのログで見る
- 割合では落とさず、下限も決めない。割合を線にすると、結果を見ないテストで数だけを上げられるため
- **未仕分けが出たら、テストを足すか、ここに理由を書く**
- ファジングで通った所は数えない。通っただけで、結果を1つずつ見たテストではないため

「通らなくてよい」は、確かめていないこととして残る。理由は次のどれか：起こすのに差し替えの仕組みが要る、ほかの守りが先に断る（二重の守り）、守りに関わらない。

| ファイル | 関数 | 行の文 | 通っていないもの | 仕分け | 理由 |
| --- | --- | --- | --- | --- | --- |
| bsw/challenge/Challenge.c | Challenge_Request | `if (payload != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/challenge/Challenge.c | Challenge_OnChallenge | `if ((challenge != NULL) && (request->pending == TRUE) && (request->arrived == TRUE))` | 分岐 1/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/challenge/Challenge.c | Challenge_OnStart | `if (payload != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/challenge/Challenge.c | Challenge_OnStart | `bits = BYTE_MASK; /* 中身がない。断る */` | 行 | 通らなくてよい | 同上 |
| bsw/challenge/Challenge.c | Challenge_GetValid | `if ((challenge != NULL) && (issued->valid == TRUE) && (within == TRUE))` | 分岐 1/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/crypto/Crypto.c | Begin | `if (key != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/crypto/Crypto.c | Begin | `if (result == E_OK)` | 分岐 1/2 | 通らなくてよい | wolfSSL の準備の失敗（メモリー不足など）。起こすには、wolfSSL を差し替える仕組みが要る。失敗したら、暗号化も復号もせずに断る |
| bsw/crypto/Crypto.c | Begin | `if (result != E_OK)` | 分岐 1/2 | 通らなくてよい | 鍵の長さは 16 バイトに決まっているので、鍵の設定は失敗しない。失敗したら、暗号化も復号もせずに断る |
| bsw/crypto/Crypto.c | Begin | `End(); /* 鍵の一部が入っていることがある */` | 行 | 通らなくてよい | 同上 |
| bsw/crypto/Crypto.c | Crypto_Encrypt | `if (key != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/crypto/Crypto.c | Crypto_Encrypt | `if (result == E_OK)` | 分岐 1/2 | 通らなくてよい | wolfSSL の準備の失敗（メモリー不足など）。起こすには、wolfSSL を差し替える仕組みが要る。失敗したら、暗号化も復号もせずに断る |
| bsw/crypto/Crypto.c | Crypto_Random | `if (output != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/crypto/Crypto.c | Crypto_Random | `if (result == E_OK)` | 分岐 1/2 | 通らなくてよい | OS の乱数を読めないとき。起こすには、wolfSSL を差し替える仕組みが要る。乱数を作れないと問いを出さないことは、`test_challenge.c` で確かめている |
| bsw/csm/Csm.c | LoadKey | `else if (SlotCount < BSW_MAX_MESSAGES)` | 分岐 1/2 | 通らなくてよい | 鍵の数は、メッセージの数を超えない。表の大きさはメッセージの上限と同じ。二重の守り |
| bsw/csm/Csm.c | LoadKey | `result = E_NOT_OK; /* 起きない。鍵の数は、メッセージの数を超えない */` | 行 | 通らなくてよい | 同上 |
| bsw/csm/Csm.c | Csm_AeadDecrypt | `if ((key != NULL) && (output != NULL))` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/csm/Csm.c | Csm_RandomGenerate | `if (output != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/csm/Csm.c | Csm_KeyUpdate | `if ((value != NULL) && (Slots[i].id == keyId))` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/csm/Csm.c | Csm_IsKeyEqual | `if ((key != NULL) && (value != NULL))` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/keym/KeyM.c | IsKeyInUse | `if (newKey == NULL) /* 値がなければ、使ってよいと言えない */` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/keym/KeyM.c | IsKeyInUse | `inUse = TRUE;` | 行 | 通らなくてよい | 同上 |
| bsw/keym/KeyM.c | IsPayloadValid | `if (payload != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/keym/KeyM.c | CheckLater | `if ((same == TRUE) && (check == E_OK) && (first != NULL) && (second != NULL))` | 分岐 2/8 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/keym/KeyM.c | KeyM_Init | `if ((first != NULL) && (second != NULL))` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/keym/KeyM.c | KeyM_Init | `check = E_NOT_OK; /* 番号を書く所がない */` | 行 | 通らなくてよい | 同上 |
| bsw/keym/KeyM.c | Replace | `if (newKey != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/keym/KeyM.c | KeyM_OnUpdate | `if (payload != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/os/Os.c | Os_AdvanceTick | `if (Tick < UINT32_MAX)` | 分岐 1/2 | 通らなくてよい | 10 ms の周期で約497日動かし続けたときだけ通る。時計が一周したあとの動きは、時計を偽の関数にした単体テストで見る |
| bsw/os/Os.c | Os_AdvanceTick | `Tick = 0U;` | 行 | 通らなくてよい | 同上 |
| bsw/platform/CanIf.c | Close | `if (Socket >= FIRST_FILE)` | 分岐 1/2 | 通らなくてよい | 開いている口だけを閉じる確かめ。通っていないのは、ソケットを作れないとき（OS の資源の不足）。扱いは、口がないとき（通っている）と同じ |
| bsw/platform/CanIf.c | JoinBus | `if (error == POSIX_OK)` | 分岐 1/2 | 通らなくてよい | CAN の番号を調べたすぐあとに、つなげないとき（間に口が消えた）。狙って起こせない。失敗したら、口がないとき（通っている）と同じく閉じて、次の周期に開き直す |
| bsw/platform/CanIf.c | JoinBus | `ok = FALSE;` | 行 | 通らなくてよい | 同上 |
| bsw/platform/CanIf.c | Attach | `if ((enabled == POSIX_OK) && (found == POSIX_OK))` | 分岐 1/4 | 通らなくてよい | CAN FD を使えないとき。Linux の設定で決まり、起こすには差し替えの仕組みが要る。失敗したら、口がないとき（通っている）と同じく起動しない |
| bsw/platform/CanIf.c | Open | `if (Socket >= FIRST_FILE)` | 分岐 1/2 | 通らなくてよい | ソケットを作れないとき（OS の資源の不足）。扱いは、口がないとき（通っている）と同じ |
| bsw/platform/CanIf.c | Open | `ok = FALSE;` | 行 | 通らなくてよい | 同上 |
| bsw/platform/CanIf.c | CanIf_Init | `if (interfaceName != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/CanIf.c | RecordFailure | `if (Failed == FALSE)` | 分岐 1/2 | 通らなくてよい | 読めない誤りが、間を空けずに2回続いたとき。仮想 CAN では、止まったことは1回だけ伝わり、口が消えたときは閉じるので、続かない。記録は1回だけにする |
| bsw/platform/CanIf.c | HandleReadError | `if ((error == EAGAIN) \|\| (error == EINTR))` | 分岐 1/4 | 通らなくてよい | 割り込みで戻ったとき（`EINTR`）。待たない読み方なので、狙って起こせない。届いていないとき（通っている）と同じ扱い |
| bsw/platform/CanIf.c | CanIf_Transmit | `if ((data != NULL) && (length <= longest))` | 分岐 2/4 | 通らなくてよい | 長さは SecPdu が決め、上限は 64 バイト。生成器の上限と二重の守り。ほかに、NULL の確かめの分も通っていない（呼ぶ側は、いつも値を渡す） |
| bsw/platform/CanIf.c | Deliver | `if ((frame != NULL) && (length == CANFD_MTU) && (frame->len <= CANFD_MAX_DLEN))` | 分岐 2/6 | 通らなくてよい | カーネルが 64 バイトを超える長さを断るので、届かない。配列の外を読まないための二重の守り。ほかに、NULL の確かめの分も通っていない（呼ぶ側は、いつも値を渡す） |
| bsw/platform/CanIf.c | ReadFrame | `else if (size == NO_BYTES)` | 分岐 1/2 | 通らなくてよい | CAN のソケットは、長さ 0 の読み取りを返さない。返したときに無限に読まないための守り |
| bsw/platform/CanIf.c | ReadFrame | `Failed = FALSE; /* 届いていないだけ */` | 行 | 通らなくてよい | 同上 |
| bsw/platform/EcuM.c | WaitForInput | `if ((count > NO_EVENT) && (input.revents != NO_EVENT))` | 分岐 1/4 | 通らなくてよい | `ppoll` が「届いた」と返すとき、`revents` は必ず 0 でない。二重の守り |
| bsw/platform/EcuM.c | AdvanceDeadline | `if (Deadline <= latest)` | 分岐 1/2 | 通らなくてよい | PC を起動してから約584年たったときだけ通る。足し算の上限の確かめ（C の決まり31） |
| bsw/platform/EcuM.c | CountDeadlines | `if (count < SKIP_LIMIT_MS)` | 分岐 1/2 | 通らなくてよい | 1周期が 1 ms より短いときだけ通る。設定の周期は 1 ms 以上なので、起きない。足し算の上限の確かめ（C の決まり31） |
| bsw/platform/EcuM.c | IsManual | `if ((argv != NULL) && (argv[PROGRAM_AT] != NULL))` | 分岐 2/4 | 通らなくてよい | `argv` や、プログラムの名前がないとき。Linux では、どちらも必ずある。二重の守り |
| bsw/platform/EcuM.c | IsManual | `if ((difference == SAME_TEXT) && (rest == NULL))` | 分岐 1/4 | 通らなくてよい | `--manual` のあとに余分な引数を付けたとき。本当の時計で動くだけで、守りは変わらない |
| bsw/platform/EcuM.c | StartOs | `if (result != E_OK)` | 分岐 1/2 | 通らなくてよい | OS を始められないとき（処理が8個を超える）。今の ECU は1〜3個で、起こせない。`Os_Start` が動かさずに断ることは、`test_os_limit.c` が見ている |
| bsw/platform/EcuM.c | StartOs | `EcuMPrepare_Complain(NO_OS);` | 行 | 通らなくてよい | OS を始められないとき。自作の OS では起きない。FreeRTOS の版では、タスクのメモリーを先に取ってあるので起きない。起きたら、理由を出して終わる |
| bsw/platform/EcuM.c | EcuM_Run | `if (argv != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM_Input.c | ParseNumber | `if ((text != NULL) && (value != NULL))` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM_Input.c | ParseTicks | `if ((text != NULL) && (count != NULL))` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM_Input.c | ParseIoValue | `if (text != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM_Input.c | FindIo | `if (name != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM_Input.c | SetIo | `else if (name != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。名前がなければ、先に「知らない入力」で断るので、ここでは起きない。二重の守り |
| bsw/platform/EcuM_Input.c | HandleTick | `if (text != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM_Input.c | HandleCommand | `if (text != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM_Input.c | HandleLine | `if (text != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM_Input.c | EcuMInput_Read | `else if ((size == NO_BYTES) \|\| (error != EINTR))` | 分岐 3/4 | 通らなくてよい | 標準入力の読み取りの失敗と、割り込み。入力が閉じたとき（通っている）と同じく終わるか、読み直すだけ |
| bsw/platform/EcuM_Memory.c | SetVisibility | `if (error == POSIX_OK)` | 分岐 1/2 | 通らなくてよい | 異常終了の記録を止める設定（`prctl`）が失敗したとき。決まった値を渡すので、Linux では失敗しない。起こすには差し替えの仕組みが要る。起きたら、鍵を読まず、起動しない |
| bsw/platform/EcuM_Memory.c | SetVisibility | `ok = FALSE;` | 行 | 通らなくてよい | 同上 |
| bsw/platform/EcuM_Output.c | FitLength | `if (length < LINE_LENGTH)` | 分岐 1/2 | 通らなくてよい | `snprintf` の失敗か、128 文字以上の行。名前は設定で決まり、今の行はどれも収まる。途中で切れた行を書かないための二重の守り |
| bsw/platform/EcuM_Output.c | StopWaiting | `if (current != POSIX_FAILED)` | 分岐 1/2 | 通らなくてよい | 開いているパイプの設定の読み書きは、Linux では失敗しない。起こすには差し替えの仕組みが要る。起きたら、待たされて施錠が遅れる状態で動かさず、起動しない |
| bsw/platform/EcuM_Output.c | StopWaiting | `if (error != POSIX_FAILED)` | 分岐 1/2 | 通らなくてよい | 開いているパイプの設定の読み書きは、Linux では失敗しない。起こすには差し替えの仕組みが要る。起きたら、待たされて施錠が遅れる状態で動かさず、起動しない |
| bsw/platform/EcuM_Output.c | EcuMOutput_Init | `if ((error == POSIX_OK) && (kind == pipeKind))` | 分岐 1/4 | 通らなくてよい | 標準出力の種類を調べられないとき。閉じていても、先に `/dev/null` で埋めるので起きない。二重の守り |
| bsw/platform/EcuM_Output.c | EcuMOutput_Init | `if (ready == TRUE)` | 分岐 1/2 | 通らなくてよい | 同上 |
| bsw/platform/EcuM_Output.c | IoHwAb_Write | `if (ioIndex < Bsw_Ecu.ioCount)` | 分岐 1/2 | 通らなくてよい | 番号は生成した RTE が書き、同じ設定から数も作る。二重の守り |
| bsw/platform/EcuM_Output.c | Dem_Report | `if ((ready == TRUE) && (event != NULL) && (source != NULL))` | 分岐 2/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM_Prepare.c | EcuMPrepare_Complain | `if (reason != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM_Prepare.c | PrepareCan | `if (interfaceName == NULL)` | 分岐 1/2 | 通らなくてよい | 環境変数がないときの名前（`vcan0`）を選ぶだけ。人が手で動かすときに使う。試験は、テストごとに別の口を作るので使わない |
| bsw/platform/EcuM_Prepare.c | PrepareCan | `interfaceName = DEFAULT_CAN;` | 行 | 通らなくてよい | 同上 |
| bsw/platform/EcuM_Prepare.c | PrepareStandard | `if (ready == FALSE)` | 分岐 1/2 | 通らなくてよい | `/dev/null` を開けないとき。起こすには差し替えの仕組みが要る。起きたら、CAN の口が標準入力になりうる状態で動かさず、起動しない |
| bsw/platform/EcuM_Prepare.c | PrepareStandard | `EcuMPrepare_Complain(NO_STANDARD); /* 直せるのは PC の側 */` | 行 | 通らなくてよい | 同上 |
| bsw/platform/EcuM_Prepare.c | PrepareOutput | `if (result == E_OK)` | 分岐 1/2 | 通らなくてよい | `EcuMOutput_Init` が失敗したとき。開いているパイプの設定の読み書きは、Linux では失敗しない。起こすには差し替えの仕組みが要る。起きたら、待たされて施錠が遅れる状態で動かさず、起動しない |
| bsw/platform/EcuM_Prepare.c | PrepareOutput | `ready = FALSE;` | 行 | 通らなくてよい | 同上 |
| bsw/platform/EcuM_Prepare.c | PrepareOutput | `EcuMPrepare_Complain(NO_OUTPUT);` | 行 | 通らなくてよい | 同上 |
| bsw/platform/EcuM_Prepare.c | PrepareConsole | `if (ready == TRUE)` | 分岐 1/2 | 通らなくてよい | 上の `PrepareStandard` が失敗したときだけ通る |
| bsw/platform/EcuM_Prepare.c | EcuMPrepare_All | `if (ready == TRUE)` | 分岐 1/2 | 通らなくてよい | 標準入出力の準備が失敗したときだけ通る。後ろの準備は、鍵や CAN の口の失敗で、両方の側を通っている |
| bsw/platform/EcuM_Standard.c | EcuMStandard_Fill | `if ((ok == TRUE) && (state == POSIX_FAILED))` | 分岐 1/4 | 通らなくてよい | 1つ前の番号を埋められず、次の番号も閉じているとき。`/dev/null` を開けないとき。起こすには差し替えの仕組みが要る。起きたら、CAN の口が標準入力になりうる状態で動かさず、起動しない |
| bsw/platform/EcuM_Standard.c | EcuMStandard_Fill | `if (opened != number)` | 分岐 1/2 | 通らなくてよい | `/dev/null` を開けないとき。起こすには差し替えの仕組みが要る。起きたら、CAN の口が標準入力になりうる状態で動かさず、起動しない |
| bsw/platform/EcuM_Standard.c | EcuMStandard_Fill | `ok = FALSE;` | 行 | 通らなくてよい | 同上 |
| bsw/platform/EcuM_Stored.c | PrepareHiding | `if (ready == FALSE)` | 分岐 1/2 | 通らなくてよい | 異常終了の記録を止める設定（`prctl`）が失敗したとき。決まった値を渡すので、Linux では失敗しない。起こすには差し替えの仕組みが要る。起きたら、鍵を読まず、起動しない |
| bsw/platform/EcuM_Stored.c | PrepareHiding | `EcuMPrepare_Complain(NO_HIDING); /* 直せるのは PC の側 */` | 行 | 通らなくてよい | 上の `EcuM_Memory.c` の設定が失敗したときだけ通る |
| bsw/platform/EcuM_Stored.c | EcuMStored_Read | `if (ready == TRUE)` | 分岐 1/2 | 通らなくてよい | 上の `PrepareHiding` が失敗したときだけ通る。後ろの `if` は、鍵の失敗で通っている |
| bsw/platform/NvM.c | NvM_ReadCounter | `if ((job != NULL) && (value != NULL))` | 分岐 2/4 | 通らなくてよい | 頼みごとを作れないとき。番号の頼みごとは、起動のときに全部作る。数はメッセージの上限と同じで、足りなくならない。二重の守り。ほかに、NULL の確かめの分も通っていない（呼ぶ側は、いつも値を渡す） |
| bsw/platform/NvM.c | Lose | `if (job != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM.c | CheckReply | `if ((job != NULL) && (reply.blockId == job->request.blockId) && (reply.value == job->request.value) &&` | 分岐 1/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM.c | Look | `if ((job != NULL) && (job->status == NVM_BUSY))` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM.c | WaitInPlace | `if ((WaitsInPlace == FALSE) \|\| (job == NULL) \|\| (job->status != NVM_BUSY))` | 分岐 1/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM.c | CheckQuiet | `if (job != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM.c | Ask | `if (job != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM.c | Ask | `if (size == (ssize_t)NVM_REQUEST_LENGTH)` | 分岐 1/2 | 通らなくてよい | 頼みごとを送れないとき。頼む前に口が空で開いていることを確かめ、送る量も少ないので、間の短い時間に相手が終わったときだけ起きる。狙って起こせない。起きたら「失敗」とし、フレームを渡さない |
| bsw/platform/NvM.c | Ask | `job->status = NVM_FAILED; /* 1回で全部送る口なので、途中まで届くことはない */` | 行 | 通らなくてよい | 頼みごとを送れないとき。頼む前に口が空で開いていることを確かめ、送る量も少ないので、間の短い時間に相手が終わったときだけ起きる。狙って起こせない。起きたら「失敗」とし、フレームを渡さない |
| bsw/platform/NvM.c | NvM_RequestCounter | `if ((job != NULL) && (job->status != NVM_BUSY) && (job->isLost == FALSE))` | 分岐 1/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM.c | NvM_GetStatus | `if (job != NULL)` | 分岐 1/2 | 通らなくてよい | 番号の頼みごとは、起動のときの読み取りで全部作る。数はメッセージの上限と同じで、足りなくならない。二重の守り |
| bsw/platform/NvM.c | NvM_Start | `if (Bsw_Ecu.messageCount <= BSW_MAX_MESSAGES)` | 分岐 1/2 | 通らなくてよい | メッセージの数は、生成器が上限（`BSW_MAX_MESSAGES`）までにする。二重の守り |
| bsw/platform/NvM.c | NvM_Start | `ok = FALSE; /* 置く所が足りない */` | 行 | 通らなくてよい | 同上 |
| bsw/platform/NvM.c | EndJob | `if (job != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_File.c | IsRegular | `if ((error == POSIX_OK) && (kind == plainKind))` | 分岐 1/4 | 通らなくてよい | 開いたファイルの種類を調べられないとき。開いている番号では失敗しない。失敗したら、ふつうのファイルでないとき（通っている）と同じく開かない |
| bsw/platform/NvM_File.c | OpenRegular | `if (path != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_File.c | ReadAll | `if (data != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_File.c | NvMFile_ReadExact | `if ((path != NULL) && (data != NULL))` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_File.c | NvMFile_Overwrite | `if ((path != NULL) && (part.data != NULL))` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_File.c | RemoveLeftover | `if (path != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_File.c | WriteNew | `if ((path != NULL) && (record != NULL))` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_File.c | WriteAll | `if ((path != NULL) && (record != NULL))` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_File.c | Rename | `if ((from != NULL) && (to != NULL) && (variable != NULL))` | 分岐 3/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_File.c | NvMFile_Replace | `if ((ok == TRUE) && (record != NULL))` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Key.c | IsIntact | `if (record != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Key.c | IsIntact | `wrong = BYTE_MASK; /* 起きない。NvM_ReadKey は、いつも記録を渡す */` | 行 | 通らなくてよい | 同上 |
| bsw/platform/NvM_Key.c | NvM_ReadKey | `if ((key != NULL) && (result == E_OK) && (ok == TRUE))` | 分岐 1/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Key.c | NvM_WriteKey | `if (key != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Lock.c | MakePath | `if ((path != NULL) && (folder != NULL))` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Lock.c | MakePath | `if ((written > NO_BYTES) && (length < NVM_PATH_LENGTH))` | 分岐 1/4 | 通らなくてよい | `snprintf` が負の数を返すのは、書式の誤りのときだけ。名前が長すぎるとき（通っている）と同じく失敗にする |
| bsw/platform/NvM_Lock.c | IsPlainFile | `if ((error == POSIX_OK) && (kind == plainKind))` | 分岐 1/4 | 通らなくてよい | 開いたファイルの種類を調べられないとき。開いている番号では失敗しない。失敗したら、ふつうのファイルでないとき（通っている）と同じく、起動しない |
| bsw/platform/NvM_Lock.c | OpenLock | `if (path != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Lock.c | TryLock | `if (mustWait != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Lock.c | TryLock | `else if ((error == EWOULDBLOCK) \|\| (error == EINTR))` | 分岐 3/4 | 通らなくてよい | ほかが使っているとき（通っている）のほかの失敗と、合図での中断。狙って起こせない。中断なら試し直し、ほかの失敗なら起動しない |
| bsw/platform/NvM_Lock.c | TakeLock | `if (path != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Message.c | PutNumber | `if (bytes != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Message.c | GetNumber | `if (bytes != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Message.c | NvMMessage_PackRequest | `if (bytes != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Message.c | NvMMessage_PackReply | `if (bytes != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Message.c | NvMMessage_UnpackRequest | `if ((request != NULL) && (bytes != NULL) && (length == NVM_REQUEST_LENGTH))` | 分岐 2/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Message.c | NvMMessage_UnpackReply | `if ((reply != NULL) && (bytes != NULL) && (length == NVM_REPLY_LENGTH))` | 分岐 2/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Place.c | NvMPlace_MakePath | `if ((path != NULL) && (suffix != NULL) && (directory != NULL))` | 分岐 2/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Place.c | NvMPlace_MakePath | `if ((written > NO_BYTES) && ((size_t)written < NVM_PATH_LENGTH))` | 分岐 1/4 | 通らなくてよい | `snprintf` が負の数を返すのは、書式の誤りのときだけ。名前が長すぎるとき（通っている）と同じく失敗にする |
| bsw/platform/NvM_Place.c | NvMPlace_CheckFolder | `if (variable != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Place.c | NvMPlace_CheckFolder | `if (directory != NULL)` | 分岐 1/2 | 通らなくてよい | 先に `NvMPlace_MakePath` が同じ環境変数を見て断るので、ここでは起きない。二重の守り |
| bsw/platform/NvM_Process.c | CloseStandard | `static uint8_t CloseStandard(void)` | 行 | 通らなくてよい | 保存のプロセスの中だけで動く。終わるときに `_exit` を使うので、通った数が書き出されず、通っていても数えられない。`test_save_process.py` と、守りを外す確かめ（`tests/mutation/`）で見ている |
| bsw/platform/NvM_Process.c | CloseStandard | `input = dup2(Nothing, STDIN_FILENO);` | 行 | 通らなくてよい | 保存のプロセスの中だけで動く。終わるときに `_exit` を使うので、通った数が書き出されず、通っていても数えられない。`test_save_process.py` と、守りを外す確かめ（`tests/mutation/`）で見ている |
| bsw/platform/NvM_Process.c | CloseStandard | `output = dup2(Nothing, STDOUT_FILENO);` | 行 | 通らなくてよい | 保存のプロセスの中だけで動く。終わるときに `_exit` を使うので、通った数が書き出されず、通っていても数えられない。`test_save_process.py` と、守りを外す確かめ（`tests/mutation/`）で見ている |
| bsw/platform/NvM_Process.c | CloseStandard | `if ((input == STDIN_FILENO) && (output == STDOUT_FILENO))` | 行 | 通らなくてよい | 保存のプロセスの中だけで動く。終わるときに `_exit` を使うので、通った数が書き出されず、通っていても数えられない。`test_save_process.py` と、守りを外す確かめ（`tests/mutation/mutants.py`）で見ている |
| bsw/platform/NvM_Process.c | CloseStandard | `ok = TRUE;` | 行 | 通らなくてよい | 保存のプロセスの中だけで動く。終わるときに `_exit` を使うので、通った数が書き出されず、通っていても数えられない。`test_save_process.py` と、守りを外す確かめ（`tests/mutation/mutants.py`）で見ている |
| bsw/platform/NvM_Process.c | CloseStandard | `ok = FALSE;` | 行 | 通らなくてよい | 標準入力・標準出力を `/dev/null` に替えられないとき。保存のプロセスの中だけで動く。終わるときに `_exit` を使うので、通った数が書き出されず、通っていても数えられない。`test_save_process.py` と、守りを外す確かめ（`tests/mutation/mutants.py`）で見ている |
| bsw/platform/NvM_Process.c | CloseStandard | `(void)close(Nothing); /* 読み書きしない */` | 行 | 通らなくてよい | 保存のプロセスの中だけで動く。終わるときに `_exit` を使うので、通った数が書き出されず、通っていても数えられない。`test_save_process.py` と、守りを外す確かめ（`tests/mutation/`）で見ている |
| bsw/platform/NvM_Process.c | CloseStandard | `return ok;` | 行 | 通らなくてよい | 保存のプロセスの中だけで動く。終わるときに `_exit` を使うので、通った数が書き出されず、通っていても数えられない。`test_save_process.py` と、守りを外す確かめ（`tests/mutation/`）で見ている |
| bsw/platform/NvM_Process.c | CloseOthers | `static void CloseOthers(void)` | 行 | 通らなくてよい | 保存のプロセスの中だけで動く。終わるときに `_exit` を使うので、通った数が書き出されず、通っていても数えられない。`test_save_process.py` と、守りを外す確かめ（`tests/mutation/`）で見ている |
| bsw/platform/NvM_Process.c | CloseOthers | `for (i = 0U; i < WorkerCount; i++)` | 行 | 通らなくてよい | 保存のプロセスの中だけで動く。終わるときに `_exit` を使うので、通った数が書き出されず、通っていても数えられない。`test_save_process.py` と、守りを外す確かめ（`tests/mutation/`）で見ている |
| bsw/platform/NvM_Process.c | CloseOthers | `(void)close(Workers[i].port.file); /* 写しを手放すだけ。失敗しても、続けられることはない */` | 行 | 通らなくてよい | 保存のプロセスの中だけで動く。終わるときに `_exit` を使うので、通った数が書き出されず、通っていても数えられない。`test_save_process.py` と、守りを外す確かめ（`tests/mutation/`）で見ている |
| bsw/platform/NvM_Process.c | CloseOthers | `}` | 行 | 通らなくてよい | 保存のプロセスの中だけで動く。終わるときに `_exit` を使うので、通った数が書き出されず、通っていても数えられない。`test_save_process.py` と、守りを外す確かめ（`tests/mutation/`）で見ている |
| bsw/platform/NvM_Process.c | RunWorker | `static void RunWorker(NvM_Port port, uint16_t blockId)` | 行 | 通らなくてよい | 保存のプロセスの中だけで動く。終わるときに `_exit` を使うので、通った数が書き出されず、通っていても数えられない。`test_save_process.py` と、守りを外す確かめ（`tests/mutation/`）で見ている |
| bsw/platform/NvM_Process.c | RunWorker | `CloseOthers();` | 行 | 通らなくてよい | 保存のプロセスの中だけで動く。終わるときに `_exit` を使うので、通った数が書き出されず、通っていても数えられない。`test_save_process.py` と、守りを外す確かめ（`tests/mutation/`）で見ている |
| bsw/platform/NvM_Process.c | RunWorker | `ready = CloseStandard();` | 行 | 通らなくてよい | 保存のプロセスの中だけで動く。終わるときに `_exit` を使うので、通った数が書き出されず、通っていても数えられない。`test_save_process.py` と、守りを外す確かめ（`tests/mutation/`）で見ている |
| bsw/platform/NvM_Process.c | RunWorker | `if (ready == TRUE)` | 行 | 通らなくてよい | 保存のプロセスの中だけで動く。終わるときに `_exit` を使うので、通った数が書き出されず、通っていても数えられない。`test_save_process.py` と、守りを外す確かめ（`tests/mutation/`）で見ている |
| bsw/platform/NvM_Process.c | RunWorker | `NvMWorker_Serve(port, blockId);` | 行 | 通らなくてよい | 保存のプロセスの中だけで動く。終わるときに `_exit` を使うので、通った数が書き出されず、通っていても数えられない。`test_save_process.py` と、守りを外す確かめ（`tests/mutation/`）で見ている |
| bsw/platform/NvM_Process.c | RunWorker | `_exit(NORMAL_END);` | 行 | 通らなくてよい | 保存のプロセスの中だけで動く。終わるときに `_exit` を使うので、通った数が書き出されず、通っていても数えられない。`test_save_process.py` と、守りを外す確かめ（`tests/mutation/mutants.py`）で見ている |
| bsw/platform/NvM_Process.c | Forget | `if (ends != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Process.c | Remember | `if (WorkerCount < BSW_MAX_MESSAGES)` | 分岐 1/2 | 通らなくてよい | 保存のプロセスの数の上限は、メッセージの上限と同じ。二重の守り |
| bsw/platform/NvM_Process.c | Split | `if (ends != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Process.c | Split | `if (saver.process == NEW_PROCESS)` | 分岐 1/2 | 通らなくてよい | 保存のプロセスの中だけで動く。終わるときに `_exit` を使うので、通った数が書き出されず、通っていても数えられない。`test_save_process.py` と、守りを外す確かめ（`tests/mutation/mutants.py`）で見ている |
| bsw/platform/NvM_Process.c | Split | `(void)close(ends[ASK_END]); /* 頼む側の口。持ったままだと、ECU が止まっても終わりが届かない */` | 行 | 通らなくてよい | 保存のプロセスの中だけで動く。終わるときに `_exit` を使うので、通った数が書き出されず、通っていても数えられない。`test_save_process.py` と、守りを外す確かめ（`tests/mutation/mutants.py`）で見ている |
| bsw/platform/NvM_Process.c | Split | `saver.port.file = ends[SAVE_END];` | 行 | 通らなくてよい | 保存のプロセスの中だけで動く。終わるときに `_exit` を使うので、通った数が書き出されず、通っていても数えられない。`test_save_process.py` と、守りを外す確かめ（`tests/mutation/mutants.py`）で見ている |
| bsw/platform/NvM_Process.c | Split | `RunWorker(saver.port, blockId);` | 行 | 通らなくてよい | 保存のプロセスの中だけで動く。終わるときに `_exit` を使うので、通った数が書き出されず、通っていても数えられない。`test_save_process.py` と、守りを外す確かめ（`tests/mutation/`）で見ている |
| bsw/platform/NvM_Process.c | SplitWithPort | `if ((port != NULL) && (WorkerCount < BSW_MAX_MESSAGES))` | 分岐 2/4 | 通らなくてよい | 保存のプロセスの数の上限は、メッセージの上限と同じ。二重の守り。ほかに、NULL の確かめの分も通っていない（呼ぶ側は、いつも値を渡す） |
| bsw/platform/NvM_Process.c | NvMProcess_Start | `if (port != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Reply.c | NvMReply_Read | `if ((reply != NULL) && (size > NO_BYTES))` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Slot.c | MakeRecord | `if (record != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Slot.c | ReadRecord | `if ((record != NULL) && (value != NULL))` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Slot.c | ReadRecord | `ok = FALSE; /* 読むものがない */` | 行 | 通らなくてよい | 同上 |
| bsw/platform/NvM_Slot.c | TakeNewer | `if ((record != NULL) && (value != NULL))` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Slot.c | PickNewest | `if ((slots != NULL) && (slot != NULL) && (value != NULL))` | 分岐 3/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Slot.c | NvMSlot_Read | `if ((slot != NULL) && (value != NULL))` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Slot.c | NvMSlot_Read | `ok = FALSE; /* 読む場所がない */` | 行 | 通らなくてよい | 同上 |
| bsw/platform/NvM_Slot.c | NvMSlot_Write | `if (slot != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Slot.c | NvMSlot_Write | `if (ok == TRUE)` | 分岐 1/2 | 通らなくてよい | 保存する前に、同じ名前で読んでいる。名前を作れなければ、起動のときに止まる。二重の守り |
| bsw/platform/NvM_Worker.c | TakeRequest | `if ((request != NULL) && (size > NO_BYTES))` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Worker.c | TakeRequest | `else if ((size < NO_BYTES) && (error == EINTR))` | 分岐 3/4 | 通らなくてよい | 保存のプロセスが、待つ間に合図（シグナル）で中断されたとき。狙った瞬間に起こす仕組みがない。起きたら、待ち直すだけ |
| bsw/platform/NvM_Worker.c | TakeRequest | `step = SERVE_AGAIN;` | 行 | 通らなくてよい | 保存のプロセスが、待つ間に合図（シグナル）で中断されたとき。狙った瞬間に起こす仕組みがない。起きたら、待ち直すだけ |
| bsw/secpdu/SecPdu.c | SecPdu_Transmit | `if ((payload != NULL) && (messageIndex < Bsw_Ecu.messageCount))` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu.c | SecPdu_Send | `if ((Initialized == TRUE) && (payload != NULL) && (messageIndex < Bsw_Ecu.messageCount))` | 分岐 1/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu.c | ReadChallenge | `if (challenge != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu.c | ReadChallenge | `ready = FALSE;` | 行 | 通らなくてよい | 同上 |
| bsw/secpdu/SecPdu.c | Authenticate | `if (data != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu.c | VerifyAndDeliver | `else if (data != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu.c | Accept | `if (data != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu.c | SecPdu_RxIndication | `if ((Initialized == TRUE) && (data != NULL))` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Bind.c | SecPdu_PutBigEndian | `if (out != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Bind.c | SecPdu_Wipe | `if (data != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Bind.c | SecPdu_Bind | `if (out != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Held.c | SecPduHeld_Add | `if (payload == NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Parse.c | GetCounter | `if (data != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Parse.c | SecPdu_Parse | `if (result == NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Queue.c | SecPduQueue_Add | `if (Count < BSW_MAX_MESSAGES)` | 分岐 1/2 | 通らなくてよい | 待つフレームはメッセージごとに1つまでで、列の大きさはメッセージの上限と同じ。二重の守り |
| bsw/secpdu/SecPdu_Route.c | SecPduRoute_Deliver | `if (payload == NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Route.c | SecPduRoute_Deliver | `result = E_NOT_OK;` | 行 | 通らなくてよい | 同上 |
| bsw/secpdu/SecPdu_Tx.c | SendFrame | `if (payload != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Tx.c | Protect | `if (payload != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Tx.c | SecPduTx_Send | `if (payload != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| build/coverage/generated/ecu_a/Rte.c | Rte_Receive_KeyReceiver_KeyInput | `if (value == NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| build/coverage/generated/ecu_a/Rte.c | Rte_Receive_KeyReceiver_KeyInput | `result = E_NOT_OK;` | 行 | 通らなくてよい | 同上 |
| build/coverage/generated/ecu_a/Rte.c | Rte_Read_SpeedSender_SpeedInput | `if (value != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| build/coverage/generated/ecu_a/Rte.c | Rte_OnMessageLost | `void Rte_OnMessageLost(uint8_t messageIndex)` | 行 | 通らなくてよい | `ecu_a` には、SWC へ渡す受信のメッセージがないので、呼ばれない。`ecu_b` の側は `SWR042_lost_message_becomes_unknown` で確かめている |
| build/coverage/generated/ecu_a/Rte.c | Rte_OnMessageLost | `}` | 行 | 通らなくてよい | 同上 |
| build/coverage/generated/ecu_a/Rte.c | Rte_OnMessageArrived | `void Rte_OnMessageArrived(uint8_t messageIndex)` | 行 | 通らなくてよい | `ecu_a` には、SWC へ渡す受信のメッセージがないので、呼ばれない。`ecu_b` の側は `SWR051_arrival_does_not_refresh_value` で確かめている |
| build/coverage/generated/ecu_a/Rte.c | Rte_OnMessageArrived | `}` | 行 | 通らなくてよい | 同上 |
| build/coverage/generated/ecu_b/Bsw_Cfg.c | Os_CallTask | `switch (index)` | 分岐 1/2 | 通らなくてよい | 知らない番号のとき。番号は OS の層が、同じ設定から作った数までで数えるので、起きない。何も動かさないことは、ecu_a の同じ形の関数を使う `test_call_task.c` で確かめている |
| build/coverage/generated/ecu_b/Bsw_Cfg.c | Os_CallTask | `default:` | 行 | 通らなくてよい | 同上 |
| build/coverage/generated/ecu_b/Bsw_Cfg.c | Os_CallTask | `break;` | 行 | 通らなくてよい | 同上 |
| build/coverage/generated/ecu_b/Rte.c | Rte_Read_SmartUnlock_LockInput | `if (value != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| build/coverage/generated/ecu_b/Rte.c | Rte_Read_SmartUnlock_DoorInput | `if (value != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| ecu_a/main.c | main | `if (argv != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| ecu_b/main.c | main | `if (argv != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| ecu_b/swc/LockCheck.c | Try | `if (Tries < SMARTUNLOCK_LOCK_TRIES)` | 分岐 1/2 | 通らなくてよい | 呼ぶ側が、上限より小さいことを確かめてから呼ぶ。足し算の上限の確かめ（C の決まり31） |
| ecu_b/swc/LockCheck.c | Advance | `if (CheckTicks < SMARTUNLOCK_STEP_LOCK_CHECK_COUNT)` | 分岐 1/2 | 通らなくてよい | 300 ms の周期で 0 に戻すか、確かめを終えるので、上限を超えて数えることはない。足し算の上限の確かめ（C の決まり31） |
| ecu_b/swc/SmartUnlock.c | Wait | `if (ElapsedTicks < SMARTUNLOCK_STEP_RELOCK_TIMEOUT_COUNT)` | 分岐 1/2 | 通らなくてよい | 10秒たった周期で待つのをやめるので、上限を超えて数えることはない。足し算の上限の確かめ（C の決まり31） |
