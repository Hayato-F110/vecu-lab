# 通っていない行と分岐の仕分け

カバレッジ（テストが通った行と分岐の割合）で、どのテストも通っていない所の表（DTE-36）。

- 場所と数は、CI の実行の画面に「通っていない行と分岐」として出る。ここにない所が新しくできると「未仕分け」と出る
- CI は落とさず、割合の下限も決めない（オーナーの決定、2026-12-23）。割合を線にすると、結果を見ないテストで数だけを上げられるため
- **未仕分けが出たら、テストを足すか、ここに理由を書く**
- ファジングで通った所は数えない。通っただけで、結果を1つずつ見たテストではないため

「通らなくてよい」は、確かめていないこととして残る。理由は次のどれか：起こすのに差し替えの仕組みが要る、ほかの守りが先に断る（二重の守り）、守りに関わらない。

| ファイル | 関数 | 行の文 | 通っていないもの | 仕分け | 理由 |
| --- | --- | --- | --- | --- | --- |
| bsw/crypto/Crypto.c | Begin | `if (wc_AesInit(aes, NULL, INVALID_DEVID) == 0)` | 分岐 1/2 | 通らなくてよい | wolfSSL の準備の失敗（メモリー不足など）。起こすには、wolfSSL を差し替える仕組みが要る。失敗したら断る側は、`SWR010_does_not_send_when_encryption_fails` と `test_challenge.c`（乱数の失敗）で確かめている |
| bsw/crypto/Crypto.c | Begin | `if (!ready)` | 分岐 1/2 | 通らなくてよい | 鍵の長さは 16 バイトに決まっているので、鍵の設定は失敗しない。失敗したら、暗号化も復号もせずに断る |
| bsw/crypto/Crypto.c | Begin | `wc_AesFree(aes);` | 行 | 通らなくてよい | 同上 |
| bsw/crypto/Crypto.c | Crypto_Encrypt | `if (Begin(&aes, key))` | 分岐 1/2 | 通らなくてよい | 準備の失敗。上と同じ理由で起こせない。暗号化の計算の失敗（次の `wc_AesGcmEncrypt`）も起こせていないが、分岐としては数えられない |
| bsw/crypto/Crypto.c | Crypto_Decrypt | `if (Begin(&aes, key))` | 分岐 1/2 | 通らなくてよい | 暗号化の側と同じで、起こせない。起きても、戻り値は初めに決めた `E_NOT_OK` のままで、認証の失敗と同じく断る |
| bsw/crypto/Crypto.c | Crypto_Random | `if (wc_InitRng(&rng) == 0)` | 分岐 1/2 | 通らなくてよい | OS の乱数を読めないとき。上と同じ。乱数を作れないと問いを出さないことは、`test_challenge.c` で確かめている |
| bsw/crypto/Crypto.c | Crypto_Random | `if (wc_RNG_GenerateBlock(&rng, output, length) == 0)` | 分岐 1/2 | 通らなくてよい | 同上 |
| bsw/platform/CanIf.c | Close | `if (Socket >= 0)` | 分岐 1/2 | 通らなくてよい | ソケットを作れないとき（OS の資源の不足）だけ通る。作れなかったことの扱いは、口がないとき（通っている）と同じ |
| bsw/platform/CanIf.c | Open | `if ((Socket >= 0) && (setsockopt(Socket, SOL_CAN_RAW, CAN_RAW_FD_FRAMES, &enable, sizeof(enable)) == 0) &&` | 分岐 2/6 | 通らなくてよい | ソケットを作れない・CAN FD を使えないとき。Linux の設定で決まり、試験の間には起こせない。どちらも「口を開けない」になり、起動しない |
| bsw/platform/CanIf.c | Open | `if (bind(Socket, (const struct sockaddr *)&address, sizeof(address)) == 0)` | 分岐 1/2 | 通らなくてよい | 口があると分かった直後に、口が消えたとき。間が短く、狙って起こせない |
| bsw/platform/CanIf.c | HandleReadError | `if ((error == EAGAIN) \|\| (error == EINTR))` | 分岐 1/4 | 通らなくてよい | 読む途中で合図（シグナル）が割り込んだとき。待たずに読むので、まず起きない。起きても「届いていない」と同じ扱い |
| bsw/platform/CanIf.c | HandleReadError | `if (!Failed)` | 分岐 1/2 | 通らなくてよい | 読めない誤りが、間を空けずに2回続いたとき。仮想 CAN では、止まったことは1回だけ伝わり、口が消えたときは閉じるので、続かない。記録が1回だけであることは `test_reports_and_recovers_when_can_goes_down` で確かめている |
| bsw/platform/CanIf.c | CanIf_Transmit | `if (length <= sizeof(frame.data))` | 分岐 1/2 | 通らなくてよい | 長さは SecPdu が決め、上限は 64 バイト。生成器の上限と二重の守り |
| bsw/platform/CanIf.c | CanIf_MainFunction | `HandleReadError((size < 0) ? errno : EAGAIN);` | 分岐 1/2 | 通らなくてよい | CAN のソケットは、長さ 0 の読み取りを返さない。返したときに無限に読まないための守り |
| bsw/platform/CanIf.c | CanIf_MainFunction | `else if ((size == (ssize_t)CANFD_MTU) && (frame.len <= sizeof(frame.data)))` | 分岐 1/4 | 通らなくてよい | カーネルが 64 バイトを超える長さを断るので、届かない。配列の外を読まないための二重の守り |
| bsw/platform/EcuM.c | IoHwAb_Write | `if (ioIndex < Bsw_Ecu.ioCount)` | 分岐 1/2 | 通らなくてよい | 番号は生成した RTE が書き、同じ設定から数も作る。二重の守り |
| bsw/platform/EcuM.c | ReadInput | `Running = (size < 0) && (errno == EINTR);` | 分岐 3/4 | 通らなくてよい | 標準入力の読み取りの失敗と、割り込み。入力が閉じたとき（通っている）と同じく終わるか、読み直すだけ |
| bsw/platform/EcuM.c | RunRealTime | `if ((poll(&input, 1U, wait) > 0) && (input.revents != 0))` | 分岐 1/4 | 通らなくてよい | `poll` が「届いた」と返すとき、`revents` は必ず 0 でない。二重の守り |
| bsw/platform/EcuM.c | Prepare | `const char *const interfaceName = (given != NULL) ? given : "vcan0";` | 分岐 1/2 | 通らなくてよい | 環境変数がないときの名前（`vcan0`）を選ぶだけ。人が手で動かすときに使う。試験は、テストごとに別の口を作るので使わない |
| bsw/platform/EcuM.c | IsManual | `if ((argv != NULL) && (argv[0] != NULL) && (argv[OPTION_AT] != NULL))` | 分岐 2/6 | 通らなくてよい | `argv` や、プログラムの名前がないとき。Linux では、どちらも必ずある。二重の守り |
| bsw/platform/EcuM.c | IsManual | `manual = (strcmp(argv[OPTION_AT], "--manual") == 0) && (argv[OPTION_AT + 1U] == NULL);` | 分岐 2/4 | 通らなくてよい | 知らない引数・余分な引数を付けたとき。本当の時計で動くだけで、守りは変わらない |
| bsw/platform/EcuM.c | EcuM_Run | `else if (Os_Start(Run) != E_OK)` | 分岐 1/2 | 通らなくてよい | OS を始められないとき（処理が8個を超える）。今の ECU は1〜2個で、起こせない。`Os_Start` が動かさずに断ることは、`test_os_limit.c` が見ている |
| bsw/platform/NvM.c | CheckFolder | `if (directory != NULL)` | 分岐 1/2 | 通らなくてよい | 先に `MakePath` が同じ環境変数を見て断るので、ここでは起きない。二重の守り |
| bsw/platform/NvM.c | Replace | `if (MakePath(path, name, STORED) && MakePath(temporary, name, ".new"))` | 分岐 1/4 | 通らなくてよい | 2つの名前（`.bin` と `.new`）は同じ長さなので、2つ目だけが長すぎることはない |
| bsw/platform/EcuM.c | Prepare | `else if ((!Manual) && (NvM_Start() != E_OK))` | 分岐 1/4 | 通らなくてよい | 裏の保存を始められないとき。Linux の資源の不足だけで起き、起こすには差し替えの仕組みが要る。起きたら `NvM_Start` が失敗を返し、起動しない |
| bsw/platform/EcuM.c | Prepare | `(void)fprintf(stderr, "%s: 保存の処理を始められない\n", Bsw_Ecu.name);` | 行 | 通らなくてよい | 同上 |
| bsw/platform/EcuM.c | EcuM_Run | `(void)fprintf(stderr, "%s: OS を始められない\n", Bsw_Ecu.name);` | 行 | 通らなくてよい | 上の `Os_Start` の行と同じ |
| bsw/platform/NvM.c | FindJob | `if ((found == NULL) && (!Background) && (JobCount < BSW_MAX_MESSAGES))` | 分岐 2/6 | 通らなくてよい | 番号の頼みごとは、起動のときの読み取りで全部作る。数はメッセージの上限と同じで、足りなくならない。二重の守り |
| bsw/platform/NvM.c | NvM_ReadCounter | `if ((job != NULL) && MakePath(path, &name, STORED))` | 分岐 1/4 | 通らなくてよい | 通っていないのは、頼みごとを作れないとき。番号の頼みごとは、起動のときの読み取りで全部作る。数はメッセージの上限と同じで、足りなくならない。二重の守り |
| bsw/platform/NvM.c | WriteSlot | `if (MakePath(path, &name, STORED))` | 分岐 1/2 | 通らなくてよい | 保存する前に、同じ名前で読んでいる。名前を作れなければ、起動のときに止まる。二重の守り |
| bsw/platform/NvM.c | Work | `if ((sem_wait(&job->wake) == 0) && (atomic_load(&job->status) == NVM_BUSY))` | 分岐 1/4 | 通らなくてよい | 通っていないのは、待つ関数の失敗。裏の処理は合図（シグナル）を受けないので、割り込まれて戻ることはない。戻っても、待ち直すだけ |
| bsw/platform/NvM.c | Work | `running = (!atomic_load(&Stopping)) \|\| (atomic_load(&job->status) == NVM_BUSY);` | 分岐 1/4 | 通らなくてよい | 保存が終わった直後の短い間に、次の頼みごとと、止める合図が重なったとき。狙って起こせない。起きても、もう1回保存してから止まる |
| bsw/platform/NvM.c | NvM_RequestCounter | `if ((job != NULL) && (atomic_load(&job->status) != NVM_BUSY))` | 分岐 1/4 | 通らなくてよい | 通っていないのは、頼みごとがないとき。番号の頼みごとは、起動のときの読み取りで全部作る。数はメッセージの上限と同じで、足りなくならない。二重の守り |
| bsw/platform/NvM.c | NvM_RequestCounter | `else if (sem_post(&job->wake) != 0)` | 分岐 1/2 | 通らなくてよい | 起こす合図の失敗。合図がたまりすぎたときだけで、保存中は次を頼まないので、たまらない。起きたら「失敗」とし、フレームを渡さない |
| bsw/platform/NvM.c | NvM_RequestCounter | `atomic_store(&job->status, NVM_FAILED);` | 行 | 通らなくてよい | 同上 |
| bsw/platform/NvM.c | NvM_GetStatus | `return (job == NULL) ? NVM_FAILED : (NvM_Status)atomic_load(&job->status);` | 分岐 1/2 | 通らなくてよい | 番号の頼みごとは、起動のときの読み取りで全部作る。数はメッセージの上限と同じで、足りなくならない。二重の守り |
| bsw/platform/NvM.c | NvM_Start | `bool ok = (sigfillset(&all) == 0) && (pthread_sigmask(SIG_BLOCK, &all, &before) == 0);` | 分岐 2/4 | 通らなくてよい | 決まった値だけを渡すので、失敗しない。起きたら、起動しない |
| bsw/platform/NvM.c | NvM_Start | `for (uint32_t i = 0U; (i < JobCount) && ok; i++)` | 分岐 1/4 | 通らなくてよい | スレッドを作れなかったあと。Linux の資源の不足だけで起き、起こすには差し替えの仕組みが要る。起きたら `NvM_Start` が失敗を返し、起動しない |
| bsw/platform/NvM.c | NvM_Start | `ok = (sem_init(&Jobs[i].wake, 0, 0U) == 0) &&` | 分岐 2/4 | 通らなくてよい | 合図かスレッドを作れないとき。Linux の資源の不足だけで起き、起こすには差し替えの仕組みが要る。起きたら `NvM_Start` が失敗を返し、起動しない |
| bsw/platform/NvM.c | NvM_Start | `WorkerCount += ok ? 1U : 0U;` | 分岐 1/2 | 通らなくてよい | 同上 |
| bsw/platform/NvM.c | NvM_Start | `return ((pthread_sigmask(SIG_SETMASK, &before, NULL) == 0) && ok) ? E_OK : E_NOT_OK;` | 分岐 2/4 | 通らなくてよい | 同上 |
| build/coverage/generated/ecu_a/Rte.c | Rte_OnMessageLost | `void Rte_OnMessageLost(uint8_t messageIndex)` | 行 | 通らなくてよい | `ecu_a` には、SWC へ渡す受信のメッセージがないので、呼ばれない。`ecu_b` の側は `SWR042_lost_message_becomes_unknown` で確かめている |
| build/coverage/generated/ecu_a/Rte.c | Rte_OnMessageLost | `}` | 行 | 通らなくてよい | 同上 |
