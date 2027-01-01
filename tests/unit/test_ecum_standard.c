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
#define NULL_NAME ("/dev/null")
#define NO_OPTIONS (0)
#define WORKED (0)      /* fstat・close の、成功したときの値 */
#define NEW_PROCESS (0) /* fork の結果：分けた、新しいほう */

static uint8_t IsChosen(uint32_t closed, uint32_t number);
static uint8_t IsOpenAsBefore(uint32_t number);
static uint8_t IsNull(uint32_t number);
static uint8_t LooksRight(uint32_t closed);
static uint8_t Close(uint32_t closed);
static uint32_t TryInChild(uint32_t closed);
static void SWR045_closed_numbers_become_dev_null(void);

static struct stat Before[NUMBER_COUNT];
static struct stat After[NUMBER_COUNT];
static struct stat NullDevice;

void setUp(void)
{
}

void tearDown(void)
{
}

/* closed の小さい桁から順に、0番・1番・2番を閉じる */
static uint8_t IsChosen(uint32_t closed, uint32_t number)
{
    uint32_t bits;
    uint8_t chosen;

    bits = (closed >> number) & 1U;
    if (bits != NO_BITS)
    {
        chosen = TRUE;
    }
    else
    {
        chosen = FALSE;
    }
    return chosen;
}

/* 開いていた番号は、前と同じファイルのままか */
static uint8_t IsOpenAsBefore(uint32_t number)
{
    uint8_t same;

    if ((After[number].st_dev == Before[number].st_dev) && (After[number].st_ino == Before[number].st_ino))
    {
        same = TRUE;
    }
    else
    {
        same = FALSE;
    }
    return same;
}

static uint8_t IsNull(uint32_t number)
{
    uint32_t kind;
    uint8_t null;

    kind = (uint32_t)After[number].st_mode & (uint32_t)S_IFMT;
    if ((kind == S_IFCHR) && (After[number].st_rdev == NullDevice.st_rdev))
    {
        null = TRUE;
    }
    else
    {
        null = FALSE;
    }
    return null;
}

static uint8_t LooksRight(uint32_t closed)
{
    uint32_t i;
    uint8_t ok;
    int error;
    uint8_t isClosed;
    uint8_t same;

    ok = TRUE;
    for (i = 0U; i < NUMBER_COUNT; i++)
    {
        error = fstat((int)i, &After[i]);
        isClosed = IsChosen(closed, i);
        if (isClosed == TRUE)
        {
            same = IsNull(i);
        }
        else
        {
            same = IsOpenAsBefore(i);
        }
        if ((ok == TRUE) && (same == TRUE) && (error == WORKED))
        {
            ok = TRUE;
        }
        else
        {
            ok = FALSE;
        }
    }
    return ok;
}

static uint8_t Close(uint32_t closed)
{
    uint32_t i;
    uint8_t ok;
    int error;
    uint8_t isClosed;

    ok = TRUE;
    for (i = 0U; i < NUMBER_COUNT; i++)
    {
        error = fstat((int)i, &Before[i]);
        isClosed = IsChosen(closed, i);
        if ((ok == TRUE) && (error == WORKED))
        {
            ok = TRUE;
        }
        else
        {
            ok = FALSE;
        }
        if (isClosed == TRUE)
        {
            error = close((int)i);
            if ((ok == TRUE) && (error == WORKED))
            {
                ok = TRUE;
            }
            else
            {
                ok = FALSE;
            }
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
    uint8_t isClosed;
    uint8_t isFilled;
    uint8_t isRight;
    uint8_t ok;
    uint32_t code;

    isClosed = Close(closed);
    isFilled = EcuMStandard_Fill();
    isRight = LooksRight(closed);
    if ((isClosed == TRUE) && (isFilled == TRUE) && (isRight == TRUE))
    {
        ok = TRUE;
    }
    else
    {
        ok = FALSE;
    }
    code = EXIT_FAILURE;
    if (ok == TRUE)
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
    pid_t child;
    uint32_t code;

    TEST_ASSERT_EQUAL_INT(0, stat(NULL_NAME, &NullDevice));
    for (closed = 0U; closed < COMBINATIONS; closed++)
    {
        child = fork();
        TEST_ASSERT_GREATER_OR_EQUAL_INT(NEW_PROCESS, child);
        if (child == NEW_PROCESS)
        {
            code = TryInChild(closed);
            _exit((int)code); /* 親のテストの後始末を、ここでは動かさない */
        }
        else
        {
            status = -1;
            TEST_ASSERT_EQUAL_INT(child, waitpid(child, &status, NO_OPTIONS));
            TEST_ASSERT_EQUAL_INT_MESSAGE(0, status, "閉じた番号が /dev/null にならない");
        }
    }
    status = 0;
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(SWR045_closed_numbers_become_dev_null);
    failed = UNITY_END();
    return failed;
}
