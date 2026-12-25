/* 処理時間を測る（DTE-40）。測る専用の ecu_a_timing・ecu_b_timing だけに入る。
 * リンカーの --wrap で、処理の入口を __wrap_* に替える：時刻を取る → 本物を呼ぶ → 時刻を取る。
 * 測っている間に書き出すと、書き出しの時間まで測ってしまうので、配列にため、プロセスの終わりに書く。
 *   VECU_TIMING_FILE  記録を書くファイル（形は tools/timing_table.py）
 *   VECU_TIMING_SLOW  この名前の処理を、わざと 3 ms 遅くする（正しい処理を測れていることの確かめ） */
#include <inttypes.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "Bsw.h"
#include "Os_Port.h"

#define NS_PER_S (1000000000U)
#define SLOW_NS (3000000U)
#define MAX_CALLS (262144U) /* 60秒で約5万件（10 ms ごとに8件）。余裕を持たせる */
#define EMPTY_CALLS (1000U)
#define NAME_LENGTH (32U)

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
} Probe;

typedef struct
{
    uint64_t ns;
    uint32_t probe;
    bool worked;
} Call;

static const char *const Names[] = {"empty",     "cycle",   "receive", "frame",     "deliver",
                                    "challenge", "decrypt", "encrypt", "write_key", "save_counter"};

/* 本体と、保存を進める裏の処理が、同時に足す。番号を1つずつ取るので、同じ場所に書かない */
static Call Calls[MAX_CALLS];
static atomic_uint CallCount = 0U;
/* 仕事をしたか。本体の側だけが使う */
static uint32_t Frames = 0U;
static uint32_t Deliveries = 0U;
static uint64_t CycleStart = 0U;

static uint64_t Now(void)
{
    struct timespec now;

    (void)clock_gettime(CLOCK_MONOTONIC, &now); /* この時計は Linux に必ずある。失敗しない */
    return ((uint64_t)now.tv_sec * NS_PER_S) + (uint64_t)now.tv_nsec;
}

static void NameOf(uint32_t probe, char name[NAME_LENGTH])
{
    /* どの名前も NAME_LENGTH より短い */
    if (probe < (uint32_t)PROBE_RUNNABLE)
    {
        (void)snprintf(name, NAME_LENGTH, "%s", Names[probe]);
    }
    else
    {
        (void)snprintf(name, NAME_LENGTH, "runnable_%u", (unsigned int)(probe - (uint32_t)PROBE_RUNNABLE));
    }
}

static void SlowDown(uint32_t probe)
{
    const char *const slow = getenv("VECU_TIMING_SLOW");

    if (slow != NULL)
    {
        const uint64_t start = Now();
        char name[NAME_LENGTH];

        NameOf(probe, name);
        while ((strcmp(name, slow) == 0) && ((Now() - start) < SLOW_NS))
        {
            /* 眠らずに待つ。FreeRTOS の版は、1 ms ごとの合図で眠りが中断する */
        }
    }
    else
    {
        /* ふつうの測定 */
    }
}

/* わざと遅くする分も、測る時間に入れる */
static void Finish(uint32_t probe, uint64_t start, bool worked)
{
    SlowDown(probe);
    const uint64_t end = Now();
    const uint32_t index = atomic_fetch_add(&CallCount, 1U);

    if (index < MAX_CALLS)
    {
        Calls[index] = (Call){.ns = end - start, .probe = probe, .worked = worked};
    }
    else
    {
        /* あふれた。件数だけを数え、WriteRecord が知らせる */
    }
}

/* ---- 差し替えた入口 ---- */
void __real_Os_AdvanceTick(void);
void __wrap_Os_AdvanceTick(void);
void __real_Os_RunTick(void);
void __wrap_Os_RunTick(void);
void __real_Os_RunTask(uint8_t index);
void __wrap_Os_RunTask(uint8_t index);
void __real_CanIf_MainFunction(void);
void __wrap_CanIf_MainFunction(void);
void __real_SecPdu_RxIndication(uint32_t canId, const uint8_t *data, uint8_t length);
void __wrap_SecPdu_RxIndication(uint32_t canId, const uint8_t *data, uint8_t length);
void __real_SecPdu_MainFunction(void);
void __wrap_SecPdu_MainFunction(void);
Std_ReturnType __real_Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload);
Std_ReturnType __wrap_Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload);
void __real_Challenge_MainFunction(void);
void __wrap_Challenge_MainFunction(void);
Std_ReturnType __real_Crypto_Decrypt(const uint8_t *key, const Csm_AeadInput *in, uint8_t *output);
Std_ReturnType __wrap_Crypto_Decrypt(const uint8_t *key, const Csm_AeadInput *in, uint8_t *output);
Std_ReturnType __real_Crypto_Encrypt(const uint8_t *key, const Csm_AeadInput *in, const Csm_AeadOutput *out);
Std_ReturnType __wrap_Crypto_Encrypt(const uint8_t *key, const Csm_AeadInput *in, const Csm_AeadOutput *out);
Std_ReturnType __real_NvM_WriteKey(uint8_t keyId, const uint8_t *key);
Std_ReturnType __wrap_NvM_WriteKey(uint8_t keyId, const uint8_t *key);
ssize_t __real_pwrite(int file, const void *data, size_t length, off_t offset);
ssize_t __wrap_pwrite(int file, const void *data, size_t length, off_t offset);
int __real_fsync(int file);
int __wrap_fsync(int file);

/* 1周期は、ここから Os_RunTick の終わりまで（EcuM.c の RunOneTick） */
void __wrap_Os_AdvanceTick(void)
{
    CycleStart = Now();
    __real_Os_AdvanceTick();
}

void __wrap_Os_RunTick(void)
{
    __real_Os_RunTick();
    Finish((uint32_t)PROBE_CYCLE, CycleStart, true);
}

void __wrap_Os_RunTask(uint8_t index)
{
    const uint64_t start = Now();

    __real_Os_RunTask(index);
    Finish((uint32_t)PROBE_RUNNABLE + index, start, true);
}

void __wrap_CanIf_MainFunction(void)
{
    const uint32_t before = Frames;
    const uint64_t start = Now();

    __real_CanIf_MainFunction();
    Finish((uint32_t)PROBE_RECEIVE, start, Frames != before);
}

void __wrap_SecPdu_RxIndication(uint32_t canId, const uint8_t *data, uint8_t length)
{
    const uint64_t start = Now();

    __real_SecPdu_RxIndication(canId, data, length);
    Frames++;
    Finish((uint32_t)PROBE_FRAME, start, true);
}

void __wrap_SecPdu_MainFunction(void)
{
    const uint32_t before = Deliveries;
    const uint64_t start = Now();

    __real_SecPdu_MainFunction();
    Finish((uint32_t)PROBE_DELIVER, start, Deliveries != before);
}

/* SWC の側へ渡したことを数えるだけ。時間は測らない */
Std_ReturnType __wrap_Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload)
{
    Deliveries++;
    return __real_Rte_OnMessage(messageIndex, payload);
}

void __wrap_Challenge_MainFunction(void)
{
    const uint64_t start = Now();

    __real_Challenge_MainFunction();
    Finish((uint32_t)PROBE_CHALLENGE, start, true);
}

Std_ReturnType __wrap_Crypto_Decrypt(const uint8_t *key, const Csm_AeadInput *in, uint8_t *output)
{
    const uint64_t start = Now();
    const Std_ReturnType result = __real_Crypto_Decrypt(key, in, output);

    Finish((uint32_t)PROBE_DECRYPT, start, true);
    return result;
}

Std_ReturnType __wrap_Crypto_Encrypt(const uint8_t *key, const Csm_AeadInput *in, const Csm_AeadOutput *out)
{
    const uint64_t start = Now();
    const Std_ReturnType result = __real_Crypto_Encrypt(key, in, out);

    Finish((uint32_t)PROBE_ENCRYPT, start, true);
    return result;
}

Std_ReturnType __wrap_NvM_WriteKey(uint8_t keyId, const uint8_t *key)
{
    const uint64_t start = Now();
    const Std_ReturnType result = __real_NvM_WriteKey(keyId, key);

    Finish((uint32_t)PROBE_WRITE_KEY, start, true);
    return result;
}

/* pwrite を使うのは、カウンターの保存だけ。鍵とフォルダの fsync は、前に pwrite がないので数えない。
 * 保存は番号ごとに別のスレッドなので、始まりの時刻もスレッドごとに持つ */
static _Thread_local uint64_t SaveStart = 0U;

ssize_t __wrap_pwrite(int file, const void *data, size_t length, off_t offset)
{
    SaveStart = Now();
    return __real_pwrite(file, data, length, offset);
}

int __wrap_fsync(int file)
{
    const int result = __real_fsync(file);

    if (SaveStart != 0U)
    {
        Finish((uint32_t)PROBE_SAVE_COUNTER, SaveStart, true);
        SaveStart = 0U;
    }
    else
    {
        /* 鍵か、フォルダの確定 */
    }
    return result;
}

/* ---- 始まりと終わり ---- */
__attribute__((constructor)) static void MeasureEmpty(void)
{
    for (uint32_t i = 0U; i < EMPTY_CALLS; i++)
    {
        Finish((uint32_t)PROBE_EMPTY, Now(), true);
    }
}

/* 裏の処理は EcuM_Run の終わりで止まっているので、配列はもう変わらない */
__attribute__((destructor)) static void WriteRecord(void)
{
    const char *const path = getenv("VECU_TIMING_FILE");
    FILE *const file = (path != NULL) ? fopen(path, "w") : NULL;
    const uint32_t total = atomic_load(&CallCount);
    const uint32_t count = (total < MAX_CALLS) ? total : MAX_CALLS;

    if (file != NULL)
    {
        /* 途中で書けなくなると終わりの行が残らないので、読む側が気づく */
        (void)fprintf(file, "timing 1 %u\n", (unsigned int)(total - count));
        for (uint32_t i = 0U; i < count; i++)
        {
            char name[NAME_LENGTH];

            NameOf(Calls[i].probe, name);
            (void)fprintf(file, "%s %" PRIu64 " %d\n", name, Calls[i].ns, Calls[i].worked ? 1 : 0);
        }
        (void)fprintf(file, "end %u\n", (unsigned int)count);
        (void)fclose(file); /* 同上 */
    }
    else
    {
        /* 書く所がない。読む側は、ファイルがないので気づく */
    }
}
