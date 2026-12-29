/* 標準出力への書き出し：途中までしか書けなかった行の残りを書くことと、書けないときにあきらめること（SWR-044）。
 * パイプでは途中で切れないので、動かす試験（tests/integration/test_output.py）では起こせない */
#include <string.h>

#include <sys/types.h>
#include <unistd.h>

#include "../../bsw/platform/EcuM_Output.h"
#include "Bsw_Cfg.h"
#include "Os.h"
#include "Std_Types.h"
#include "count.h"
#include "unity.h"

#define WRITTEN_LENGTH (64U)
#define PART (3U)
#define NO_LIMIT (100U)
#define TICK (1234U)
#define ONE_PART_AND_FAILURE (2U) /* 1回書けて、次に失敗するときの回数 */

static char Written[WRITTEN_LENGTH]; /* 書けた文字 */
static size_t WrittenLength;
static uint32_t Calls;
static uint32_t FailFrom; /* この回数まで書けて、次から失敗する */
static bool Breaks;       /* 失敗のしかた：true なら -1、false なら 0 を返す */

const Bsw_EcuConfig Bsw_Ecu = {.name = "ecu_x"};
const char *const Bsw_IoNames[1] = {"door"};

uint32_t Os_GetTick(void)
{
    static uint32_t tick; /* いつも 0 */

    return tick;
}

ssize_t __wrap_write(int file, const void *data, size_t length);
static void Keep(const char *data, size_t size);

/* 書けた文字を、前の続きに足す */
static void Keep(const char *data, size_t size)
{
    size_t i;

    TEST_ASSERT_NOT_NULL(data);
    for (i = 0U; i < size; i++)
    {
        TEST_ASSERT_TRUE(WrittenLength < (WRITTEN_LENGTH - 1U));
        if (WrittenLength < WRITTEN_LENGTH)
        {
            Written[WrittenLength] = data[i];
            WrittenLength++;
        }
        else
        {
            /* 起きない。上で落とす */
        }
    }
}

/* 1回に3文字までしか書けない口。端末は、書き出しの途中で合図が来ると、書けた分だけの長さを返す */
ssize_t __wrap_write(int file, const void *data, size_t length)
{
    ssize_t result;
    size_t size;

    TEST_ASSERT_EQUAL_INT(STDOUT_FILENO, file);
    TEST_ASSERT_NOT_NULL(data);
    TEST_ASSERT_TRUE(Calls < NO_LIMIT);
    result = 0;
    if (Calls < FailFrom)
    {
        size = length;
        if (size > PART)
        {
            size = PART;
        }
        else
        {
            /* 残りを全部書ける */
        }
        Keep(data, size);
        result = (ssize_t)size;
    }
    else if (Breaks == true)
    {
        result = -1;
    }
    else
    {
        /* 失敗ではないが、1文字も書けない */
    }
    Count_Up(&Calls);
    return result;
}

void setUp(void)
{
    (void)memset(Written, 0, WRITTEN_LENGTH);
    WrittenLength = 0U;
    Calls = 0U;
    FailFrom = NO_LIMIT;
    Breaks = true;
}

void tearDown(void)
{
}

static void SWR044_writes_the_rest_of_a_cut_line(void);
static void SWR044_gives_up_when_output_fails(void);
static void SWR044_gives_up_when_nothing_is_written(void);

static void SWR044_writes_the_rest_of_a_cut_line(void)
{
    EcuMOutput_Done(TICK);
    EcuMOutput_Ready();
    TEST_ASSERT_EQUAL_STRING("done 1234\nready\n", Written);
}

/* 書けない出力を待ち続けると、施錠が止まる */
static void SWR044_gives_up_when_output_fails(void)
{
    FailFrom = 1U;
    EcuMOutput_Done(TICK);
    TEST_ASSERT_EQUAL_UINT32(ONE_PART_AND_FAILURE, Calls);
    TEST_ASSERT_EQUAL_STRING("don", Written);
}

static void SWR044_gives_up_when_nothing_is_written(void)
{
    FailFrom = 0U;
    Breaks = false;
    EcuMOutput_Done(TICK);
    TEST_ASSERT_EQUAL_UINT32(1U, Calls);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(SWR044_writes_the_rest_of_a_cut_line);
    RUN_TEST(SWR044_gives_up_when_output_fails);
    RUN_TEST(SWR044_gives_up_when_nothing_is_written);
    failed = UNITY_END();
    return failed;
}
