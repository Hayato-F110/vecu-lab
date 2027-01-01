/* カウンターの保存の単体テスト（SWR-013・SWR-014・SWR-024・SWR-046）。差し替えは nvm_bench.h */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include "NvM.h"
#include "Std_Types.h"
#include "nvm_bench.h"
#include "unity.h"

#define WRITE_STEP (2U) /* 欄を書く呼び出しの番号。1番は、開くだけ */
#define OTHER (8U)
#define FIRST_AT (0)        /* 1つ目の欄が始まる位置 */
#define RECORD_LENGTH (16U) /* 1つの欄：番号と、その全ビットを反転した値 */
#define RECORD_BITS (128U)
#define RECORD_WORDS (2U)
#define LAST_WAIT (5000U) /* 5秒 */
#define WAIT_US (1000U)
#define OWNER_ONLY (0600)
#define CREATE (577)
/* 2つの欄に入れておく値と、そのあとに書く値 */
#define OLDER (5U)
#define NEWER (9U)
#define NEXT (10U)
#define AFTER_NEXT (11U)
#define SLOT_STEPS (4U)      /* 欄を1つ書くときに OS を呼ぶ回数：開く・書く・確定する・閉じる */
#define BOTH_SLOT_STEPS (8U) /* 欄を2つ書くとき */
#define WRONG_LENGTHS (5U)
/* 裏で進む保存に使う値 */
#define HELD (77U)
#define IGNORED (78U)
#define FIRST_OF_MANY (80U)
#define AFTER_MANY (280U)
#define LAST (300U)
#define PATH_LENGTH (128U)

_Static_assert(CREATE == (O_WRONLY | O_CREAT | O_TRUNC), "CREATE の値");

static void WriteSlots(uint64_t first, uint64_t second);
static uint64_t SlotValue(off_t offset);
static uint64_t Stored(void);
static void SaveArmed(uint64_t value, uint8_t both, NvM_Status expected);
static void FailAndSaveAgain(uint32_t step, uint8_t both);
static void RequestNext(void);
static void ExpectDone(uint16_t blockId);
static void SWR013_missing_block_is_factory_state(void);
static void SWR013_missing_folder_is_an_error(void);
static void SWR013_unreadable_file_is_not_factory_state(void);
static void SWR013_write_also_syncs_folder(void);
static void SWR013_folder_sync_failure_is_reported(void);
static void SWR013_reads_larger_valid_slot(void);
static void SWR013_wrong_file_length_is_an_error(void);
static void SWR013_start_value_is_in_both_slots(void);
static void SWR013_overwrites_older_slot_in_order(void);
static void SWR014_both_slots_survive_one_broken_slot(void);
static void SWR013_failure_at_every_step_keeps_a_valid_slot(void);
static void SWR013_stop_at_every_step_leaves_old_or_new(void);
static void SWR024_saves_in_background_independently(void);
static void SWR046_does_not_write_through_link(void);
static void SWR046_pipe_is_not_factory_state(void);
static void RunAll(void);

void setUp(void)
{
    Bench_Reset();
}

void tearDown(void)
{
    Disarm();
}

static void SWR013_missing_block_is_factory_state(void)
{
    static uint64_t value;

    value = 0U;
    TEST_ASSERT_EQUAL_UINT8(E_NO_DATA, NvM_ReadCounter(BLOCK, &value));
}

static void SWR013_missing_folder_is_an_error(void)
{
    static uint64_t value;

    value = 0U;
    TEST_ASSERT_EQUAL_INT(0, setenv("VECU_NVM_DIR", "/tmp/nvm_no_such_folder", 1));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_ReadCounter(BLOCK, &value));
}

/* あるのに読めないファイルを、工場出荷の状態（カウンター 0）とみなすと、再送を受け入れてしまう */
static void SWR013_unreadable_file_is_not_factory_state(void)
{
    static uint64_t value;

    value = 0U;
    Bench_SetFailAt(1U);
    Arm();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_ReadCounter(BLOCK, &value));
}

static void SWR013_write_also_syncs_folder(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteCounter(BLOCK, NEWER));
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_FolderSyncs());
    TEST_ASSERT_EQUAL_UINT64(NEWER, Stored());
}

static void SWR013_folder_sync_failure_is_reported(void)
{
    Bench_SetFolderSyncFails(TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_WriteCounter(BLOCK, NEXT));
}

/* ---- 2つの欄（SWR-013） ---- */

/* 仕様の形：0 と 4096 バイト目に、値とその反転。NvM の部品を使わずに書く */
static void WriteSlots(uint64_t first, uint64_t second)
{
    static uint64_t record[RECORD_WORDS];
    const char *path;
    ssize_t written;
    int file;

    path = Bench_CounterPath();
    file = open(path, CREATE, OWNER_ONLY);
    record[0] = first;
    record[1] = ~first;
    written = pwrite(file, record, RECORD_LENGTH, FIRST_AT);
    TEST_ASSERT_EQUAL_INT64(RECORD_LENGTH, written);
    record[0] = second;
    record[1] = ~second;
    written = pwrite(file, record, RECORD_LENGTH, SECOND_AT);
    TEST_ASSERT_EQUAL_INT64(RECORD_LENGTH, written);
    (void)close(file); /* 書けたかは、次に読む側で確かめる */
}

static uint64_t SlotValue(off_t offset)
{
    static uint64_t record[RECORD_WORDS];
    const char *path;
    ssize_t length;
    uint64_t result;
    int file;

    path = Bench_CounterPath();
    file = open(path, O_RDONLY);
    length = pread(file, record, RECORD_LENGTH, offset);
    (void)close(file); /* 読むだけなので、失う内容はない */
    TEST_ASSERT_EQUAL_INT64(RECORD_LENGTH, length);
    TEST_ASSERT_EQUAL_UINT64(~record[1], record[0]);
    result = record[0];
    return result;
}

static uint64_t Stored(void)
{
    static uint64_t value;

    value = 0U;
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_ReadCounter(BLOCK, &value));
    return value;
}

static void SWR013_reads_larger_valid_slot(void)
{
    static uint64_t value;
    const char *path;
    uint32_t bit;

    value = 0U;
    path = Bench_CounterPath();
    WriteSlots(OLDER, NEWER);
    TEST_ASSERT_EQUAL_UINT64(NEWER, Stored());
    WriteSlots(NEWER, OLDER);
    TEST_ASSERT_EQUAL_UINT64(NEWER, Stored());
    for (bit = 0U; bit < RECORD_BITS; bit++)
    {
        WriteSlots(NEWER, OLDER);
        Bench_FlipBit(path, FIRST_AT, bit);
        TEST_ASSERT_EQUAL_UINT64(OLDER, Stored()); /* 壊れた欄は使わない */
        Bench_FlipBit(path, SECOND_AT, bit);
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_ReadCounter(BLOCK, &value));
    }
}

static void SWR013_wrong_file_length_is_an_error(void)
{
    /* 16：欄が1つだけの長さ */
    static const off_t lengths[WRONG_LENGTHS] = {0, 16, SECOND_AT, COUNTER_FILE_LENGTH - 1,
                                                 COUNTER_FILE_LENGTH + 1};
    static uint64_t value;
    const char *path;
    uint32_t i;

    value = 0U;
    path = Bench_CounterPath();
    for (i = 0U; i < WRONG_LENGTHS; i++)
    {
        WriteSlots(OLDER, NEWER);
        TEST_ASSERT_EQUAL_INT(0, truncate(path, lengths[i]));
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_ReadCounter(BLOCK, &value));
    }
}

static void SWR013_start_value_is_in_both_slots(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteCounter(BLOCK, NEXT));
    TEST_ASSERT_EQUAL_UINT64(NEXT, SlotValue(FIRST_AT));
    TEST_ASSERT_EQUAL_UINT64(NEXT, SlotValue(SECOND_AT));
}

/* 数えながら保存を頼み、終わりの結果を確かめる */
static void SaveArmed(uint64_t value, uint8_t both, NvM_Status expected)
{
    NvM_Status status;

    Arm();
    NvM_RequestCounter(BLOCK, value, both);
    Disarm();
    status = NvM_GetStatus(BLOCK);
    TEST_ASSERT_EQUAL_INT(expected, status);
}

/* 新しいほうの欄は残し、古いほうに上書きする */
static void SWR013_overwrites_older_slot_in_order(void)
{
    WriteSlots(OLDER, NEWER);
    TEST_ASSERT_EQUAL_UINT64(NEWER, Stored());
    SaveArmed(NEXT, FALSE, NVM_DONE);
    TEST_ASSERT_EQUAL_STRING("open:ファイル pwrite:0 fsync:ファイル close:ファイル ", Bench_Calls());
    NvM_RequestCounter(BLOCK, AFTER_NEXT, FALSE);
    TEST_ASSERT_EQUAL_UINT64(NEXT, SlotValue(FIRST_AT));
    TEST_ASSERT_EQUAL_UINT64(AFTER_NEXT, SlotValue(SECOND_AT));
}

static void SWR014_both_slots_survive_one_broken_slot(void)
{
    const char *path;

    path = Bench_CounterPath();
    WriteSlots(OLDER, NEWER);
    TEST_ASSERT_EQUAL_UINT64(NEWER, Stored());
    SaveArmed(NEXT, TRUE, NVM_DONE);
    TEST_ASSERT_EQUAL_STRING("open:ファイル pwrite:0 fsync:ファイル close:ファイル "
                             "open:ファイル pwrite:1 fsync:ファイル close:ファイル ",
                             Bench_Calls());
    Bench_FlipBit(path, FIRST_AT, 3U);
    TEST_ASSERT_EQUAL_UINT64(NEXT, Stored());
}

/* step で失敗しても知らせ、確かな値が残る。もう一度頼むと、同じ欄に書き直す */
static void FailAndSaveAgain(uint32_t step, uint8_t both)
{
    WriteSlots(NEWER, OLDER);
    TEST_ASSERT_EQUAL_UINT64(NEWER, Stored());
    Bench_SetFailAt(step);
    SaveArmed(NEXT, both, NVM_FAILED);
    if (step <= SLOT_STEPS)
    {
        TEST_ASSERT_EQUAL_UINT64(NEWER, SlotValue(FIRST_AT));
        SaveArmed(NEXT, both, NVM_FAILED); /* 続けて失敗しても、確かな欄には書かない */
        TEST_ASSERT_EQUAL_UINT64(NEWER, SlotValue(FIRST_AT));
    }
    else
    {
        /* 1つ目の欄は、もう新しい値になっている */
    }
    NvM_RequestCounter(BLOCK, AFTER_NEXT, both);
    TEST_ASSERT_EQUAL_INT(NVM_DONE, NvM_GetStatus(BLOCK));
    TEST_ASSERT_EQUAL_UINT64(AFTER_NEXT, Stored());
}

static void SWR013_failure_at_every_step_keeps_a_valid_slot(void)
{
    uint32_t step;

    for (step = 1U; step <= SLOT_STEPS; step++)
    {
        FailAndSaveAgain(step, FALSE);
    }
    for (step = 1U; step <= BOTH_SLOT_STEPS; step++)
    {
        FailAndSaveAgain(step, TRUE);
    }
}

static void RequestNext(void)
{
    NvM_RequestCounter(BLOCK, NEXT, FALSE);
}

void Bench_ActInChild(void)
{
    RequestNext();
}

static void SWR013_stop_at_every_step_leaves_old_or_new(void)
{
    uint32_t step;

    for (step = 1U; step <= SLOT_STEPS; step++)
    {
        WriteSlots(NEWER, OLDER);
        TEST_ASSERT_EQUAL_UINT64(NEWER, Stored());
        Bench_SetStopAfter(step);
        Bench_StopInChild();
        if (step < WRITE_STEP)
        {
            TEST_ASSERT_EQUAL_UINT64(NEWER, Stored()); /* 開いただけで、まだ書いていない */
        }
        else
        {
            TEST_ASSERT_EQUAL_UINT64(NEXT, Stored());
        }
    }
    WriteSlots(NEWER, OLDER);
    TEST_ASSERT_EQUAL_UINT64(NEWER, Stored());
    Bench_SetStopAfter(NO_STEP);
    Bench_SetHalfWrite(TRUE);
    Bench_StopInChild();
    TEST_ASSERT_EQUAL_UINT64(NEWER, Stored());
}

/* ---- 裏で進む保存（SWR-024） ---- */

static void ExpectDone(uint16_t blockId)
{
    uint32_t i;
    NvM_Status status;

    status = NVM_BUSY;
    for (i = 0U; i < LAST_WAIT; i++)
    {
        status = NvM_GetStatus(blockId);
        if (status == NVM_BUSY)
        {
            (void)usleep(WAIT_US); /* 早く起きても、待つ条件を見直す */
        }
        else
        {
            /* もう待たない */
        }
    }
    TEST_ASSERT_EQUAL_INT(NVM_DONE, status);
}

static void SWR024_saves_in_background_independently(void)
{
    static uint64_t value;
    uint32_t i;

    value = 0U;
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteCounter(BLOCK, 1U));
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteCounter(OTHER, 1U));
    TEST_ASSERT_EQUAL_UINT64(1U, Stored());
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_ReadCounter(OTHER, &value));
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_Start());
    Bench_Hold(HELD);
    NvM_RequestCounter(BLOCK, HELD, TRUE); /* 待たずに戻る */
    TEST_ASSERT_EQUAL_INT(NVM_BUSY, NvM_GetStatus(BLOCK));
    NvM_RequestCounter(BLOCK, IGNORED, TRUE); /* 途中の保存の値を変えない */
    NvM_RequestCounter(OTHER, 2U, FALSE);     /* 別のメッセージの保存は、待たされない */
    ExpectDone(OTHER);
    TEST_ASSERT_EQUAL_INT(NVM_BUSY, NvM_GetStatus(BLOCK));
    Bench_Release();
    ExpectDone(BLOCK);
    TEST_ASSERT_EQUAL_UINT64(HELD, SlotValue(FIRST_AT));
    TEST_ASSERT_EQUAL_UINT64(HELD, SlotValue(SECOND_AT));
    for (i = FIRST_OF_MANY; i < AFTER_MANY; i++)
    {
        NvM_RequestCounter(BLOCK, i, FALSE);
        ExpectDone(BLOCK);
    }
    /* 頼まれた保存を終えてから止まる。
     * 裏の処理が合図より先に終えると、残して止まる誤りが見えないので、待たせる */
    Bench_WakeLate();
    NvM_RequestCounter(BLOCK, LAST, FALSE);
    NvM_Stop();
    TEST_ASSERT_EQUAL_INT(NVM_DONE, NvM_GetStatus(BLOCK));
    TEST_ASSERT_EQUAL_UINT64(LAST, Stored());
}

/* 工場出荷の状態とみなすと、カウンターが 0 に戻り、再送を受け入れる */
static void SWR046_pipe_is_not_factory_state(void)
{
    static uint64_t value;
    const char *path;

    value = 0U;
    path = Bench_CounterPath();
    WriteSlots(NEWER, OLDER);
    TEST_ASSERT_EQUAL_INT(0, unlink(path));
    TEST_ASSERT_EQUAL_UINT8(E_NO_DATA, NvM_ReadCounter(BLOCK, &value));
    TEST_ASSERT_EQUAL_INT(0, mkfifo(path, OWNER_ONLY));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_ReadCounter(BLOCK, &value));
    TEST_ASSERT_EQUAL_INT(0, unlink(path));
    WriteSlots(NEWER, OLDER);
    TEST_ASSERT_EQUAL_UINT64(NEWER, Stored());
}

/* 動いている間に、保存先が別のファイルへのリンクや、名前付きパイプに替わった */
static void SWR046_does_not_write_through_link(void)
{
    static char target[PATH_LENGTH];
    const char *path;
    const char *folder;
    int length;

    WriteSlots(NEWER, OLDER);
    TEST_ASSERT_EQUAL_UINT64(NEWER, Stored());
    path = Bench_CounterPath();
    folder = Bench_Folder();
    length = snprintf(target, PATH_LENGTH, "%s/target", folder);
    TEST_ASSERT_GREATER_THAN_INT(0, length);
    TEST_ASSERT_EQUAL_INT(0, rename(path, target));
    TEST_ASSERT_EQUAL_INT(0, symlink(target, path));
    RequestNext();
    TEST_ASSERT_EQUAL_INT(NVM_FAILED, NvM_GetStatus(BLOCK));
    TEST_ASSERT_EQUAL_INT(0, unlink(path));
    TEST_ASSERT_EQUAL_INT(0, mkfifo(path, OWNER_ONLY));
    RequestNext();
    TEST_ASSERT_EQUAL_INT(NVM_FAILED, NvM_GetStatus(BLOCK));
    TEST_ASSERT_EQUAL_INT(0, unlink(path));
    TEST_ASSERT_EQUAL_INT(0, rename(target, path));
    TEST_ASSERT_EQUAL_UINT64(NEWER, SlotValue(FIRST_AT));
    TEST_ASSERT_EQUAL_UINT64(OLDER, SlotValue(SECOND_AT));
    RequestNext(); /* ふつうのファイルに戻れば、保存できる */
    TEST_ASSERT_EQUAL_UINT64(NEXT, Stored());
}

static void RunAll(void)
{
    UNITY_BEGIN();
    RUN_TEST(SWR013_missing_block_is_factory_state);
    RUN_TEST(SWR013_missing_folder_is_an_error);
    RUN_TEST(SWR013_unreadable_file_is_not_factory_state);
    RUN_TEST(SWR013_write_also_syncs_folder);
    RUN_TEST(SWR013_folder_sync_failure_is_reported);
    RUN_TEST(SWR013_reads_larger_valid_slot);
    RUN_TEST(SWR013_wrong_file_length_is_an_error);
    RUN_TEST(SWR013_start_value_is_in_both_slots);
    RUN_TEST(SWR013_overwrites_older_slot_in_order);
    RUN_TEST(SWR014_both_slots_survive_one_broken_slot);
    RUN_TEST(SWR013_failure_at_every_step_keeps_a_valid_slot);
    RUN_TEST(SWR013_stop_at_every_step_leaves_old_or_new);
    RUN_TEST(SWR024_saves_in_background_independently);
    RUN_TEST(SWR046_does_not_write_through_link);
    RUN_TEST(SWR046_pipe_is_not_factory_state);
}

int main(void)
{
    int failed;
    Std_ReturnType prepared;

    failed = EXIT_FAILURE;
    prepared = Bench_Prepare();
    if (prepared == E_OK)
    {
        RunAll();
        failed = UNITY_END();
    }
    else
    {
        (void)fputs("仮のフォルダを作れない\n", stderr); /* 終わりの番号でも分かる */
    }
    return failed;
}
