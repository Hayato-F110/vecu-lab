# 通っていない行と分岐の仕分け

カバレッジ（テストが通った行と分岐の割合）で、どのテストも通っていない所の表（DTE-36）。

- 場所と数は、CI の実行の画面に「通っていない行と分岐」として出る。ここにない所が新しくできると「未仕分け」と出る
- CI は落とさず、割合の下限も決めない（オーナーの決定、2026-12-23）。割合を線にすると、結果を見ないテストで数だけを上げられるため
- **未仕分けが出たら、テストを足すか、ここに理由を書く**
- ファジングで通った所は数えない。通っただけで、結果を1つずつ見たテストではないため

「通らなくてよい」は、確かめていないこととして残る。理由は次のどれか：起こすのに差し替えの仕組みが要る、ほかの守りが先に断る（二重の守り）、守りに関わらない。

| ファイル | 関数 | 行の文 | 通っていないもの | 仕分け | 理由 |
| --- | --- | --- | --- | --- | --- |
| bsw/challenge/Challenge.c | Challenge_Request | `if (payload != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/challenge/Challenge.c | Challenge_OnChallenge | `if ((challenge != NULL) && request->pending && request->arrived)` | 分岐 1/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/challenge/Challenge.c | Challenge_OnStart | `for (i = 0U; (i < CHALLENGE_LENGTH) && (payload != NULL); i++)` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/challenge/Challenge.c | Challenge_OnStart | `if ((payload == NULL) \|\| (bits != 0U))` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/challenge/Challenge.c | Challenge_GetValid | `valid = (challenge != NULL) && issued->valid && IsWithinTime(commandIndex, issued->startTick);` | 分岐 1/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/crypto/Crypto.c | Begin | `if ((aes != NULL) && (key != NULL) && (wc_AesInit(aes, NULL, INVALID_DEVID) == 0))` | 分岐 3/6 | 通らなくてよい | wolfSSL の準備の失敗（メモリー不足など）。起こすには、wolfSSL を差し替える仕組みが要る。失敗したら断る側は、`SWR010_does_not_send_when_encryption_fails` と `test_challenge.c`（乱数の失敗）で確かめている。ほかに、NULL の確かめの分も通っていない（呼ぶ側は、いつも値を渡す） |
| bsw/crypto/Crypto.c | Begin | `if (!ready)` | 分岐 1/2 | 通らなくてよい | 鍵の長さは 16 バイトに決まっているので、鍵の設定は失敗しない。失敗したら、暗号化も復号もせずに断る |
| bsw/crypto/Crypto.c | Begin | `wc_AesFree(aes);` | 行 | 通らなくてよい | 同上 |
| bsw/crypto/Crypto.c | Begin | `explicit_bzero(aes, sizeof(*aes)); /* 鍵の一部が入っていることがある */` | 行 | 通らなくてよい | 同上 |
| bsw/crypto/Crypto.c | Crypto_Encrypt | `if ((key != NULL) && Begin(&aes, key))` | 分岐 2/4 | 通らなくてよい | 準備の失敗。上と同じ理由で起こせない。暗号化の計算の失敗（次の `wc_AesGcmEncrypt`）も起こせていないが、分岐としては数えられない。ほかに、NULL の確かめの分も通っていない（呼ぶ側は、いつも値を渡す） |
| bsw/crypto/Crypto.c | Crypto_Decrypt | `if ((key != NULL) && (output != NULL) && Begin(&aes, key))` | 分岐 3/6 | 通らなくてよい | 暗号化の側と同じで、起こせない。起きても、戻り値は初めに決めた `E_NOT_OK` のままで、認証の失敗と同じく断る。ほかに、NULL の確かめの分も通っていない（呼ぶ側は、いつも値を渡す） |
| bsw/crypto/Crypto.c | Crypto_Random | `if ((output != NULL) && (wc_InitRng(&rng) == 0))` | 分岐 2/4 | 通らなくてよい | OS の乱数を読めないとき。上と同じ。乱数を作れないと問いを出さないことは、`test_challenge.c` で確かめている。ほかに、NULL の確かめの分も通っていない（呼ぶ側は、いつも値を渡す） |
| bsw/crypto/Crypto.c | Crypto_Random | `if (wc_RNG_GenerateBlock(&rng, output, length) == 0)` | 分岐 1/2 | 通らなくてよい | 同上 |
| bsw/csm/Csm.c | LoadKey | `else if (SlotCount < BSW_MAX_MESSAGES)` | 分岐 1/2 | 通らなくてよい | 鍵の数は、メッセージの数を超えない。表の大きさはメッセージの上限と同じ。二重の守り |
| bsw/csm/Csm.c | LoadKey | `result = E_NOT_OK; /* 起きない。鍵の数は、メッセージの数を超えない */` | 行 | 通らなくてよい | 同上 |
| bsw/csm/Csm.c | Csm_AeadDecrypt | `return ((key == NULL) \|\| (output == NULL)) ? E_NOT_OK : Crypto_Decrypt(key, in, output);` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/csm/Csm.c | Csm_RandomGenerate | `return (output == NULL) ? E_NOT_OK : Crypto_Random(output, length);` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/csm/Csm.c | Csm_KeyUpdate | `for (i = 0U; (i < SlotCount) && (value != NULL); i++)` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/csm/Csm.c | Csm_IsKeyEqual | `for (i = 0U; (i < CSM_KEY_LENGTH) && (key != NULL) && (value != NULL); i++)` | 分岐 1/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/csm/Csm.c | Csm_IsKeyEqual | `return (key != NULL) && (value != NULL) && (difference == 0U);` | 分岐 1/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/keym/KeyM.c | IsPayloadValid | `for (i = 1U; (i < KEY_OFFSET) && (payload != NULL); i++)` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/keym/KeyM.c | IsPayloadValid | `return (payload != NULL) && (payload[0] == targetKeyId) && (rest == 0U) &&` | 分岐 1/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/keym/KeyM.c | KeyM_Init | `check = ((first == NULL) \|\| (second == NULL)) ? E_NOT_OK : E_OK;` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/keym/KeyM.c | KeyM_OnUpdate | `if ((payload == NULL) \|\| (!IsPayloadValid(message->targetKeyId, payload)))` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/os/Os.c | Os_AdvanceTick | `if (Tick < UINT32_MAX)` | 分岐 1/2 | 通らなくてよい | 10 ms の周期で約497日動かし続けたときだけ通る。時計が一周したあとの動きは、時計を偽の関数にした単体テストで見る |
| bsw/os/Os.c | Os_AdvanceTick | `Tick = 0U;` | 行 | 通らなくてよい | 同上 |
| bsw/os/OsOwn.c | Os_Start | `if ((body != NULL) && (Bsw_Ecu.taskCount <= OS_MAX_TASKS))` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/CanIf.c | Close | `if (Socket >= 0)` | 分岐 1/2 | 通らなくてよい | ソケットを作れないとき（OS の資源の不足）だけ通る。作れなかったことの扱いは、口がないとき（通っている）と同じ |
| bsw/platform/CanIf.c | Attach | `ok = (setsockopt(Socket, SOL_CAN_RAW, CAN_RAW_FD_FRAMES, &enable, sizeof(enable)) == 0) &&` | 分岐 1/4 | 通らなくてよい | CAN FD を使えないとき。Linux の設定で決まり、起こすには差し替えの仕組みが要る。失敗したら、口がないとき（通っている）と同じく起動しない |
| bsw/platform/CanIf.c | Open | `if ((Socket < 0) \|\| (!Attach()))` | 分岐 1/4 | 通らなくてよい | ソケットを作れないとき（OS の資源の不足）。扱いは、口がないとき（通っている）と同じ |
| bsw/platform/CanIf.c | CanIf_Init | `if ((interfaceName != NULL) && (strlen(interfaceName) < sizeof(Interface)))` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/CanIf.c | HandleReadError | `if (!Failed)` | 分岐 1/2 | 通らなくてよい | 読めない誤りが、間を空けずに2回続いたとき。仮想 CAN では、止まったことは1回だけ伝わり、口が消えたときは閉じるので、続かない。記録が1回だけであることは `test_reports_and_recovers_when_can_goes_down` で確かめている |
| bsw/platform/CanIf.c | CanIf_Transmit | `if ((data != NULL) && (length <= sizeof(frame.data)))` | 分岐 2/4 | 通らなくてよい | 長さは SecPdu が決め、上限は 64 バイト。生成器の上限と二重の守り。ほかに、NULL の確かめの分も通っていない（呼ぶ側は、いつも値を渡す） |
| bsw/platform/CanIf.c | CanIf_MainFunction | `HandleReadError((size == 0) \|\| (errno == EAGAIN) \|\| (errno == EINTR), errno == ENODEV);` | 分岐 2/6 | 通らなくてよい | CAN のソケットは、長さ 0 の読み取りを返さない。返したときに無限に読まないための守り |
| bsw/platform/CanIf.c | CanIf_MainFunction | `else if ((size == (ssize_t)CANFD_MTU) && (frame.len <= sizeof(frame.data)))` | 分岐 1/4 | 通らなくてよい | カーネルが 64 バイトを超える長さを断るので、届かない。配列の外を読まないための二重の守り |
| bsw/platform/EcuM.c | IoHwAb_Write | `if (ioIndex < Bsw_Ecu.ioCount)` | 分岐 1/2 | 通らなくてよい | 番号は生成した RTE が書き、同じ設定から数も作る。二重の守り |
| bsw/platform/EcuM.c | Dem_Report | `if ((event != NULL) && (source != NULL))` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM.c | ParseNumber | `if ((text != NULL) && (value != NULL))` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM.c | ParseIoValue | `return ((text != NULL) && ParseNumber(text, &value) && (value < UINT8_MAX)) ? (uint8_t)value : UINT8_MAX;` | 分岐 1/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM.c | SetIo | `for (i = 0U; (i < Bsw_Ecu.ioCount) && (name != NULL); i++)` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM.c | HandleLine | `fields = (line == NULL) ? 0 : sscanf(line, "set %32s %32s %c", name, text, &extra);` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM.c | HandleLine | `if (line == NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM.c | ReadInput | `Running = (size < 0) && (errno == EINTR);` | 分岐 3/4 | 通らなくてよい | 標準入力の読み取りの失敗と、割り込み。入力が閉じたとき（通っている）と同じく終わるか、読み直すだけ |
| bsw/platform/EcuM.c | WaitForInput | `if ((ppoll(&input, 1U, &left, NULL) > 0) && (input.revents != 0))` | 分岐 1/4 | 通らなくてよい | `ppoll` が「届いた」と返すとき、`revents` は必ず 0 でない。二重の守り |
| bsw/platform/EcuM.c | AdvanceDeadline | `if (Deadline <= (UINT64_MAX - period))` | 分岐 1/2 | 通らなくてよい | PC を起動してから約584年たったときだけ通る。足し算の上限の確かめ（C の決まり31） |
| bsw/platform/EcuM.c | Prepare | `interfaceName = (given != NULL) ? given : "vcan0";` | 分岐 1/2 | 通らなくてよい | 環境変数がないときの名前（`vcan0`）を選ぶだけ。人が手で動かすときに使う。試験は、テストごとに別の口を作るので使わない |
| bsw/platform/EcuM.c | Prepare | `else if ((!Manual) && (NvM_Start() != E_OK))` | 分岐 1/4 | 通らなくてよい | 裏の保存を始められないとき。Linux の資源の不足だけで起き、起こすには差し替えの仕組みが要る。起きたら `NvM_Start` が失敗を返し、起動しない |
| bsw/platform/EcuM.c | Prepare | `(void)fprintf(stderr, "%s: 保存の処理を始められない\n", Bsw_Ecu.name);` | 行 | 通らなくてよい | 同上 |
| bsw/platform/EcuM.c | IsManual | `if ((argv != NULL) && (argv[0] != NULL) && (argv[OPTION_AT] != NULL))` | 分岐 2/6 | 通らなくてよい | `argv` や、プログラムの名前がないとき。Linux では、どちらも必ずある。二重の守り |
| bsw/platform/EcuM.c | IsManual | `manual = (strcmp(argv[OPTION_AT], "--manual") == 0) && (argv[OPTION_AT + 1U] == NULL);` | 分岐 2/4 | 通らなくてよい | 知らない引数・余分な引数を付けたとき。本当の時計で動くだけで、守りは変わらない |
| bsw/platform/EcuM.c | EcuM_Run | `Manual = (argv != NULL) && IsManual(argv);` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/EcuM.c | EcuM_Run | `else if (Os_Start(Run) != E_OK)` | 分岐 1/2 | 通らなくてよい | OS を始められないとき（処理が8個を超える）。今の ECU は1〜2個で、起こせない。`Os_Start` が動かさずに断ることは、`test_os_limit.c` が見ている |
| bsw/platform/EcuM.c | EcuM_Run | `(void)fprintf(stderr, "%s: OS を始められない\n", Bsw_Ecu.name);` | 行 | 通らなくてよい | 上の `Os_Start` の行と同じ |
| bsw/platform/NvM.c | FindJob | `if ((found == NULL) && (!Background) && (JobCount < BSW_MAX_MESSAGES))` | 分岐 2/6 | 通らなくてよい | 番号の頼みごとは、起動のときの読み取りで全部作る。数はメッセージの上限と同じで、足りなくならない。二重の守り |
| bsw/platform/NvM.c | MakeRecord | `for (i = 0U; (i < INVERTED_AT) && (record != NULL); i++)` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM.c | ReadRecord | `if ((record != NULL) && (value != NULL))` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM.c | ReadRecord | `wrong = BYTE_MASK; /* 読むものがない */` | 行 | 通らなくてよい | 同上 |
| bsw/platform/NvM.c | PickNewest | `for (i = 0U; (i < SLOT_COUNT) && (content != NULL) && (job != NULL) && (value != NULL); i++)` | 分岐 3/8 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM.c | NvM_ReadCounter | `if ((job != NULL) && (value != NULL) && NvMFile_MakePath(path, name, NVM_STORED))` | 分岐 2/6 | 通らなくてよい | 通っていないのは、頼みごとを作れないとき。番号の頼みごとは、起動のときの読み取りで全部作る。数はメッセージの上限と同じで、足りなくならない。二重の守り。ほかに、NULL の確かめの分も通っていない（呼ぶ側は、いつも値を渡す） |
| bsw/platform/NvM.c | WriteSlot | `if ((job != NULL) && NvMFile_MakePath(job->path, CounterFile(job->blockId), NVM_STORED))` | 分岐 2/4 | 通らなくてよい | 保存する前に、同じ名前で読んでいる。名前を作れなければ、起動のときに止まる。二重の守り。ほかに、NULL の確かめの分も通っていない（呼ぶ側は、いつも値を渡す） |
| bsw/platform/NvM.c | Save | `times = ((job != NULL) && job->both) ? SLOT_COUNT : 1U;` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM.c | Save | `if (job != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM.c | Work | `if ((parameter != NULL) && (sem_wait(&job->wake) == 0) && (atomic_load(&job->status) == NVM_BUSY))` | 分岐 2/6 | 通らなくてよい | 通っていないのは、待つ関数の失敗。裏の処理は合図（シグナル）を受けないので、割り込まれて戻ることはない。戻っても、待ち直すだけ。ほかに、NULL の確かめの分も通っていない（呼ぶ側は、いつも値を渡す） |
| bsw/platform/NvM.c | Work | `if ((parameter == NULL) \|\| (atomic_load(&Stopping) && (atomic_load(&job->status) != NVM_BUSY)))` | 分岐 2/6 | 通らなくてよい | 保存が終わった直後の短い間に、次の頼みごとと、止める合図が重なったとき。狙って起こせない。起きても、もう1回保存してから止まる。ほかに、NULL の確かめの分も通っていない（呼ぶ側は、いつも値を渡す） |
| bsw/platform/NvM.c | NvM_RequestCounter | `if ((job != NULL) && (atomic_load(&job->status) != NVM_BUSY))` | 分岐 1/4 | 通らなくてよい | 通っていないのは、頼みごとがないとき。番号の頼みごとは、起動のときの読み取りで全部作る。数はメッセージの上限と同じで、足りなくならない。二重の守り |
| bsw/platform/NvM.c | NvM_RequestCounter | `else if (sem_post(&job->wake) != 0)` | 分岐 1/2 | 通らなくてよい | 起こす合図の失敗。合図がたまりすぎたときだけで、保存中は次を頼まないので、たまらない。起きたら「失敗」とし、フレームを渡さない |
| bsw/platform/NvM.c | NvM_RequestCounter | `atomic_store(&job->status, NVM_FAILED);` | 行 | 通らなくてよい | 同上 |
| bsw/platform/NvM.c | NvM_GetStatus | `return (job == NULL) ? NVM_FAILED : (NvM_Status)atomic_load(&job->status);` | 分岐 1/2 | 通らなくてよい | 番号の頼みごとは、起動のときの読み取りで全部作る。数はメッセージの上限と同じで、足りなくならない。二重の守り |
| bsw/platform/NvM.c | NvM_Start | `ok = (sigfillset(&all) == 0) && (pthread_sigmask(SIG_BLOCK, &all, &before) == 0);` | 分岐 2/4 | 通らなくてよい | 決まった値だけを渡すので、失敗しない。起きたら、起動しない |
| bsw/platform/NvM.c | NvM_Start | `for (i = 0U; (i < JobCount) && (WorkerCount < BSW_MAX_MESSAGES) && ok; i++)` | 分岐 2/6 | 通らなくてよい | スレッドを作れなかったあと。Linux の資源の不足だけで起き、起こすには差し替えの仕組みが要る。起きたら `NvM_Start` が失敗を返し、起動しない。スレッドの数の上限は、メッセージの上限と同じなので届かない |
| bsw/platform/NvM.c | NvM_Start | `ok = (sem_init(&Jobs[i].wake, 0, 0U) == 0) &&` | 分岐 2/4 | 通らなくてよい | 合図かスレッドを作れないとき。Linux の資源の不足だけで起き、起こすには差し替えの仕組みが要る。起きたら `NvM_Start` が失敗を返し、起動しない |
| bsw/platform/NvM.c | NvM_Start | `if (ok)` | 分岐 1/2 | 通らなくてよい | 合図かスレッドを作れないとき。Linux の資源の不足だけで起き、起こすには差し替えの仕組みが要る。起きたら `NvM_Start` が失敗を返し、起動しない |
| bsw/platform/NvM.c | NvM_Start | `return ((pthread_sigmask(SIG_SETMASK, &before, NULL) == 0) && ok) ? E_OK : E_NOT_OK;` | 分岐 2/4 | 通らなくてよい | 同上 |
| bsw/platform/NvM.c | NvM_ReadKey | `if ((key != NULL) && NvMFile_MakePath(path, name, NVM_STORED) &&` | 分岐 1/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM.c | NvM_WriteKey | `for (i = 0U; (i < CSM_KEY_LENGTH) && (key != NULL); i++)` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM.c | NvM_WriteKey | `result = (key == NULL) ? E_NOT_OK : NvMFile_Replace(name, record, sizeof(record));` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_File.c | NvMFile_MakePath | `if ((path != NULL) && (suffix != NULL) && (directory != NULL))` | 分岐 2/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_File.c | NvMFile_CheckFolder | `directory = (variable != NULL) ? getenv(variable) : NULL;` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_File.c | NvMFile_CheckFolder | `if (directory != NULL)` | 分岐 1/2 | 通らなくてよい | 先に `MakePath` が同じ環境変数を見て断るので、ここでは起きない。二重の守り |
| bsw/platform/NvM_File.c | NvMFile_ReadExact | `file = ((path != NULL) && (data != NULL)) ? open(path, O_RDONLY \| O_CLOEXEC) : -1;` | 分岐 2/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_File.c | WriteAll | `file = ((path != NULL) && (record != NULL))` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/platform/NvM_File.c | WriteAll | `: -1;` | 分岐 1/2 | 通らなくてよい | 同上 |
| bsw/platform/NvM_File.c | NvMFile_Replace | `if ((record != NULL) && NvMFile_MakePath(path, name, NVM_STORED) &&` | 分岐 2/6 | 通らなくてよい | 2つの名前（`.bin` と `.new`）は同じ長さなので、2つ目だけが長すぎることはない。ほかに、NULL の確かめの分も通っていない（呼ぶ側は、いつも値を渡す） |
| bsw/secpdu/SecPdu.c | SecPdu_Transmit | `if ((payload != NULL) && (messageIndex < Bsw_Ecu.messageCount))` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu.c | SecPdu_Send | `if ((!Initialized) \|\| (payload == NULL) \|\| (messageIndex >= Bsw_Ecu.messageCount))` | 分岐 1/6 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu.c | Authenticate | `if (data != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu.c | VerifyAndDeliver | `if ((data == NULL) \|\| (Authenticate(messageIndex, fresh, data) != E_OK))` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu.c | SecPdu_RxIndication | `if (Initialized && (data != NULL))` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Bind.c | SecPdu_PutBigEndian | `for (i = 0U; (i < length) && (out != NULL); i++)` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Bind.c | SecPdu_Bind | `if (out != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Held.c | SecPdu_Wipe | `for (i = 0U; (i < length) && (data != NULL); i++)` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Held.c | Deliver | `if (payload == NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Held.c | Deliver | `result = E_NOT_OK;` | 行 | 通らなくてよい | 同上 |
| bsw/secpdu/SecPdu_Held.c | Discard | `Dem_Report((reason != NULL) ? reason : "UNKNOWN", message->name);` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Held.c | Enqueue | `if (HeldCount < BSW_MAX_MESSAGES)` | 分岐 1/2 | 通らなくてよい | 待つフレームはメッセージごとに1つまでで、列の大きさはメッセージの上限と同じ。二重の守り |
| bsw/secpdu/SecPdu_Held.c | SecPdu_MainFunction | `for (done = 0U; (done < BSW_MAX_MESSAGES) && (HeldCount > 0U) && ready; done++)` | 分岐 1/6 | 通らなくてよい | 待つフレームが8個たまり、1回で全部を片付けたあとだけ通る。今の設定のメッセージは、上限の8個より少ない |
| bsw/secpdu/SecPdu_Held.c | SecPduHeld_Add | `if (payload == NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Parse.c | GetCounter | `for (i = 0U; (i < SECPDU_COUNTER_LENGTH) && (data != NULL); i++)` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Parse.c | SecPdu_Parse | `if (result == NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Tx.c | SendFrame | `result = (payload == NULL) ? E_NOT_OK : Csm_AeadEncrypt(message->keyId, in, out);` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| bsw/secpdu/SecPdu_Tx.c | SecPduTx_Send | `if ((payload != NULL) && IsCounterReady(messageIndex))` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| build/coverage/generated/ecu_a/Rte.c | Rte_Receive_KeyReceiver_KeyInput | `if (value == NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| build/coverage/generated/ecu_a/Rte.c | Rte_Receive_KeyReceiver_KeyInput | `result = E_NOT_OK;` | 行 | 通らなくてよい | 同上 |
| build/coverage/generated/ecu_a/Rte.c | Rte_Read_SpeedSender_SpeedInput | `if (value != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| build/coverage/generated/ecu_a/Rte.c | Rte_OnMessageLost | `void Rte_OnMessageLost(uint8_t messageIndex)` | 行 | 通らなくてよい | `ecu_a` には、SWC へ渡す受信のメッセージがないので、呼ばれない。`ecu_b` の側は `SWR042_lost_message_becomes_unknown` で確かめている |
| build/coverage/generated/ecu_a/Rte.c | Rte_OnMessageLost | `}` | 行 | 通らなくてよい | 同上 |
| build/coverage/generated/ecu_b/Rte.c | Rte_Read_SmartUnlock_DoorInput | `if (value != NULL)` | 分岐 1/2 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| ecu_a/main.c | main | `return ((argv != NULL) && (EcuM_Run(argv) == E_OK)) ? EXIT_SUCCESS : EXIT_FAILURE;` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| ecu_b/main.c | main | `return ((argv != NULL) && (EcuM_Run(argv) == E_OK)) ? EXIT_SUCCESS : EXIT_FAILURE;` | 分岐 1/4 | 通らなくてよい | NULL の確かめ（C の決まり18）。呼ぶ側は、いつも値を渡す。二重の守り |
| ecu_b/swc/SmartUnlock.c | Wait | `if (ElapsedTicks < SMARTUNLOCK_STEP_RELOCK_TIMEOUT_COUNT)` | 分岐 1/2 | 通らなくてよい | 10秒たった周期で待つのをやめるので、上限を超えて数えることはない。足し算の上限の確かめ（C の決まり31） |
