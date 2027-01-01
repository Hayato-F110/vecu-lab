/* 数で書いた長さが、元の値とずれていないか。ずれてもビルドは止まらないので、ここで確かめる（規約の
 * C02-02・C08-02） */
#include "Bsw_Cfg.h"
#include "Challenge.h"
#include "Csm_Types.h"
#include "SecPdu.h"
#include "SecPdu_Bind.h"
#include "unity.h"

static void tag_has_the_length_of_the_cipher(void);
static void overhead_is_counter_and_tag(void);
static void longest_frame_holds_longest_payload(void);
static void aad_holds_both_ids(void);
static void aad_has_room_for_challenge(void);

void setUp(void)
{
}

void tearDown(void)
{
}

static void tag_has_the_length_of_the_cipher(void)
{
    TEST_ASSERT_EQUAL_UINT32(CSM_TAG_LENGTH, SECPDU_TAG_LENGTH);
}

static void overhead_is_counter_and_tag(void)
{
    uint32_t sum;

    sum = SECPDU_COUNTER_LENGTH + SECPDU_TAG_LENGTH;
    TEST_ASSERT_EQUAL_UINT32(sum, SECPDU_OVERHEAD);
}

static void longest_frame_holds_longest_payload(void)
{
    uint32_t sum;

    sum = SECPDU_OVERHEAD + BSW_MAX_PAYLOAD;
    TEST_ASSERT_EQUAL_UINT32(sum, SECPDU_MAX_FRAME);
}

static void aad_holds_both_ids(void)
{
    uint32_t sum;

    sum = SECPDU_CAN_ID_LENGTH + SECPDU_DATA_ID_LENGTH;
    TEST_ASSERT_EQUAL_UINT32(sum, SECPDU_AAD_BASE_LENGTH);
}

static void aad_has_room_for_challenge(void)
{
    uint32_t sum;

    sum = SECPDU_AAD_BASE_LENGTH + CHALLENGE_LENGTH;
    TEST_ASSERT_EQUAL_UINT32(sum, SECPDU_AAD_MAX_LENGTH);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(tag_has_the_length_of_the_cipher);
    RUN_TEST(overhead_is_counter_and_tag);
    RUN_TEST(longest_frame_holds_longest_payload);
    RUN_TEST(aad_holds_both_ids);
    RUN_TEST(aad_has_room_for_challenge);
    failed = UNITY_END();
    return failed;
}
