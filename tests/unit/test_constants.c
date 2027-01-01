/* 別々に決めた定数どうしの関係。数で書いた長さが元の値とずれても、ビルドは止まらないので、ここで確かめる。
 * ほかのファイルから見えない定数（保存の置き場所の間隔、入力の行の長さ）は、動きで確かめる（test_nvm.c と
 * tests/fuzz/fuzz_line.c） */
#include "Bsw_Cfg.h"
#include "Challenge.h"
#include "Csm_Types.h"
#include "KeyM.h"
#include "SecPdu.h"
#include "SecPdu_Bind.h"
#include "unity.h"

#define CAN_FD_MAX (64U) /* CAN FD の1フレームの、いちばん長い中身（ISO 11898-1） */

static void tag_has_the_length_of_the_cipher(void);
static void overhead_is_counter_and_tag(void);
static void longest_frame_holds_longest_payload(void);
static void aad_holds_both_ids(void);
static void aad_has_room_for_challenge(void);
static void longest_frame_fits_in_can_fd(void);
static void key_update_fits_in_payload(void);
static void key_does_not_overlap_its_number(void);
static void nonce_holds_id_and_counter(void);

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

/* 超えると、送れないフレームを作る */
static void longest_frame_fits_in_can_fd(void)
{
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(CAN_FD_MAX, SECPDU_MAX_FRAME);
}

/* 超えると、鍵の更新が、復号した中身の入れ物からあふれる */
static void key_update_fits_in_payload(void)
{
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(BSW_MAX_PAYLOAD, KEYM_UPDATE_LENGTH);
}

/* 鍵は更新の終わりに置く。同じ長さだと、始まりに置く、替える鍵の番号と重なる */
static void key_does_not_overlap_its_number(void)
{
    TEST_ASSERT_GREATER_THAN_UINT32(CSM_KEY_LENGTH, KEYM_UPDATE_LENGTH);
}

/* 足りないと、カウンターがメッセージの番号を上書きし、違うメッセージが同じ nonce
 * （1回しか使えない番号）を使いうる。AES-GCM では、守りが破れる */
static void nonce_holds_id_and_counter(void)
{
    uint32_t needed;

    needed = SECPDU_DATA_ID_LENGTH + SECPDU_COUNTER_LENGTH;
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(needed, CSM_NONCE_LENGTH);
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
    RUN_TEST(longest_frame_fits_in_can_fd);
    RUN_TEST(key_update_fits_in_payload);
    RUN_TEST(key_does_not_overlap_its_number);
    RUN_TEST(nonce_holds_id_and_counter);
    failed = UNITY_END();
    return failed;
}
