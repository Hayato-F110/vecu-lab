/* 保存を待つ間の、鍵の更新（SWR-012・SWR-033・SWR-036・SWR-047） */
#include <string.h>

#include "BswM.h"
#include "Csm_Types.h"
#include "SecPdu.h"
#include "Std_Types.h"
#include "count.h"
#include "held_bench.h"
#include "unity.h"

#define TO_SWC (2U)  /* SWC へ渡すメッセージの、見本の数 */
#define MOTIONS (4U) /* 車の状態の組の、見本の数 */
/* 期限（LIMIT）の少し手前 */
#define LIMIT_LESS_1 (19U)
#define LIMIT_LESS_2 (18U)
/* 期限の周期から、時計が一周する1つ前の周期まで */
#define REST_OF_LAP (4294967275U)
#define BEFORE (0U)
#define AFTER (1U)
#define EVENT_LATE_UPDATE ("NVM_LATE:UPDATE ")
#define EVENT_LATE_SPEED ("NVM_LATE:SPEED ")
#define EVENT_KEY_UPDATED ("KEY_UPDATED")

void __wrap_SecPdu_Wipe(uint8_t *data, uint32_t length);
static void constants_agree(void);
static uint8_t HoldsNewKey(void);
static void ReceiveToSwc(uint8_t index);
static void SWR033_replaced_key_drops_held_frames(void);
static void SWR033_replaced_key_drops_frames_still_saving(void);
static void SWR033_already_dropped_frame_is_reported_once(void);
static void SWR033_replaced_frame_is_refused_even_if_not_saved(void);
static void SWR036_must_be_stopped_at_arrival_and_after_save(void);
static void SWR036_update_waits_for_speed_delivered_before_it(void);
static void SWR036_update_arriving_in_same_tick_as_delivery_waits(void);
static void SWR036_update_after_late_speed_waits(void);
static void SWR036_late_update_ahead_of_late_speed_is_dropped(void);
static void SWR036_expired_update_never_revives(void);
static void SWR012_update_dropped_while_saving_cannot_be_replayed(void);
static void SWR012_dropped_update_is_refused_even_if_not_saved(void);
static void SWR047_held_key_is_wiped_at_end(void);
static void SWR047_late_key_is_wiped(void);

/* 本物の設定の車速は、問い付きの要求（COMMAND）。ここの CMD と同じ役割なので、両方で確かめる */
static const uint8_t ToSwc[TO_SWC] = {SPEED, B_CMD};

static const uint8_t *Wiped; /* 消された中で、いちばん長い場所。待つ列の全部に当たる */
static uint32_t WipedLength;

void setUp(void)
{
    Bench_Start();
}

void tearDown(void)
{
}

/* 消す場所を控えてから、消す（リンカーの --wrap で差し替える） */
void __wrap_SecPdu_Wipe(uint8_t *data, uint32_t length)
{
    TEST_ASSERT_NOT_NULL(data);
    if (length > WipedLength)
    {
        Wiped = data;
        WipedLength = length;
    }
    else
    {
        /* 1つのフレームの中身だけ */
    }
    explicit_bzero(data, length);
}

/* 待つ列のどこかに、新しい鍵のバイトが鍵の長さだけ続いているか */
static uint8_t HoldsNewKey(void)
{
    uint32_t i;
    static uint32_t run;
    uint8_t found;

    run = 0U;
    found = FALSE;
    for (i = 0U; i < WipedLength; i++)
    {
        if (Wiped[i] == NEW_FILL)
        {
            Count_Up(&run);
        }
        else
        {
            run = 0U;
        }
        if ((found == TRUE) || (run >= CSM_KEY_LENGTH))
        {
            found = TRUE;
        }
        else
        {
            found = FALSE;
        }
    }
    run = 0U;
    return found;
}

static void ReceiveToSwc(uint8_t index)
{
    if (index == B_CMD)
    {
        ReceiveCommand();
    }
    else
    {
        ReceiveNew(index, One);
    }
    Bench_ClearDelivered();
    Bench_ClearEvents();
    BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
}

/* 前の鍵で守った要求は捨てる。車速は別の鍵なので残す */
static void SWR033_replaced_key_drops_held_frames(void)
{
    static uint8_t challenge[LENGTH];

    IssueChallenge(challenge);
    ReceiveUpdate();
    TEST_ASSERT_TRUE(Bench_IsBoth(UPDATE)); /* 問いのない更新は、前の値に戻さない */
    ReceiveAnswer(challenge);
    TEST_ASSERT_FALSE(Bench_IsBoth(B_CMD));
    ReceiveNew(SPEED, One);
    Complete(B_CMD, TRUE);
    Complete(SPEED, TRUE);
    Complete(UPDATE, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("S", Bench_Delivered());
    TEST_ASSERT_EQUAL_STRING("KEY_UPDATED:UPDATE KEY_REPLACED:CMD ", Bench_Events());
    TEST_ASSERT_EQUAL_HEX8(NEW_FILL, Bench_UnlockKey());
    AssertStillUnlocks();
    explicit_bzero(challenge, LENGTH);
}

/* 鍵が替わった周期に捨てる。保存が終わっていなくても待たない。そのあと、遅れたとは記録しない */
static void SWR033_replaced_key_drops_frames_still_saving(void)
{
    static uint8_t challenge[LENGTH];

    IssueChallenge(challenge);
    ReceiveUpdate();
    ReceiveAnswer(challenge);
    ReceiveNew(SPEED, One);
    Complete(UPDATE, TRUE);
    Complete(SPEED, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("KEY_UPDATED:UPDATE KEY_REPLACED:CMD ", Bench_Events());
    TEST_ASSERT_EQUAL_STRING("", Bench_Delivered()); /* 車速は、先に届いた要求の番号の保存を待つ */
    Complete(B_CMD, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("S", Bench_Delivered());
    TEST_ASSERT_EQUAL_STRING("KEY_UPDATED:UPDATE KEY_REPLACED:CMD ", Bench_Events());
    BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
    ReceiveUpdate();
    ReceiveNew(B_START, Zero);
    Complete(UPDATE, TRUE);
    NextTick();
    Bench_MoveClock(LIMIT);
    Complete(B_START, TRUE);
    NextTick(); /* 替わったときに捨てた分が、期限を過ぎても、理由は1つ */
    TEST_ASSERT_EQUAL_STRING("KEY_UPDATED:UPDATE KEY_REPLACED:CMD KEY_UPDATED:UPDATE KEY_REPLACED:START ",
                             Bench_Events());
    AssertStillUnlocks();
    explicit_bzero(challenge, LENGTH);
}

/* 期限切れで捨てたあとに鍵が替わっても、理由は、先に起きた1つだけ */
static void SWR033_already_dropped_frame_is_reported_once(void)
{
    ReceiveNew(B_START, Zero);
    Bench_MoveClock(LIMIT_LESS_1);
    ReceiveUpdate();
    NextTick();
    TEST_ASSERT_EQUAL_STRING("NVM_LATE:START ", Bench_Events());
    Complete(B_START, TRUE);
    Complete(UPDATE, TRUE);
    ReceiveNew(B_START, Zero); /* 番号だけの枠を、列の後ろに作る */
    NextTick();
    TEST_ASSERT_EQUAL_HEX8(NEW_FILL, Bench_UnlockKey());
    TEST_ASSERT_EQUAL_STRING("NVM_LATE:START NVM_BUSY:START KEY_UPDATED:UPDATE ", Bench_Events());
    Complete(B_START, TRUE);
    NextTick();
    AssertStillUnlocks();
}

/* 鍵が替わって捨てた番号の保存に失敗しても、動いている間は忘れない */
static void SWR033_replaced_frame_is_refused_even_if_not_saved(void)
{
    TestFrame start;

    ReceiveUpdate();
    start = Craft(B_START, Zero);
    Receive(start);
    Complete(UPDATE, TRUE);
    Complete(B_START, FALSE);
    NextTick();
    Receive(start); /* 番号を忘れていれば、断る理由は AUTH_FAILED（鍵が違う）になる */
    TEST_ASSERT_EQUAL_STRING(
        "KEY_UPDATED:UPDATE KEY_REPLACED:START NVM_WRITE_FAILED:START FRESHNESS_FAILED:START ",
        Bench_Events());
    AssertStillUnlocks();
}

/* 届いた時点と、保存が終わった時点の、両方とも停車中のときだけ替える */
static void SWR036_must_be_stopped_at_arrival_and_after_save(void)
{
    uint32_t i;
    static const uint8_t motions[MOTIONS][2] = {{BSWM_MOTION_MOVING, BSWM_MOTION_STOPPED},
                                                {BSWM_MOTION_UNKNOWN, BSWM_MOTION_STOPPED},
                                                {BSWM_MOTION_STOPPED, BSWM_MOTION_MOVING},
                                                {BSWM_MOTION_STOPPED, BSWM_MOTION_UNKNOWN}};
    static const char *const reasons[MOTIONS] = {
        "KEY_UPDATE_DENIED_MOVING:UPDATE ", "KEY_UPDATE_DENIED_SPEED_UNKNOWN:UPDATE ",
        "KEY_UPDATE_DENIED_MOVING:UPDATE ", "KEY_UPDATE_DENIED_SPEED_UNKNOWN:UPDATE "};

    for (i = 0U; i < MOTIONS; i++)
    {
        Bench_ClearEvents();
        BswM_SetVehicleMotion(motions[i][BEFORE]);
        ReceiveUpdate();
        BswM_SetVehicleMotion(motions[i][AFTER]);
        Complete(UPDATE, TRUE);
        NextTick();
        TEST_ASSERT_EQUAL_STRING(reasons[i], Bench_Events());
        TEST_ASSERT_EQUAL_HEX8(OLD_FILL, Bench_UnlockKey());
    }
    BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
    ExpectNewUpdatePasses();
}

/* 前の周期に届いた車速を渡した周期では、鍵の更新を渡さない。SWC が「走行中」と知らせてから決める */
static void SWR036_update_waits_for_speed_delivered_before_it(void)
{
    uint32_t i;
    const char *delivered;

    for (i = 0U; i < TO_SWC; i++)
    {
        ReceiveToSwc(ToSwc[i]);
        ReceiveUpdate();
        Complete(ToSwc[i], TRUE);
        Complete(UPDATE, TRUE);
        NextTick();
        delivered = Bench_Delivered();
        TEST_ASSERT_EQUAL_UINT32(1U, strlen(delivered));
        TEST_ASSERT_EQUAL_STRING("", Bench_Events());
        BswM_SetVehicleMotion(BSWM_MOTION_MOVING); /* その周期の SWC */
        NextTick();
        TEST_ASSERT_EQUAL_STRING("KEY_UPDATE_DENIED_MOVING:UPDATE ", Bench_Events());
        TEST_ASSERT_EQUAL_HEX8(OLD_FILL, Bench_UnlockKey());
    }
    BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
    ExpectNewUpdatePasses();
}

/* 周期の初めに車速を渡したあと、同じ周期に届いた鍵の更新が、すぐ保存できても、次の周期まで渡さない */
static void SWR036_update_arriving_in_same_tick_as_delivery_waits(void)
{
    uint32_t i;
    const char *delivered;

    for (i = 0U; i < TO_SWC; i++)
    {
        ReceiveToSwc(ToSwc[i]);
        Complete(ToSwc[i], TRUE);
        NextTick();
        delivered = Bench_Delivered();
        TEST_ASSERT_EQUAL_UINT32(1U, strlen(delivered));
        ReceiveUpdate();
        Complete(UPDATE, TRUE);
        SecPdu_MainFunction(); /* 同じ周期に次のフレームが届いたときも、保存できた分を見る */
        TEST_ASSERT_EQUAL_STRING("", Bench_Events());
        TEST_ASSERT_EQUAL_HEX8(OLD_FILL, Bench_UnlockKey());
        BswM_SetVehicleMotion(BSWM_MOTION_MOVING); /* その周期の SWC */
        NextTick();
        TEST_ASSERT_EQUAL_STRING("KEY_UPDATE_DENIED_MOVING:UPDATE ", Bench_Events());
        TEST_ASSERT_EQUAL_HEX8(OLD_FILL, Bench_UnlockKey());
    }
}

/* 遅れた車速を捨てた周期にも、鍵の更新を渡さない。SWC が「分からない」と知らせてから決める */
static void SWR036_update_after_late_speed_waits(void)
{
    ReceiveNew(SPEED, One);
    ReceiveUpdate();
    Complete(UPDATE, TRUE);
    Bench_MoveClock(LIMIT_LESS_1);
    Complete(SPEED, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("?", Bench_Delivered());
    TEST_ASSERT_EQUAL_HEX8(OLD_FILL, Bench_UnlockKey());
    BswM_SetVehicleMotion(BSWM_MOTION_UNKNOWN); /* その周期の SWC */
    NextTick();
    TEST_ASSERT_EQUAL_HEX8(OLD_FILL, Bench_UnlockKey());
    BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
    ExpectNewUpdatePasses();
}

/* 更新が車速より前に並び、同じ周期に両方の期限が来たら、更新の保存が終わっていても、両方捨てる */
static void SWR036_late_update_ahead_of_late_speed_is_dropped(void)
{
    const char *events;

    ReceiveUpdate();
    ReceiveNew(SPEED, One);
    Bench_MoveClock(LIMIT_LESS_1);
    Complete(UPDATE, TRUE);
    NextTick();
    events = Bench_Events();
    TEST_ASSERT_NOT_NULL(strstr(events, EVENT_LATE_UPDATE));
    TEST_ASSERT_NOT_NULL(strstr(events, EVENT_LATE_SPEED));
    TEST_ASSERT_NULL(strstr(events, EVENT_KEY_UPDATED));
    TEST_ASSERT_EQUAL_STRING("?", Bench_Delivered());
    TEST_ASSERT_EQUAL_HEX8(OLD_FILL, Bench_UnlockKey());
    Complete(SPEED, TRUE);
    NextTick();
    BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
    ExpectNewUpdatePasses();
}

/* 保存を待つ間に時計が一周しても、古い更新で鍵を替えない */
static void SWR036_expired_update_never_revives(void)
{
    ReceiveUpdate();
    Bench_MoveClock(LIMIT_LESS_1);
    NextTick(); /* 200 ms。本物の時計は、期限の周期を飛ばさない */
    Bench_MoveClock(REST_OF_LAP);
    Complete(UPDATE, TRUE);
    NextTick(); /* 届いてから、ちょうど一周 */
    TEST_ASSERT_EQUAL_HEX8(OLD_FILL, Bench_UnlockKey());
    TEST_ASSERT_EQUAL_STRING("NVM_LATE:UPDATE ", Bench_Events());
    ExpectNewUpdatePasses();
}

/* 走行中に送り直された鍵の更新を録っておき、停車してから流しても、起動し直しても通らない */
static void SWR012_update_dropped_while_saving_cannot_be_replayed(void)
{
    TestFrame first;
    TestFrame retry;

    first = CraftUpdate();
    retry = CraftUpdate();
    BswM_SetVehicleMotion(BSWM_MOTION_MOVING);
    Receive(first);
    Receive(retry);
    TEST_ASSERT_EQUAL_STRING("NVM_BUSY:UPDATE ", Bench_Events());
    Receive(retry); /* 最初の番号の保存中 */
    Complete(UPDATE, TRUE);
    NextTick();
    BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
    Receive(retry); /* 捨てた番号の保存中 */
    TEST_ASSERT_TRUE(Bench_IsBoth(UPDATE));
    Complete(UPDATE, TRUE);
    NextTick();
    Receive(retry);
    Start();
    BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
    Receive(retry);
    TEST_ASSERT_EQUAL_STRING("NVM_BUSY:UPDATE FRESHNESS_FAILED:UPDATE KEY_UPDATE_DENIED_MOVING:UPDATE "
                             "FRESHNESS_FAILED:UPDATE FRESHNESS_FAILED:UPDATE FRESHNESS_FAILED:UPDATE ",
                             Bench_Events());
    TEST_ASSERT_EQUAL_HEX8(OLD_FILL, Bench_UnlockKey());
    ExpectNewUpdatePasses();
}

/* 捨てた番号の保存に失敗しても、動いている間は、流されたら断る */
static void SWR012_dropped_update_is_refused_even_if_not_saved(void)
{
    TestFrame first;
    TestFrame retry;

    first = CraftUpdate();
    retry = CraftUpdate();
    BswM_SetVehicleMotion(BSWM_MOTION_MOVING);
    Receive(first);
    Receive(retry);
    Complete(UPDATE, TRUE);
    NextTick();
    Complete(UPDATE, FALSE);
    NextTick();
    BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
    Receive(retry);
    TEST_ASSERT_EQUAL_STRING("NVM_BUSY:UPDATE KEY_UPDATE_DENIED_MOVING:UPDATE NVM_WRITE_FAILED:UPDATE "
                             "FRESHNESS_FAILED:UPDATE ",
                             Bench_Events());
    TEST_ASSERT_EQUAL_HEX8(OLD_FILL, Bench_UnlockKey());
    ExpectNewUpdatePasses();
}

/* 保存を待つ間に終わると、復号した新しい鍵が、消されないままメモリーに残る */
static void SWR047_held_key_is_wiped_at_end(void)
{
    ReceiveUpdate();
    Complete(UPDATE, TRUE);          /* 終わるときは、保存が終わるのを待ってから消す（EcuM.c の Stop） */
    TEST_ASSERT_TRUE(HoldsNewKey()); /* 控えた場所が、本当に待つ列か */
    SecPdu_DeInit();
    TEST_ASSERT_FALSE(HoldsNewKey());
    Start(); /* 起動し直せば、正規の更新も要求も通る */
    ExpectNewUpdatePasses();
    AssertStillUnlocks();
}

/* 期限が来たら、保存が終わらなくても、新しい鍵をメモリーに残さない */
static void SWR047_late_key_is_wiped(void)
{
    ReceiveUpdate();
    Bench_MoveClock(LIMIT_LESS_2);
    NextTick();
    TEST_ASSERT_TRUE(HoldsNewKey());
    NextTick();
    TEST_ASSERT_FALSE(HoldsNewKey());
    TEST_ASSERT_EQUAL_STRING("NVM_LATE:UPDATE ", Bench_Events());
    Complete(UPDATE, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_HEX8(OLD_FILL, Bench_UnlockKey());
    ExpectNewUpdatePasses();
}

/* 数で書いた定数が、元の値とずれていないか */
static void constants_agree(void)
{
    TEST_ASSERT_EQUAL_UINT32(LIMIT - 1U, LIMIT_LESS_1);
    TEST_ASSERT_EQUAL_UINT32(LIMIT - 2U, LIMIT_LESS_2);
    TEST_ASSERT_EQUAL_UINT32(UINT32_MAX - LIMIT, REST_OF_LAP);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(constants_agree);
    RUN_TEST(SWR033_replaced_key_drops_held_frames);
    RUN_TEST(SWR033_replaced_key_drops_frames_still_saving);
    RUN_TEST(SWR033_already_dropped_frame_is_reported_once);
    RUN_TEST(SWR033_replaced_frame_is_refused_even_if_not_saved);
    RUN_TEST(SWR036_must_be_stopped_at_arrival_and_after_save);
    RUN_TEST(SWR036_update_waits_for_speed_delivered_before_it);
    RUN_TEST(SWR036_update_arriving_in_same_tick_as_delivery_waits);
    RUN_TEST(SWR036_update_after_late_speed_waits);
    RUN_TEST(SWR036_late_update_ahead_of_late_speed_is_dropped);
    RUN_TEST(SWR036_expired_update_never_revives);
    RUN_TEST(SWR012_update_dropped_while_saving_cannot_be_replayed);
    RUN_TEST(SWR012_dropped_update_is_refused_even_if_not_saved);
    RUN_TEST(SWR047_held_key_is_wiped_at_end);
    RUN_TEST(SWR047_late_key_is_wiped);
    failed = UNITY_END();
    return failed;
}
