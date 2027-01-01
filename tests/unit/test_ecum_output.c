/* 標準出力への書き出し（SWR-044）：途中までしか書けなかった行の残りを書くこと、書けないときにあきらめること、
 * 書けなかった出力の値を出し直すこと。途中で切れる行は、パイプでは起きないので、動かす試験では起こせない */
#include <string.h>

#include <sys/types.h>
#include <unistd.h>

#include "../../bsw/platform/EcuM_Output.h"
#include "Bsw_Cfg.h"
#include "Dem.h"
#include "IoHwAb.h"
#include "Os.h"
#include "Std_Types.h"
#include "count.h"
#include "unity.h"

#define WRITTEN_LENGTH (128U)
#define PART (3U)
#define NO_LIMIT (100U)
#define TICK (1234U)
#define ONE_PART_AND_FAILURE (2U) /* 1回書けて、次に失敗するときの回数 */
#define DOOR (0U)
#define LOCK (1U)
#define ONCE (2U) /* 書けなければ捨てる出力（錠への指示） */
#define IO_COUNT (3U)
#define TICK_MS (10U)
#define SHORT_LINE (8U) /* done の行は入り、io の行は入らない長さ */
#define FIRST_TICK (10U)
#define SECOND_TICK (20U)
#define LATE_TICK (30U)
#define BEFORE_500_MS (59U) /* FIRST_TICK から 490 ms */
#define AT_500_MS (60U)
#define VALUE_OFF (0U)
#define VALUE_ON (1U)
#define EVENT_NAME ("EVENT")
#define SOURCE_NAME ("source")

ssize_t __wrap_write(int file, const void *data, size_t length);
static void Keep(const char *data, size_t size);

static void SWR044_writes_the_rest_of_a_cut_line(void);
static void SWR044_gives_up_when_output_fails(void);
static void SWR044_gives_up_when_nothing_is_written(void);
static void SWR044_sends_only_the_latest_value(void);
static void SWR044_forgets_the_old_value_when_a_new_one_is_sent(void);
static void SWR044_records_wait_for_the_value(void);
static void SWR044_sends_a_cut_value_again(void);
static void SWR044_does_not_repeat_a_sent_value(void);
static void SWR044_stops_at_the_first_failure(void);
static void SWR044_keeps_each_output(void);
static void SWR044_refused_output_is_not_kept(void);
static void SWR044_untried_output_is_not_kept(void);
static void SWR044_space_is_kept_for_refused_output(void);
static void SWR044_space_is_given_back_when_written(void);
static void Decide(uint8_t ioIndex, uint8_t value, uint32_t tick);

static char Written[WRITTEN_LENGTH]; /* 書けた文字 */
static size_t WrittenLength;
static uint32_t Calls;
static uint32_t FailFrom; /* この回数まで書けて、次から失敗する */
static uint8_t Breaks;    /* 失敗のしかた：TRUE なら -1、FALSE なら 0 を返す */
static size_t PartLength; /* 1回に書ける長さ */
static size_t Room;       /* これより長い行は、1文字も書けない */
static uint32_t CurrentTick;

const Bsw_EcuConfig Bsw_Ecu = {.name = "ecu_x", .tickMs = TICK_MS, .ioCount = IO_COUNT};
const char *const Bsw_IoNames[IO_COUNT] = {"door", "lock", "once"};
const uint8_t Bsw_IoKeepsLast[IO_COUNT] = {TRUE, TRUE, FALSE};

uint32_t Os_GetTick(void)
{
    return CurrentTick;
}

/* 書けた文字を、前の続きに足す */
static void Keep(const char *data, size_t size)
{
    size_t i;

    TEST_ASSERT_NOT_NULL(data);
    for (i = 0U; i < size; i++)
    {
        TEST_ASSERT_LESS_THAN_size_t(WRITTEN_LENGTH - 1U, WrittenLength);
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

/* 1回に PartLength 文字までしか書けない口。端末は、書き出しの途中で合図が来ると、書けた分だけの長さを返す */
ssize_t __wrap_write(int file, const void *data, size_t length)
{
    ssize_t result;
    size_t size;

    TEST_ASSERT_EQUAL_INT(STDOUT_FILENO, file);
    TEST_ASSERT_NOT_NULL(data);
    TEST_ASSERT_LESS_THAN_UINT32(NO_LIMIT, Calls);
    result = 0;
    if ((Calls < FailFrom) && (length <= Room))
    {
        size = length;
        if (size > PartLength)
        {
            size = PartLength;
        }
        else
        {
            /* 残りを全部書ける */
        }
        Keep(data, size);
        result = (ssize_t)size;
    }
    else if (Breaks == TRUE)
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
    Std_ReturnType result;

    explicit_bzero(Written, WRITTEN_LENGTH);
    WrittenLength = 0U;
    Calls = 0U;
    FailFrom = NO_LIMIT;
    Breaks = TRUE;
    PartLength = WRITTEN_LENGTH;
    Room = WRITTEN_LENGTH;
    CurrentTick = 0U;
    result = EcuMOutput_Init(); /* 前のテストで書けなかった値を忘れる */
    TEST_ASSERT_EQUAL(E_OK, result);
}

void tearDown(void)
{
}

static void SWR044_writes_the_rest_of_a_cut_line(void)
{
    PartLength = PART;
    EcuMOutput_Done(TICK);
    EcuMOutput_Ready();
    TEST_ASSERT_EQUAL_STRING("done 1234\nready\n", Written);
}

/* 書けない出力を待ち続けると、施錠が止まる */
static void SWR044_gives_up_when_output_fails(void)
{
    PartLength = PART;
    FailFrom = 1U;
    EcuMOutput_Done(TICK);
    TEST_ASSERT_EQUAL_UINT32(ONE_PART_AND_FAILURE, Calls);
    TEST_ASSERT_EQUAL_STRING("don", Written);
}

static void SWR044_gives_up_when_nothing_is_written(void)
{
    FailFrom = 0U;
    Breaks = FALSE;
    EcuMOutput_Done(TICK);
    TEST_ASSERT_EQUAL_UINT32(1U, Calls);
}

/* tick の時に、io の値を決める */
static void Decide(uint8_t ioIndex, uint8_t value, uint32_t tick)
{
    Std_ReturnType result;

    CurrentTick = tick;
    result = IoHwAb_Write(ioIndex, value);
    TEST_ASSERT_EQUAL(E_OK, result);
}

/* 途中の値は届かなくてよいが、最後の値は届く。周期の数字は、値を決めた時のもの */
static void SWR044_sends_only_the_latest_value(void)
{
    Room = 0U;
    Decide(LOCK, VALUE_OFF, FIRST_TICK);
    Decide(LOCK, VALUE_ON, SECOND_TICK);
    Room = WRITTEN_LENGTH;
    CurrentTick = LATE_TICK;
    EcuMOutput_MainFunction();
    TEST_ASSERT_EQUAL_STRING("io lock 1 20\n", Written);
}

/* 古い値をあとから出し直すと、逆の指示になる */
static void SWR044_forgets_the_old_value_when_a_new_one_is_sent(void)
{
    Room = 0U;
    Decide(LOCK, VALUE_OFF, FIRST_TICK);
    Room = WRITTEN_LENGTH;
    Decide(LOCK, VALUE_ON, SECOND_TICK);
    EcuMOutput_MainFunction();
    TEST_ASSERT_EQUAL_STRING("io lock 1 20\n", Written);
}

/* 空いた場所を短い記録の行が先に埋めると、指示がいつまでも届かない */
static void SWR044_records_wait_for_the_value(void)
{
    Room = SHORT_LINE;
    Decide(LOCK, VALUE_OFF, FIRST_TICK);
    EcuMOutput_Done(FIRST_TICK);
    TEST_ASSERT_EQUAL_STRING("", Written);
    Room = WRITTEN_LENGTH;
    EcuMOutput_Done(SECOND_TICK);
    TEST_ASSERT_EQUAL_STRING("io lock 0 10\ndone 20\n", Written);
}

static void SWR044_sends_a_cut_value_again(void)
{
    PartLength = PART;
    FailFrom = 1U;
    Decide(LOCK, VALUE_OFF, FIRST_TICK);
    TEST_ASSERT_EQUAL_STRING("io ", Written);
    FailFrom = NO_LIMIT;
    EcuMOutput_MainFunction();
    TEST_ASSERT_EQUAL_STRING("io io lock 0 10\n", Written);
}

static void SWR044_does_not_repeat_a_sent_value(void)
{
    Decide(DOOR, VALUE_ON, FIRST_TICK);
    EcuMOutput_MainFunction();
    Room = 0U;
    Decide(LOCK, VALUE_OFF, SECOND_TICK);
    Room = WRITTEN_LENGTH;
    EcuMOutput_MainFunction();
    EcuMOutput_MainFunction();
    TEST_ASSERT_EQUAL_STRING("io door 1 10\nio lock 0 20\n", Written);
}

/* 書けない出力に、残った数だけ書こうとすると、1周期が長くなる */
static void SWR044_stops_at_the_first_failure(void)
{
    Room = 0U;
    Decide(DOOR, VALUE_ON, FIRST_TICK);
    Decide(LOCK, VALUE_OFF, FIRST_TICK);
    Calls = 0U;
    EcuMOutput_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(1U, Calls);
}

static void SWR044_keeps_each_output(void)
{
    Room = 0U;
    Decide(LOCK, VALUE_OFF, FIRST_TICK);
    Decide(DOOR, VALUE_ON, SECOND_TICK);
    Room = WRITTEN_LENGTH;
    EcuMOutput_MainFunction();
    TEST_ASSERT_EQUAL_STRING("io door 1 20\nio lock 0 10\n", Written);
}

/* 古い施錠の指示をあとで出すと、そのあいだに開いたドアを施錠する */
static void SWR044_refused_output_is_not_kept(void)
{
    Room = 0U;
    Decide(ONCE, VALUE_OFF, FIRST_TICK);
    Room = WRITTEN_LENGTH;
    CurrentTick = AT_500_MS;
    EcuMOutput_MainFunction();
    EcuMOutput_Done(AT_500_MS);
    TEST_ASSERT_EQUAL_STRING("done 60\n", Written);
}

/* 前の番号の値が書けないと、あとの番号の値は試されない。それでも残さない */
static void SWR044_untried_output_is_not_kept(void)
{
    Room = 0U;
    Decide(DOOR, VALUE_ON, FIRST_TICK);
    Decide(ONCE, VALUE_OFF, FIRST_TICK);
    Room = WRITTEN_LENGTH;
    CurrentTick = AT_500_MS;
    EcuMOutput_MainFunction();
    EcuMOutput_Done(AT_500_MS);
    TEST_ASSERT_EQUAL_STRING("io door 1 10\ndone 60\n", Written);
}

/* 空いた場所をほかの行が先に取ると、次の指示も書けない。500 ms を過ぎたら、ほかの行も書く */
static void SWR044_space_is_kept_for_refused_output(void)
{
    Room = 0U;
    Decide(ONCE, VALUE_OFF, FIRST_TICK);
    Room = WRITTEN_LENGTH;
    Decide(DOOR, VALUE_ON, SECOND_TICK);
    CurrentTick = BEFORE_500_MS;
    EcuMOutput_MainFunction();
    EcuMOutput_Done(BEFORE_500_MS);
    Dem_Report(EVENT_NAME, SOURCE_NAME);
    TEST_ASSERT_EQUAL_STRING("", Written);
    CurrentTick = AT_500_MS;
    EcuMOutput_Done(AT_500_MS);
    TEST_ASSERT_EQUAL_STRING("io door 1 20\ndone 60\n", Written);
}

static void SWR044_space_is_given_back_when_written(void)
{
    Room = 0U;
    Decide(ONCE, VALUE_OFF, FIRST_TICK);
    Decide(DOOR, VALUE_ON, FIRST_TICK);
    Room = WRITTEN_LENGTH;
    Decide(ONCE, VALUE_ON, SECOND_TICK);
    EcuMOutput_Done(SECOND_TICK);
    TEST_ASSERT_EQUAL_STRING("io once 1 20\nio door 1 10\ndone 20\n", Written);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(SWR044_writes_the_rest_of_a_cut_line);
    RUN_TEST(SWR044_gives_up_when_output_fails);
    RUN_TEST(SWR044_gives_up_when_nothing_is_written);
    RUN_TEST(SWR044_sends_only_the_latest_value);
    RUN_TEST(SWR044_forgets_the_old_value_when_a_new_one_is_sent);
    RUN_TEST(SWR044_records_wait_for_the_value);
    RUN_TEST(SWR044_sends_a_cut_value_again);
    RUN_TEST(SWR044_does_not_repeat_a_sent_value);
    RUN_TEST(SWR044_stops_at_the_first_failure);
    RUN_TEST(SWR044_keeps_each_output);
    RUN_TEST(SWR044_refused_output_is_not_kept);
    RUN_TEST(SWR044_untried_output_is_not_kept);
    RUN_TEST(SWR044_space_is_kept_for_refused_output);
    RUN_TEST(SWR044_space_is_given_back_when_written);
    failed = UNITY_END();
    return failed;
}
