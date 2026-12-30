# 通っていない行と分岐の仕分け

カバレッジ（テストが通った行と分岐の割合）で、どのテストも通っていない所の表。

- 場所と数は、CI の実行の画面に「通っていない行と分岐」として出る。ここにない所が新しくできると「未仕分け」と出る
- CI は落とさず、割合の下限も決めない。割合を線にすると、結果を見ないテストで数だけを上げられるため
- **未仕分けが出たら、テストを足すか、ここに理由を書く**
- ファジングで通った所は数えない。通っただけで、結果を1つずつ見たテストではないため

「通らなくてよい」は、確かめていないこととして残る。理由は次のどれか：起こすのに差し替えの仕組みが要る、ほかの守りが先に断る（二重の守り）、守りに関わらない。

| ファイル | 関数 | 行の文 | 通っていないもの | 仕分け | 理由 |
| --- | --- | --- | --- | --- | --- |
| bsw/challenge/Challenge.c | Challenge_Request | `if (payload != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/challenge/Challenge.c | Challenge_OnChallenge | `expected = (challenge != NULL) && request->pending && request->arrived;` | 分岐 1/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/challenge/Challenge.c | Challenge_OnStart | `if (payload != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/challenge/Challenge.c | Challenge_OnStart | `bits = BYTE_MASK; /* 中身がない。断る */` | 行 | 通らなくてよい | 同上 |
| bsw/challenge/Challenge.c | Challenge_GetValid | `valid = (challenge != NULL) && issued->valid && within;` | 分岐 1/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/crypto/Crypto.c | Begin | `usable = (aes != NULL) && (key != NULL);` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/crypto/Crypto.c | Begin | `if (usable == true)` | 分岐 1/2 | 通らなくてよい | 1つ上の確かめが、いつも成り立つため。結果を変数に受けてから分ける書き方（C の決まり38）で、分かれ道が2つに分かれて数えられる |
| bsw/crypto/Crypto.c | Begin | `if (error == 0)` | 分岐 1/2 | 通らなくてよい | wolfSSL の準備の失敗（メモリー不足など）。起こすには、wolfSSL を差し替える仕組みが要る。失敗したら、暗号化も復号もせずに断る |
| bsw/crypto/Crypto.c | Begin | `if (ready == false)` | 分岐 1/2 | 通らなくてよい | 鍵の長さは 16 バイトに決まっているので、鍵の設定は失敗しない。失敗したら、暗号化も復号もせずに断る |
| bsw/crypto/Crypto.c | Begin | `End(aes); /* 鍵の一部が入っていることがある */` | 行 | 通らなくてよい | 同上 |
| bsw/crypto/Crypto.c | End | `if (aes != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/crypto/Crypto.c | Crypto_Encrypt | `if (key != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/crypto/Crypto.c | Crypto_Encrypt | `if (ready == true)` | 分岐 1/2 | 通らなくてよい | wolfSSL の準備の失敗（メモリー不足など）。起こすには、wolfSSL を差し替える仕組みが要る。失敗したら、暗号化も復号もせずに断る |
| bsw/crypto/Crypto.c | Crypto_Encrypt | `if (error == 0)` | 分岐 1/2 | 通らなくてよい | 暗号化の計算の失敗と、準備の失敗。起こすには、wolfSSL を差し替える仕組みが要る。失敗したら、暗号化も復号もせずに断る |
| bsw/crypto/Crypto.c | Crypto_Random | `if (output != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/crypto/Crypto.c | Crypto_Random | `if (error == 0)` | 分岐 1/2 | 通らなくてよい | OS の乱数を読めないか、乱数を作れないとき。起こすには、wolfSSL を差し替える仕組みが要る。乱数を作れないと問いを出さないことは、`test_challenge.c` で確かめている |
| bsw/crypto/Crypto.c | Crypto_Random | `if (error == 0)` | 分岐 1/2 | 通らなくてよい | OS の乱数を読めないか、乱数を作れないとき。起こすには、wolfSSL を差し替える仕組みが要る。乱数を作れないと問いを出さないことは、`test_challenge.c` で確かめている |
| bsw/csm/Csm.c | LoadKey | `else if (SlotCount < BSW_MAX_MESSAGES)` | 分岐 1/2 | 通らなくてよい | 鍵の数は、メッセージの数を超えない。表の大きさはメッセージの上限と同じ。二重の守り |
| bsw/csm/Csm.c | LoadKey | `result = E_NOT_OK; /* 起きない。鍵の数は、メッセージの数を超えない */` | 行 | 通らなくてよい | 同上 |
| bsw/csm/Csm.c | Csm_AeadDecrypt | `usable = (key != NULL) && (output != NULL);` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/csm/Csm.c | Csm_RandomGenerate | `if (output != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/csm/Csm.c | Csm_KeyUpdate | `isTarget = (value != NULL) && (Slots[i].id == keyId);` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/csm/Csm.c | Csm_IsKeyEqual | `usable = (key != NULL) && (value != NULL);` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/keym/KeyM.c | IsPayloadValid | `if (payload != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/keym/KeyM.c | CheckLater | `isFirst = same && (check == E_OK) && (first != NULL) && (second != NULL);` | 分岐 2/8 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/keym/KeyM.c | KeyM_Init | `usable = (first != NULL) && (second != NULL);` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/keym/KeyM.c | KeyM_Init | `if (usable == false)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/keym/KeyM.c | KeyM_Init | `check = E_NOT_OK; /* 番号を書く所がない */` | 行 | 通らなくてよい | 同上 |
| bsw/keym/KeyM.c | Replace | `if (newKey != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/keym/KeyM.c | KeyM_OnUpdate | `if (payload != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/os/Os.c | Os_AdvanceTick | `if (Tick < UINT32_MAX)` | 分岐 1/2 | 通らなくてよい | 10 ms の周期で約497日動かし続けたときだけ通る。時計が一周したあとの動きは、時計を偽の関数にした単体テストで見る |
| bsw/os/Os.c | Os_AdvanceTick | `Tick = 0U;` | 行 | 通らなくてよい | 同上 |
| bsw/os/OsOwn.c | Os_Start | `usable = (body != NULL) && (Bsw_Ecu.taskCount <= OS_MAX_TASKS);` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/CanIf.c | Close | `if (Socket >= 0)` | 分岐 1/2 | 通らなくてよい | ソケットを作れないとき（OS の資源の不足）だけ通る。作れなかったことの扱いは、口がないとき（通っている）と同じ |
| bsw/platform/CanIf.c | Attach | `ok = (enabled == 0) && (found == 0);` | 分岐 1/4 | 通らなくてよい | CAN FD を使えないとき。Linux の設定で決まり、起こすには差し替えの仕組みが要る。失敗したら、口がないとき（通っている）と同じく起動しない |
| bsw/platform/CanIf.c | Open | `if (Socket >= 0)` | 分岐 1/2 | 通らなくてよい | ソケットを作れないとき（OS の資源の不足）。扱いは、口がないとき（通っている）と同じ |
| bsw/platform/CanIf.c | CanIf_Init | `if (interfaceName != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/CanIf.c | HandleReadError | `isNew = (!empty) && (!Failed);` | 分岐 1/4 | 通らなくてよい | 読めない誤りが、間を空けずに2回続いたとき。仮想 CAN では、止まったことは1回だけ伝わり、口が消えたときは閉じるので、続かない。記録が1回だけであることは `test_reports_and_recovers_when_can_goes_down` で確かめている |
| bsw/platform/CanIf.c | CanIf_Transmit | `ok = (data != NULL) && (length <= CANFD_MAX_DLEN);` | 分岐 2/4 | 通らなくてよい | 長さは SecPdu が決め、上限は 64 バイト。生成器の上限と二重の守り。ほかに、NULL の確かめの分も通っていない（呼ぶ側は、いつも値を渡す） |
| bsw/platform/CanIf.c | CanIf_Transmit | `if (ok == true)` | 分岐 1/2 | 通らなくてよい | 1つ上の確かめが、いつも成り立つため。結果を変数に受けてから分ける書き方（C の決まり38）で、分かれ道が2つに分かれて数えられる |
| bsw/platform/CanIf.c | ReadFrame | `isFd = (size == (ssize_t)CANFD_MTU) && (frame.len <= CANFD_MAX_DLEN);` | 分岐 1/4 | 通らなくてよい | カーネルが 64 バイトを超える長さを断るので、届かない。配列の外を読まないための二重の守り |
| bsw/platform/CanIf.c | ReadFrame | `empty = (size == 0) \|\| (errno == EAGAIN) \|\| (errno == EINTR);` | 分岐 2/6 | 通らなくてよい | CAN のソケットは、長さ 0 の読み取りを返さない。返したときに無限に読まないための守り。割り込みで戻ったとき（`EINTR`）も、届いていないときと同じ扱い |
| bsw/platform/EcuM_Output.c | IoHwAb_Write | `if (ioIndex < Bsw_Ecu.ioCount)` | 分岐 1/2 | 通らなくてよい | 番号は生成した RTE が書き、同じ設定から数も作る。二重の守り |
| bsw/platform/EcuM_Output.c | Dem_Report | `ready = (event != NULL) && (source != NULL);` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM_Output.c | Dem_Report | `if (ready == true)` | 分岐 1/2 | 通らなくてよい | 1つ上の確かめが、いつも成り立つため。結果を変数に受けてから分ける書き方（C の決まり38）で、分かれ道が2つに分かれて数えられる |
| bsw/platform/EcuM_Standard.c | EcuMStandard_Fill | `isClosed = ok && (state < 0);` | 分岐 1/4 | 通らなくてよい | `/dev/null` を開けないとき。起こすには差し替えの仕組みが要る。起きたら、CAN の口が標準入力になりうる状態で動かさず、起動しない |
| bsw/platform/EcuM.c | PrepareStandard | `if (ready == false)` | 分岐 1/2 | 通らなくてよい | `/dev/null` を開けないとき。起こすには差し替えの仕組みが要る。起きたら、CAN の口が標準入力になりうる状態で動かさず、起動しない |
| bsw/platform/EcuM.c | PrepareStandard | `(void)fprintf(stderr, "%s: 閉じた標準入出力を埋められない\n", Bsw_Ecu.name); /* 直せるのは PC の側 */` | 行 | 通らなくてよい | 同上 |
| bsw/platform/EcuM.c | PrepareHiding | `if (ready == false)` | 分岐 1/2 | 通らなくてよい | 異常終了の記録を止める設定（`prctl`）が失敗したとき。決まった値を渡すので、Linux では失敗しない。起こすには差し替えの仕組みが要る。起きたら、鍵を読まず、起動しない |
| bsw/platform/EcuM.c | PrepareHiding | `(void)fprintf(stderr, "%s: 異常終了の記録を止められない\n", Bsw_Ecu.name); /* 直せるのは PC の側 */` | 行 | 通らなくてよい | 同上 |
| bsw/platform/EcuM.c | PrepareStored | `if (ready == true)` | 分岐 1/2 | 通らなくてよい | 上の `PrepareHiding` が失敗したときだけ通る。後ろの `if` は、鍵の失敗で通っている |
| bsw/platform/EcuM.c | PrepareConsole | `if (ready == true)` | 分岐 1/2 | 通らなくてよい | 上の `PrepareStandard` が失敗したときだけ通る |
| bsw/platform/EcuM.c | PrepareOutput | `if (ready == false)` | 分岐 1/2 | 通らなくてよい | `EcuMOutput_Init` が失敗したとき。開いているパイプの設定の読み書きは、Linux では失敗しない。起こすには差し替えの仕組みが要る。起きたら、待たされて施錠が遅れる状態で動かさず、起動しない |
| bsw/platform/EcuM.c | PrepareOutput | `(void)fprintf(stderr, "%s: 標準出力を、待たされない設定にできない\n", Bsw_Ecu.name);` | 行 | 通らなくてよい | 同上 |
| bsw/platform/EcuM.c | Prepare | `if (ready == true)` | 分岐 1/2 | 通らなくてよい | 上の `PrepareOutput` が失敗したときだけ通る。後ろの2つの `if` は、鍵や CAN の口の失敗で通っている |
| bsw/platform/EcuM_Output.c | FitLength | `if (length < LINE_LENGTH)` | 分岐 1/2 | 通らなくてよい | `snprintf` の失敗か、128 文字以上の行。名前は設定で決まり、今の行はどれも収まる。途中で切れた行を書かないための二重の守り |
| bsw/platform/EcuM_Output.c | EcuMOutput_Init | `isPipe = (error == 0) && S_ISFIFO(output.st_mode);` | 分岐 1/4 | 通らなくてよい | 標準出力を閉じたまま起動したとき。あとで開いた口が同じ番号になり、そこへ行を書きうる。閉じたままの起動は、あとの課題で直す |
| bsw/platform/EcuM_Output.c | StopWaiting | `if (ok == true)` | 分岐 1/2 | 通らなくてよい | 開いているパイプの設定の読み書きは、Linux では失敗しない。起こすには差し替えの仕組みが要る。起きたら、待たされて施錠が遅れる状態で動かさず、起動しない |
| bsw/platform/EcuM_Output.c | EcuMOutput_Init | `if (ready == true)` | 分岐 1/2 | 通らなくてよい | 同上 |
| bsw/platform/EcuM.c | WaitForInput | `arrived = (count > 0) && (input.revents != 0);` | 分岐 1/4 | 通らなくてよい | `ppoll` が「届いた」と返すとき、`revents` は必ず 0 でない。二重の守り |
| bsw/platform/EcuM.c | AdvanceDeadline | `if (Deadline <= latest)` | 分岐 1/2 | 通らなくてよい | PC を起動してから約584年たったときだけ通る。足し算の上限の確かめ（C の決まり31） |
| bsw/platform/EcuM.c | PrepareCan | `if (interfaceName == NULL)` | 分岐 1/2 | 通らなくてよい | 環境変数がないときの名前（`vcan0`）を選ぶだけ。人が手で動かすときに使う。試験は、テストごとに別の口を作るので使わない |
| bsw/platform/EcuM.c | PrepareCan | `interfaceName = "vcan0";` | 行 | 通らなくてよい | 同上 |
| bsw/platform/EcuM.c | PrepareSaving | `if (ready == false)` | 分岐 1/2 | 通らなくてよい | 裏の保存を始められないとき。Linux の資源の不足だけで起き、起こすには差し替えの仕組みが要る。起きたら `NvM_Start` が失敗を返し、起動しない |
| bsw/platform/EcuM.c | PrepareSaving | `(void)fprintf(stderr, "%s: 保存の処理を始められない\n", Bsw_Ecu.name); /* 直せるのは PC の側 */` | 行 | 通らなくてよい | 同上 |
| bsw/platform/EcuM.c | IsManual | `manual = (argv != NULL) && (argv[0] != NULL) && (argv[OPTION_AT] != NULL);` | 分岐 2/6 | 通らなくてよい | `argv` や、プログラムの名前がないとき。Linux では、どちらも必ずある。二重の守り |
| bsw/platform/EcuM.c | IsManual | `manual = (difference == 0) && (argv[OPTION_AT + 1U] == NULL);` | 分岐 2/4 | 通らなくてよい | 知らない引数・余分な引数を付けたとき。本当の時計で動くだけで、守りは変わらない |
| bsw/platform/EcuM.c | EcuM_Run | `if (argv != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM.c | StartOs | `if (result != E_OK)` | 分岐 1/2 | 通らなくてよい | OS を始められないとき（処理が8個を超える）。今の ECU は1〜3個で、起こせない。`Os_Start` が動かさずに断ることは、`test_os_limit.c` が見ている |
| bsw/platform/EcuM.c | StartOs | `(void)fprintf(stderr, "%s: OS を始められない\n", Bsw_Ecu.name);` | 行 | 通らなくてよい | 上の `Os_Start` の行と同じ |
| bsw/platform/EcuM_Input.c | ParseNumber | `ok = (text != NULL) && (value != NULL);` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM_Input.c | ParseNumber | `if (ok == true)` | 分岐 1/2 | 通らなくてよい | 1つ上の確かめが、いつも成り立つため。結果を変数に受けてから分ける書き方（C の決まり38）で、分かれ道が2つに分かれて数えられる |
| bsw/platform/EcuM_Input.c | ParseTicks | `ok = (text != NULL) && (count != NULL);` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM_Input.c | ParseTicks | `if (ok == true)` | 分岐 1/2 | 通らなくてよい | 1つ上の確かめが、いつも成り立つため。結果を変数に受けてから分ける書き方（C の決まり38）で、分かれ道が2つに分かれて数えられる |
| bsw/platform/EcuM_Input.c | ParseIoValue | `if (text != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM_Input.c | SetNamedIo | `if (name != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM_Input.c | SetIo | `if (name != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM_Input.c | HandleCommand | `if (line != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM_Input.c | HandleLine | `if (line != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM_Input.c | EcuMInput_Read | `Running = (size < 0) && (errno == EINTR); /* 0 は、入力が閉じた */` | 分岐 3/4 | 通らなくてよい | 標準入力の読み取りの失敗と、割り込み。入力が閉じたとき（通っている）と同じく終わるか、読み直すだけ |
| bsw/platform/NvM.c | FindJob | `canAdd = (found == NULL) && (!Background);` | 分岐 1/4 | 通らなくてよい | 番号の頼みごとは、起動のときの読み取りで全部作る。数はメッセージの上限と同じで、足りなくならない。二重の守り |
| bsw/platform/NvM.c | FindJob | `else if (JobCount < BSW_MAX_MESSAGES)` | 分岐 1/2 | 通らなくてよい | 番号の頼みごとは、起動のときの読み取りで全部作る。数はメッセージの上限と同じで、足りなくならない。二重の守り |
| bsw/platform/NvM.c | NvM_ReadCounter | `usable = (job != NULL) && (value != NULL);` | 分岐 2/4 | 通らなくてよい | 頼みごとを作れないとき。番号の頼みごとは、起動のときの読み取りで全部作る。数はメッセージの上限と同じで、足りなくならない。二重の守り。ほかに、NULL の確かめの分も通っていない（呼ぶ側は、いつも値を渡す） |
| bsw/platform/NvM.c | NvM_ReadCounter | `if (usable == true)` | 分岐 1/2 | 通らなくてよい | 1つ上の確かめが、いつも成り立つため。結果を変数に受けてから分ける書き方（C の決まり38）で、分かれ道が2つに分かれて数えられる |
| bsw/platform/NvM.c | SetStatus | `if (job == NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM.c | Save | `both = ok && job->both;` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM.c | Work | `isAsked = (woke == 0) && (status == NVM_BUSY);` | 分岐 1/4 | 通らなくてよい | 待つ関数の失敗。裏の処理は合図（シグナル）を受けないので、割り込まれて戻ることはない。戻っても、待ち直すだけ |
| bsw/platform/NvM.c | Work | `stop = stopping && (status != NVM_BUSY);` | 分岐 1/4 | 通らなくてよい | 保存が終わった直後の短い間に、次の頼みごとと、止める合図が重なったとき。狙って起こせない。起きても、もう1回保存してから止まる |
| bsw/platform/NvM.c | StartSave | `if (job == NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM.c | StartSave | `if (posted != 0)` | 分岐 1/2 | 通らなくてよい | 起こす合図の失敗。合図がたまりすぎたときだけで、保存中は次を頼まないので、たまらない。起きたら「失敗」とし、フレームを渡さない |
| bsw/platform/NvM.c | StartSave | `atomic_store(&job->status, NVM_FAILED);` | 行 | 通らなくてよい | 同上 |
| bsw/platform/NvM.c | NvM_RequestCounter | `if (job != NULL)` | 分岐 1/2 | 通らなくてよい | 番号の頼みごとは、起動のときの読み取りで全部作る。数はメッセージの上限と同じで、足りなくならない。二重の守り |
| bsw/platform/NvM.c | NvM_GetStatus | `if (job != NULL)` | 分岐 1/2 | 通らなくてよい | 番号の頼みごとは、起動のときの読み取りで全部作る。数はメッセージの上限と同じで、足りなくならない。二重の守り |
| bsw/platform/NvM.c | StartWorker | `if (result == 0)` | 分岐 1/2 | 通らなくてよい | 合図かスレッドを作れないとき。Linux の資源の不足だけで起き、起こすには差し替えの仕組みが要る。起きたら `NvM_Start` が失敗を返し、起動しない |
| bsw/platform/NvM.c | StartWorkers | `if (ok == true)` | 分岐 1/2 | 通らなくてよい | 合図かスレッドを作れないとき。Linux の資源の不足だけで起き、起こすには差し替えの仕組みが要る。起きたら `NvM_Start` が失敗を返し、起動しない |
| bsw/platform/NvM.c | StartWorkers | `if (ok == false)` | 分岐 1/2 | 通らなくてよい | 合図かスレッドを作れないとき。Linux の資源の不足だけで起き、起こすには差し替えの仕組みが要る。起きたら `NvM_Start` が失敗を返し、起動しない |
| bsw/platform/NvM.c | StartWorkers | `else if (WorkerCount < BSW_MAX_MESSAGES)` | 分岐 1/2 | 通らなくてよい | スレッドの数の上限は、メッセージの上限と同じ。二重の守り |
| bsw/platform/NvM.c | NvM_Start | `ok = (filled == 0) && (masked == 0);` | 分岐 2/4 | 通らなくてよい | 決まった値だけを渡すので、失敗しない。起きたら、起動しない |
| bsw/platform/NvM.c | NvM_Start | `if (ok == true)` | 分岐 1/2 | 通らなくてよい | 合図かスレッドを作れないとき。Linux の資源の不足だけで起き、起こすには差し替えの仕組みが要る。起きたら `NvM_Start` が失敗を返し、起動しない |
| bsw/platform/NvM.c | NvM_Start | `ok = ok && (masked == 0);` | 分岐 2/4 | 通らなくてよい | 合図かスレッドを作れないとき。Linux の資源の不足だけで起き、起こすには差し替えの仕組みが要る。起きたら `NvM_Start` が失敗を返し、起動しない |
| bsw/platform/NvM.c | NvM_Start | `if (ok == true)` | 分岐 1/2 | 通らなくてよい | 合図かスレッドを作れないとき。Linux の資源の不足だけで起き、起こすには差し替えの仕組みが要る。起きたら `NvM_Start` が失敗を返し、起動しない |
| bsw/platform/NvM_File.c | NvMFile_MakePath | `ok = (path != NULL) && (suffix != NULL) && (directory != NULL);` | 分岐 2/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_File.c | NvMFile_MakePath | `ok = (written > 0) && ((size_t)written < NVM_PATH_LENGTH);` | 分岐 1/4 | 通らなくてよい | `snprintf` が負の数を返すのは、書式の誤りのときだけ。名前が長すぎるとき（通っている）と同じく失敗にする |
| bsw/platform/NvM_File.c | NvMFile_CheckFolder | `if (variable != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_File.c | NvMFile_CheckFolder | `if (directory != NULL)` | 分岐 1/2 | 通らなくてよい | 先に `NvMFile_MakePath` が同じ環境変数を見て断るので、ここでは起きない。二重の守り |
| bsw/platform/NvM_File.c | ReadAll | `if (data != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_File.c | NvMFile_ReadExact | `ok = (path != NULL) && (data != NULL);` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_File.c | NvMFile_ReadExact | `if (ok == true)` | 分岐 1/2 | 通らなくてよい | 1つ上の確かめが、いつも成り立つため。結果を変数に受けてから分ける書き方（C の決まり38）で、分かれ道が2つに分かれて数えられる |
| bsw/platform/NvM_File.c | IsRegular | `regular = (error == 0) && S_ISREG(status.st_mode);` | 分岐 1/4 | 通らなくてよい | 開いたファイルの種類を調べられないとき。開いている番号では失敗しない。失敗したら、ふつうのファイルでないとき（通っている）と同じく開かない |
| bsw/platform/NvM_File.c | OpenRegular | `ok = (path != NULL) && (file != NULL);` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_File.c | OpenRegular | `if (ok == true)` | 分岐 1/2 | 通らなくてよい | 1つ上の確かめが、いつも成り立つため。結果を変数に受けてから分ける書き方（C の決まり38）で、分かれ道が2つに分かれて数えられる |
| bsw/platform/NvM_File.c | NvMFile_Overwrite | `ok = (path != NULL) && (part.data != NULL);` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_File.c | NvMFile_Overwrite | `if (ok == true)` | 分岐 1/2 | 通らなくてよい | 1つ上の確かめが、いつも成り立つため。結果を変数に受けてから分ける書き方（C の決まり38）で、分かれ道が2つに分かれて数えられる |
| bsw/platform/NvM_File.c | RemoveLeftover | `if (path != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_File.c | WriteAll | `ok = (path != NULL) && (record != NULL);` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_File.c | WriteAll | `if (ok == true)` | 分岐 1/2 | 通らなくてよい | 1つ上の確かめが、いつも成り立つため。結果を変数に受けてから分ける書き方（C の決まり38）で、分かれ道が2つに分かれて数えられる |
| bsw/platform/NvM_File.c | Rename | `ok = (from != NULL) && (to != NULL) && (variable != NULL);` | 分岐 3/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_File.c | Rename | `if (ok == true)` | 分岐 1/2 | 通らなくてよい | 1つ上の確かめが、いつも成り立つため。結果を変数に受けてから分ける書き方（C の決まり38）で、分かれ道が2つに分かれて数えられる |
| bsw/platform/NvM_File.c | NvMFile_Replace | `ok = ok && isMade && (record != NULL);` | 分岐 2/6 | 通らなくてよい | 2つの名前（`.bin` と `.new`）は同じ長さなので、片方だけが長すぎることはない。ほかに、NULL の確かめの分も通っていない（呼ぶ側は、いつも値を渡す） |
| bsw/platform/NvM_Key.c | NvM_ReadKey | `ok = (key != NULL) && (result == E_OK) && (wrong == 0U);` | 分岐 1/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Key.c | NvM_WriteKey | `if (key != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Slot.c | MakeRecord | `if (record != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Slot.c | ReadRecord | `ok = (record != NULL) && (value != NULL);` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Slot.c | ReadRecord | `if (ok == true)` | 分岐 1/2 | 通らなくてよい | 1つ上の確かめが、いつも成り立つため。結果を変数に受けてから分ける書き方（C の決まり38）で、分かれ道が2つに分かれて数えられる |
| bsw/platform/NvM_Slot.c | PickNewest | `ready = (content != NULL) && (slot != NULL) && (value != NULL);` | 分岐 3/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Slot.c | PickNewest | `if (ready == true)` | 分岐 1/2 | 通らなくてよい | 1つ上の確かめが、いつも成り立つため。結果を変数に受けてから分ける書き方（C の決まり38）で、分かれ道が2つに分かれて数えられる |
| bsw/platform/NvM_Slot.c | NvMSlot_Read | `ok = (slot != NULL) && (value != NULL);` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Slot.c | NvMSlot_Read | `if (ok == true)` | 分岐 1/2 | 通らなくてよい | 1つ上の確かめが、いつも成り立つため。結果を変数に受けてから分ける書き方（C の決まり38）で、分かれ道が2つに分かれて数えられる |
| bsw/platform/NvM_Slot.c | NvMSlot_Write | `if (slot != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_Slot.c | NvMSlot_Write | `if (ok == true)` | 分岐 1/2 | 通らなくてよい | 保存する前に、同じ名前で読んでいる。名前を作れなければ、起動のときに止まる。二重の守り |
| bsw/secpdu/SecPdu.c | SecPdu_Transmit | `usable = (payload != NULL) && (messageIndex < Bsw_Ecu.messageCount);` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu.c | SecPdu_Send | `usable = Initialized && (payload != NULL) && (messageIndex < Bsw_Ecu.messageCount);` | 分岐 1/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu.c | Authenticate | `if (data != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu.c | VerifyAndDeliver | `else if (data != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu.c | Accept | `if (data != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu.c | SecPdu_RxIndication | `usable = Initialized && (data != NULL);` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Bind.c | SecPdu_Bind | `if (out != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Bind.c | SecPdu_PutBigEndian | `if (out != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Bind.c | SecPdu_Wipe | `if (data != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Held.c | Deliver | `if (payload == NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Held.c | SecPduHeld_Add | `if (payload == NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Held.c | Deliver | `result = E_NOT_OK;` | 行 | 通らなくてよい | 同上 |
| bsw/secpdu/SecPdu_Held.c | Discard | `if (reason != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Held.c | Discard | `Dem_Report("UNKNOWN", message->name); /* 起きない。呼ぶ側は、いつも理由を渡す */` | 行 | 通らなくてよい | 同上 |
| bsw/secpdu/SecPdu_Held.c | Enqueue | `if (HeldCount < BSW_MAX_MESSAGES)` | 分岐 1/2 | 通らなくてよい | 待つフレームはメッセージごとに1つまでで、列の大きさはメッセージの上限と同じ。二重の守り |
| bsw/secpdu/SecPdu_Parse.c | GetCounter | `if (data != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Parse.c | SecPdu_Parse | `if (result == NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Tx.c | SendFrame | `if (payload != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Tx.c | Protect | `if (payload != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Tx.c | SecPduTx_Send | `if (payload != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| build/coverage/generated/ecu_a/Rte.c | Rte_Receive_KeyReceiver_KeyInput | `if (value == NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| build/coverage/generated/ecu_a/Rte.c | Rte_Receive_KeyReceiver_KeyInput | `result = E_NOT_OK;` | 行 | 通らなくてよい | 同上 |
| build/coverage/generated/ecu_a/Rte.c | Rte_Read_SpeedSender_SpeedInput | `if (value != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| build/coverage/generated/ecu_a/Rte.c | Rte_OnMessageLost | `void Rte_OnMessageLost(uint8_t messageIndex)` | 行 | 通らなくてよい | `ecu_a` には、SWC へ渡す受信のメッセージがないので、呼ばれない。`ecu_b` の側は `SWR042_lost_message_becomes_unknown` で確かめている |
| build/coverage/generated/ecu_a/Rte.c | Rte_OnMessageLost | `}` | 行 | 通らなくてよい | 同上 |
| build/coverage/generated/ecu_b/Rte.c | Rte_Read_SmartUnlock_DoorInput | `if (value != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| ecu_a/main.c | main | `if (argv != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| ecu_b/main.c | main | `if (argv != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| ecu_b/swc/SmartUnlock.c | Wait | `if (ElapsedTicks < SMARTUNLOCK_STEP_RELOCK_TIMEOUT_COUNT)` | 分岐 1/2 | 通らなくてよい | 10秒たった周期で待つのをやめるので、上限を超えて数えることはない。足し算の上限の確かめ（C の決まり31） |
