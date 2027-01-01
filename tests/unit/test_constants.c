/* 別々に決めた定数どうしの関係。破れてもビルドは止まらないので、ここで確かめる。
 * ほかのファイルから見えない定数（保存の置き場所の間隔、入力の行の長さ）は、動きで確かめる（test_nvm.c と
 * tests/fuzz/fuzz_line.c） */
#include "KeyM.h"
#include "SecPdu.h"
#include "SecPdu_Bind.h"
#include "unity.h"

#define CAN_FD_MAX (64U) /* CAN FD の1フレームの、いちばん長い中身（ISO 11898-1） */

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
    RUN_TEST(longest_frame_fits_in_can_fd);
    RUN_TEST(key_update_fits_in_payload);
    RUN_TEST(key_does_not_overlap_its_number);
    RUN_TEST(nonce_holds_id_and_counter);
    failed = UNITY_END();
    return failed;
}
