/* 標準入力・標準出力・標準エラーが閉じたまま起動したときの守りの単体テスト（SWR-045）。
 * 番号を閉じるとテストの出力もなくなるので、別のプロセスで試し、終わりの番号で結果を受け取る */
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "EcuM_Standard.h"
#include "Std_Types.h"
#include "unity.h"

#define NUMBER_COUNT (3U)
#define COMBINATIONS (8U) /* 3つの番号の、閉じる・閉じないの組み合わせ */

static struct stat Before[NUMBER_COUNT];
static struct stat After[NUMBER_COUNT];
static struct stat NullDevice;

static bool IsChosen(uint32_t closed, uint32_t number);
static bool IsOpenAsBefore(uint32_t number);
static bool IsNull(uint32_t number);
static bool LooksRight(uint32_t closed);
static bool Close(uint32_t closed);
static uint32_t TryInChild(uint32_t closed);
static void SWR045_closed_numbers_become_dev_null(void);

void setUp(void)
{
}

void tearDown(void)
{
}

/* closed の小さい桁から順に、0番・1番・2番を閉じる */
static bool IsChosen(uint32_t closed, uint32_t number)
{
    uint32_t bits;
    bool chosen;

    bits = closed >> number;
    chosen = ((bits & 1U) != 0U);
    return chosen;
}

/* 開いていた番号は、前と同じファイルのままか */
static bool IsOpenAsBefore(uint32_t number)
{
    bool same;

    same = (After[number].st_dev == Before[number].st_dev) && (After[number].st_ino == Before[number].st_ino);
    return same;
}

static bool IsNull(uint32_t number)
{
    bool null;

    null = S_ISCHR(After[number].st_mode) && (After[number].st_rdev == NullDevice.st_rdev);
    return null;
}

static bool LooksRight(uint32_t closed)
{
    uint32_t i;
    bool ok;

    ok = true;
    for (i = 0U; i < NUMBER_COUNT; i++)
    {
        int error;
        bool isClosed;
        bool same;

        error = fstat((int)i, &After[i]);
        isClosed = IsChosen(closed, i);
        if (isClosed == true)
        {
            same = IsNull(i);
        }
        else
        {
            same = IsOpenAsBefore(i);
        }
        ok = ok && same && (error == 0);
    }
    return ok;
}

static bool Close(uint32_t closed)
{
    uint32_t i;
    bool ok;

    ok = true;
    for (i = 0U; i < NUMBER_COUNT; i++)
    {
        int error;
        bool isClosed;

        error = fstat((int)i, &Before[i]);
        isClosed = IsChosen(closed, i);
        ok = ok && (error == 0);
        if (isClosed == true)
        {
            error = close((int)i);
            ok = ok && (error == 0);
        }
        else
        {
            /* 開いたままにする */
        }
    }
    return ok;
}

/* 別のプロセスの中で、番号を閉じてから呼ぶ。終わりの番号を返す */
static uint32_t TryInChild(uint32_t closed)
{
    bool isClosed;
    bool isFilled;
    bool isRight;
    bool ok;
    uint32_t code;

    isClosed = Close(closed);
    isFilled = EcuMStandard_Fill();
    isRight = LooksRight(closed);
    ok = isClosed && isFilled && isRight;
    code = EXIT_FAILURE;
    if (ok == true)
    {
        code = EXIT_SUCCESS;
    }
    else
    {
        /* 親が落とす */
    }
    return code;
}

static void SWR045_closed_numbers_become_dev_null(void)
{
    static int status;
    uint32_t closed;

    TEST_ASSERT_EQUAL_INT(0, stat("/dev/null", &NullDevice));
    for (closed = 0U; closed < COMBINATIONS; closed++)
    {
        pid_t child;

        child = fork();
        TEST_ASSERT_TRUE(child >= 0);
        if (child == 0)
        {
            uint32_t code;

            code = TryInChild(closed);
            _exit((int)code); /* 親のテストの後始末を、ここでは動かさない */
        }
        else
        {
            status = -1;
            TEST_ASSERT_EQUAL_INT(child, waitpid(child, &status, 0));
            TEST_ASSERT_EQUAL_INT_MESSAGE(0, status, "閉じた番号が /dev/null にならない");
        }
    }
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(SWR045_closed_numbers_become_dev_null);
    failed = UNITY_END();
    return failed;
}
