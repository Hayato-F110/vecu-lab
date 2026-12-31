/* 処理時間を測る。測る専用の ecu_a_timing・ecu_b_timing だけに入る。
 * リンカーの --wrap で、処理の入口を __wrap_* に替える：時刻を取る → 本物を呼ぶ → 時刻を取る。
 * 測っている間に書き出すと、書き出しの時間まで測ってしまうので、配列にため、プロセスの終わりに書く。
 *   VECU_TIMING_FILE  記録を書くファイル（形は tools/timing_table.py）
 *   VECU_TIMING_SLOW  この名前の処理を、わざと 3 ms 遅くする（正しい処理を測れていることの確かめ） */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "Bsw_Cfg.h"
#include "CanIf.h"
#include "Challenge.h"
#include "Crypto.h"
#include "NvM.h"
#include "Os.h"
#include "Os_Port.h"
#include "Rte_Cbk.h"
#include "SecPdu.h"

#define NS_PER_S (1000000000U)
#define SLOW_NS (3000000U)
#define MAX_CALLS (262144U) /* 60秒で約5万件（10 ms ごとに8件）。余裕を持たせる */
#define EMPTY_CALLS (1000U)
#define NAME_LENGTH (32U)
#define MAX_WAITS (100000000U) /* 時計を見る回数の上限。3 ms で約10万回なので、届かない */

typedef enum
{
    PROBE_EMPTY = 0, /* 何もしない。測ること自体の時間 */
    PROBE_CYCLE,
    PROBE_RECEIVE,
    PROBE_FRAME,
    PROBE_DELIVER,
    PROBE_CHALLENGE,
    PROBE_DECRYPT,
    PROBE_ENCRYPT,
    PROBE_WRITE_KEY,
    PROBE_SAVE_COUNTER,
    PROBE_RUNNABLE /* いちばん後ろ。これに Runnable の番号を足す */
} ProbeId;

typedef struct
{
    uint64_t ns;
    uint32_t probe;
    bool worked;
} Call;

static const char *const Names[] = {"empty",     "cycle",   "receive", "frame",     "deliver",
                                    "challenge", "decrypt", "encrypt", "write_key", "save_counter"};

static Call Calls[MAX_CALLS];
static uint32_t CallCount;
/* この呼び出しの中で、フレームが届いたか・行き先へ渡したか。本体の側だけが使う */
static bool HasFrame;
static bool HasDelivery;
static uint64_t CycleStart;
/* メッセージごとの、保存を頼んだ時刻。0 は、途中の保存がない */
static uint64_t SaveStarts[BSW_MAX_MESSAGES];

static uint64_t ReadNow(void);
static const char *NameOf(uint32_t probe);
static bool IsSlowRunnable(uint32_t probe);
static void SlowDown(void);
static void Finish(uint32_t probe, uint64_t start, bool worked);
static uint64_t *FindSaveStart(uint16_t blockId);
static void WriteCalls(FILE *file, uint32_t count);
static void MeasureEmpty(void) __attribute__((constructor));
static void WriteRecord(void) __attribute__((destructor));

/* 型は、本物のヘッダーの宣言から取る。書き写すと、本物の引数が変わったときに、ずれたままビルドが通る */
__typeof__(Os_AdvanceTick) __real_Os_AdvanceTick, __wrap_Os_AdvanceTick;
__typeof__(Os_RunTick) __real_Os_RunTick, __wrap_Os_RunTick;
__typeof__(Os_RunTask) __real_Os_RunTask, __wrap_Os_RunTask;
__typeof__(CanIf_MainFunction) __real_CanIf_MainFunction, __wrap_CanIf_MainFunction;
__typeof__(SecPdu_RxIndication) __real_SecPdu_RxIndication, __wrap_SecPdu_RxIndication;
__typeof__(SecPdu_MainFunction) __real_SecPdu_MainFunction, __wrap_SecPdu_MainFunction;
__typeof__(Rte_OnMessage) __real_Rte_OnMessage, __wrap_Rte_OnMessage;
__typeof__(Challenge_OnStart) __real_Challenge_OnStart, __wrap_Challenge_OnStart;
__typeof__(Challenge_OnChallenge) __real_Challenge_OnChallenge, __wrap_Challenge_OnChallenge;
__typeof__(Challenge_MainFunction) __real_Challenge_MainFunction, __wrap_Challenge_MainFunction;
__typeof__(Crypto_Decrypt) __real_Crypto_Decrypt, __wrap_Crypto_Decrypt;
__typeof__(Crypto_Encrypt) __real_Crypto_Encrypt, __wrap_Crypto_Encrypt;
__typeof__(NvM_WriteKey) __real_NvM_WriteKey, __wrap_NvM_WriteKey;
__typeof__(NvM_RequestCounter) __real_NvM_RequestCounter, __wrap_NvM_RequestCounter;
__typeof__(NvM_GetStatus) __real_NvM_GetStatus, __wrap_NvM_GetStatus;

static uint64_t ReadNow(void)
{
    static struct timespec now;
    uint64_t time;

    (void)clock_gettime(CLOCK_MONOTONIC, &now); /* この時計は Linux に必ずある。失敗しない */
    time = ((uint64_t)now.tv_sec * NS_PER_S) + (uint64_t)now.tv_nsec;
    return time;
}

static const char *NameOf(uint32_t probe)
{
    static char name[NAME_LENGTH];
    uint32_t index;

    if (probe < (uint32_t)PROBE_RUNNABLE)
    {
        (void)snprintf(name, NAME_LENGTH, "%s", Names[probe]); /* どの名前も NAME_LENGTH より短い */
    }
    else
    {
        index = probe - (uint32_t)PROBE_RUNNABLE;
        (void)snprintf(name, NAME_LENGTH, "runnable_%u", (unsigned int)index); /* 同上 */
    }
    return name;
}

/* VECU_TIMING_SLOW に書いた処理か */
static bool IsSlowRunnable(uint32_t probe)
{
    const char *slow;
    const char *name;
    int difference;
    bool isSlow;

    slow = getenv("VECU_TIMING_SLOW");
    difference = 1;
    if (slow != NULL)
    {
        name = NameOf(probe);
        difference = strcmp(name, slow);
    }
    else
    {
        /* ふつうの測定 */
    }
    isSlow = (difference == 0);
    return isSlow;
}

/* 3 ms 待つ。眠ると、FreeRTOS の版では 1 ms ごとの合図で中断するので、時計を見続ける */
static void SlowDown(void)
{
    uint64_t start;
    uint64_t elapsed;
    uint32_t i;

    start = ReadNow();
    for (i = 0U; i < MAX_WAITS; i++)
    {
        elapsed = ReadNow();
        elapsed -= start;
        if (elapsed >= SLOW_NS)
        {
            break;
        }
        else
        {
            /* まだ待つ */
        }
    }
}

/* わざと遅くする分も、測る時間に入れる */
static void Finish(uint32_t probe, uint64_t start, bool worked)
{
    uint64_t end;
    uint32_t index;
    bool isSlow;

    isSlow = IsSlowRunnable(probe);
    if (isSlow == true)
    {
        SlowDown();
    }
    else
    {
        /* 遅くする処理ではない */
    }
    end = ReadNow();
    index = CallCount;
    CallCount++;
    if (index < MAX_CALLS)
    {
        Calls[index].ns = end - start;
        Calls[index].probe = probe;
        Calls[index].worked = worked;
    }
    else
    {
        /* あふれた。件数だけを数え、WriteRecord が知らせる */
    }
}

/* ---- 差し替えた入口 ---- */
/* 1周期は、ここから Os_RunTick の終わりまで（EcuM.c の RunOneTick） */
void __wrap_Os_AdvanceTick(void)
{
    CycleStart = ReadNow();
    __real_Os_AdvanceTick();
}

void __wrap_Os_RunTick(void)
{
    __real_Os_RunTick();
    Finish((uint32_t)PROBE_CYCLE, CycleStart, true);
}

void __wrap_Os_RunTask(uint8_t index)
{
    uint64_t start;
    uint32_t probe;

    probe = (uint32_t)PROBE_RUNNABLE + index;
    start = ReadNow();
    __real_Os_RunTask(index);
    Finish(probe, start, true);
}

void __wrap_CanIf_MainFunction(void)
{
    uint64_t start;

    HasFrame = false;
    start = ReadNow();
    __real_CanIf_MainFunction();
    Finish((uint32_t)PROBE_RECEIVE, start, HasFrame);
}

/* ポインターが NULL の呼び出しは、本物が断る。仕事をしていないので、測った数に入れない（下の関数も同じ） */
void __wrap_SecPdu_RxIndication(uint32_t canId, const uint8_t *data, uint8_t length)
{
    uint64_t start;

    start = ReadNow();
    __real_SecPdu_RxIndication(canId, data, length);
    if (data != NULL)
    {
        HasFrame = true;
        Finish((uint32_t)PROBE_FRAME, start, true);
    }
    else
    {
        /* 断られた */
    }
}

void __wrap_SecPdu_MainFunction(void)
{
    uint64_t start;

    HasDelivery = false;
    start = ReadNow();
    __real_SecPdu_MainFunction();
    Finish((uint32_t)PROBE_DELIVER, start, HasDelivery);
}

/* ここから3つは、行き先へ渡したことを覚えるだけ。時間は測らない（行き先は SecPdu_Held.c の Deliver） */
Std_ReturnType __wrap_Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload)
{
    Std_ReturnType result;

    result = __real_Rte_OnMessage(messageIndex, payload);
    if (payload != NULL)
    {
        HasDelivery = true;
    }
    else
    {
        /* 断られた */
    }
    return result;
}

Std_ReturnType __wrap_Challenge_OnStart(uint8_t commandIndex, const uint8_t *payload)
{
    Std_ReturnType result;

    result = __real_Challenge_OnStart(commandIndex, payload);
    if (payload != NULL)
    {
        HasDelivery = true;
    }
    else
    {
        /* 断られた */
    }
    return result;
}

void __wrap_Challenge_OnChallenge(uint8_t commandIndex, const uint8_t *challenge)
{
    __real_Challenge_OnChallenge(commandIndex, challenge);
    if (challenge != NULL)
    {
        HasDelivery = true;
    }
    else
    {
        /* 断られた */
    }
}

void __wrap_Challenge_MainFunction(void)
{
    uint64_t start;

    start = ReadNow();
    __real_Challenge_MainFunction();
    Finish((uint32_t)PROBE_CHALLENGE, start, true);
}

Std_ReturnType __wrap_Crypto_Decrypt(const uint8_t *key, Csm_AeadInput in, uint8_t *output)
{
    uint64_t start;
    Std_ReturnType result;
    bool isGiven;

    isGiven = (key != NULL) && (output != NULL);
    start = ReadNow();
    result = __real_Crypto_Decrypt(key, in, output);
    if (isGiven == true)
    {
        Finish((uint32_t)PROBE_DECRYPT, start, true);
    }
    else
    {
        /* 断られた */
    }
    return result;
}

Std_ReturnType __wrap_Crypto_Encrypt(const uint8_t *key, Csm_AeadInput in, Csm_AeadOutput out)
{
    uint64_t start;
    Std_ReturnType result;

    start = ReadNow();
    result = __real_Crypto_Encrypt(key, in, out);
    if (key != NULL)
    {
        Finish((uint32_t)PROBE_ENCRYPT, start, true);
    }
    else
    {
        /* 断られた */
    }
    return result;
}

Std_ReturnType __wrap_NvM_WriteKey(uint8_t keyId, const uint8_t *key)
{
    uint64_t start;
    Std_ReturnType result;

    start = ReadNow();
    result = __real_NvM_WriteKey(keyId, key);
    if (key != NULL)
    {
        HasDelivery = true; /* 受け渡しの中で行う。これも仕事をした呼び出しに数える */
        Finish((uint32_t)PROBE_WRITE_KEY, start, true);
    }
    else
    {
        /* 断られた */
    }
    return result;
}

/* 番号のメッセージの、始まりの時刻の置き場。なければ NULL */
static uint64_t *FindSaveStart(uint16_t blockId)
{
    uint64_t *found;
    uint32_t i;

    found = NULL;
    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        if (Bsw_Messages[i].dataId == blockId)
        {
            found = &SaveStarts[i];
        }
        else
        {
            /* 別の番号 */
        }
    }
    return found;
}

/* カウンターの保存は、頼んでから、周期の処理が終わりに気づくまで。書くのは別のプロセスなので、直には測れない */
void __wrap_NvM_RequestCounter(uint16_t blockId, uint64_t value, bool both)
{
    uint64_t start;
    uint64_t *saveStart;

    start = ReadNow();
    __real_NvM_RequestCounter(blockId, value, both);
    saveStart = FindSaveStart(blockId);
    if (saveStart != NULL)
    {
        *saveStart = start;
    }
    else
    {
        /* 設定にない番号 */
    }
}

NvM_Status __wrap_NvM_GetStatus(uint16_t blockId)
{
    NvM_Status status;
    uint64_t *saveStart;
    bool isEnd;

    status = __real_NvM_GetStatus(blockId);
    saveStart = FindSaveStart(blockId);
    isEnd = (saveStart != NULL) && (status != NVM_BUSY);
    isEnd = isEnd && (*saveStart != 0U);
    if (isEnd == true)
    {
        Finish((uint32_t)PROBE_SAVE_COUNTER, *saveStart, status == NVM_DONE);
        *saveStart = 0U;
    }
    else
    {
        /* 途中か、もう数えた */
    }
    return status;
}

/* ---- 始まりと終わり ---- */
static void MeasureEmpty(void)
{
    uint64_t start;
    uint32_t i;

    for (i = 0U; i < EMPTY_CALLS; i++)
    {
        start = ReadNow();
        Finish((uint32_t)PROBE_EMPTY, start, true);
    }
}

/* 途中で書けなくなると、終わりの行が残らないので、読む側が気づく */
static void WriteCalls(FILE *file, uint32_t count)
{
    const char *name;
    uint32_t i;

    if (file != NULL)
    {
        for (i = 0U; i < count; i++)
        {
            name = NameOf(Calls[i].probe);
            (void)fprintf(file, "%s %" PRIu64 " %d\n", name, Calls[i].ns, (int)Calls[i].worked); /* 同上 */
        }
        (void)fprintf(file, "end %u\n", (unsigned int)count); /* 同上 */
    }
    else
    {
        /* 書く所がない */
    }
}

/* 保存のプロセスは _exit で終わるので、ここには来ない */
static void WriteRecord(void)
{
    const char *path;
    FILE *file;
    uint32_t count;
    uint32_t lost;

    count = CallCount;
    lost = 0U;
    if (count > MAX_CALLS)
    {
        lost = count - MAX_CALLS;
        count = MAX_CALLS;
    }
    else
    {
        /* 全部を記録できている */
    }
    file = NULL;
    path = getenv("VECU_TIMING_FILE");
    if (path != NULL)
    {
        file = fopen(path, "w");
    }
    else
    {
        /* 書く所を渡されていない */
    }
    if (file != NULL)
    {
        (void)fprintf(file, "timing 1 %u\n", (unsigned int)lost); /* 書けなければ、読む側が気づく */
        WriteCalls(file, count);
        (void)fclose(file); /* 同上 */
    }
    else
    {
        /* 読む側は、ファイルがないので気づく */
    }
}
