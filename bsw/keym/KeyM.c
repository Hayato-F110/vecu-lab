/* 鍵の更新（SWR-030〜SWR-036）と、起動のときの鍵の確かめ（SWR-037）。AUTOSAR の KeyM に当たる。
 * 更新の道具が、更新専用の鍵で守った新しい鍵を送る → 保存して切り替える → 新しい鍵で作った返事を送る。
 * 暗号化・認証・再送の検知は SecPdu がする。ここに来る値は、どれも認証に通っている。
 * 中身：[替える鍵の番号 1][0 が7つ][新しい鍵 16]。返事の中身：[受け入れた更新のカウンター 8]
 */
#include "KeyM.h"

#include <stddef.h>

#include "BswM.h"
#include "Bsw_Cfg.h"
#include "Challenge.h"
#include "Csm.h"
#include "Csm_Types.h"
#include "Dem.h"
#include "SecPdu.h"

#define TARGET_AT (0U) /* 替える鍵の番号がある所 */
#define KEY_OFFSET (8U)
_Static_assert(KEY_OFFSET == (KEYM_UPDATE_LENGTH - CSM_KEY_LENGTH), "鍵は、更新の中身の終わりにある");

static uint8_t IsKeyInUse(uint8_t targetKeyId, const uint8_t *newKey);
static uint8_t IsSameValue(uint8_t firstKeyId, uint8_t secondKeyId);
static Std_ReturnType CheckLater(uint8_t messageIndex, uint8_t *first, uint8_t *second);
static void Replace(uint8_t messageIndex, uint64_t counter, const uint8_t *newKey);
static uint8_t IsPayloadValid(uint8_t targetKeyId, const uint8_t *payload);
static uint8_t IsVehicleStopped(uint8_t messageIndex);
static void SendStatus(uint8_t statusIndex, uint64_t counter);

static uint8_t MotionAtArrival[BSW_MAX_MESSAGES]; /* 更新が届いた時点の、車の状態 */

/* 新しい鍵が、替える鍵のほかに、この ECU が持つどれかの鍵と同じ値か。
 * 更新専用の鍵と同じ値にすると、解錠用の鍵の漏れで、鍵を替えられてしまう。
 * 車速の鍵と同じ値にすると、用途を分けた意味がなくなる */
static uint8_t IsKeyInUse(uint8_t targetKeyId, const uint8_t *newKey)
{
    uint8_t i;
    uint8_t inUse;
    uint8_t same;

    if (newKey == NULL) /* 値がなければ、使ってよいと言えない */
    {
        inUse = TRUE;
    }
    else
    {
        inUse = FALSE;
    }
    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        same = Csm_IsKeyEqual(Bsw_Messages[i].keyId, newKey);
        /* 替える鍵と同じ値は、道具の送り直しなので受け入れる */
        if ((inUse == TRUE) || ((same == TRUE) && (Bsw_Messages[i].keyId != targetKeyId)))
        {
            inUse = TRUE;
        }
        else
        {
            inUse = FALSE;
        }
    }
    return inUse;
}

/* 断るときは、何も変えない（SWR-030） */
static uint8_t IsPayloadValid(uint8_t targetKeyId, const uint8_t *payload)
{
    uint8_t rest;
    uint8_t valid;
    uint32_t i;
    uint8_t inUse;

    rest = 0U;
    valid = FALSE;
    if (payload != NULL)
    {
        for (i = 1U; i < KEY_OFFSET; i++)
        {
            rest |= payload[i];
        }
        inUse = IsKeyInUse(targetKeyId, &payload[KEY_OFFSET]);
        if ((payload[TARGET_AT] == targetKeyId) && (rest == NO_BITS) && (inUse == FALSE))
        {
            valid = TRUE;
        }
        else
        {
            valid = FALSE;
        }
    }
    else
    {
        /* 中身がない */
    }
    return valid;
}

/* 走行中と、車の状態が分からないときは、正しい更新でも鍵を替えない（SWR-036） */
static uint8_t IsVehicleStopped(uint8_t messageIndex)
{
    const char *name;
    uint8_t motion;
    uint8_t stopped;

    name = Bsw_Messages[messageIndex].name;
    motion = MotionAtArrival[messageIndex];
    /* 保存を待つ間に、停車した・走り出したことがある。届いた時点と今の、両方とも停車中でなければ断る */
    if (motion == BSWM_MOTION_STOPPED)
    {
        motion = BswM_GetVehicleMotion();
    }
    else
    {
        /* 届いた時点で停車中でなければ、今の状態にかかわらず断る */
    }
    if (motion == BSWM_MOTION_STOPPED)
    {
        stopped = TRUE;
    }
    else
    {
        stopped = FALSE;
    }
    if (motion == BSWM_MOTION_MOVING)
    {
        Dem_Report(DEM_KEY_UPDATE_DENIED_MOVING, name);
    }
    else if (stopped == FALSE)
    {
        Dem_Report(DEM_KEY_UPDATE_DENIED_SPEED_UNKNOWN, name);
    }
    else
    {
        /* 停車中。鍵を替えてよい */
    }
    return stopped;
}

static void SendStatus(uint8_t statusIndex, uint64_t counter)
{
    uint32_t i;
    static uint8_t status[KEYM_STATUS_LENGTH];
    uint64_t rest;

    rest = counter;
    /* 大きい桁から並べる。SecPdu_PutBigEndian と同じ書き方だが、寄せない。
     * あちらはフレームの並び、こちらは更新の道具と決めた中身の並びで、片方だけ変えることがある */
    for (i = 0U; i < KEYM_STATUS_LENGTH; i++)
    {
        status[KEYM_STATUS_LENGTH - 1U - i] = (uint8_t)(rest & BYTE_MASK);
        rest >>= BITS_PER_BYTE;
    }
    /* 送れなくても、鍵は戻さない。道具が送り直す。失敗は SecPdu が記録する */
    (void)SecPdu_Send(statusIndex, status, NULL);
    for (i = 0U; i < KEYM_STATUS_LENGTH; i++)
    {
        status[i] = 0U;
    }
}

/* 番号の違う2つの鍵が、同じ値か。1つの鍵を、いくつかのメッセージで使うのは、誤りではない */
static uint8_t IsSameValue(uint8_t firstKeyId, uint8_t secondKeyId)
{
    uint8_t same;

    same = FALSE;
    if (firstKeyId != secondKeyId)
    {
        same = Csm_AreKeysEqual(firstKeyId, secondKeyId);
    }
    else
    {
        /* 同じ鍵 */
    }
    return same;
}

/* このメッセージより後ろに、番号が違うのに同じ値の鍵があれば、最初の1組の番号を書いて失敗を返す */
static Std_ReturnType CheckLater(uint8_t messageIndex, uint8_t *first, uint8_t *second)
{
    Std_ReturnType check;
    uint8_t i;
    uint8_t same;

    check = E_OK;
    for (i = messageIndex + 1U; i < Bsw_Ecu.messageCount; i++)
    {
        same = IsSameValue(Bsw_Messages[messageIndex].keyId, Bsw_Messages[i].keyId);
        if ((same == TRUE) && (check == E_OK) && (first != NULL) && (second != NULL))
        {
            *first = Bsw_Messages[messageIndex].keyId;
            *second = Bsw_Messages[i].keyId;
            check = E_NOT_OK;
        }
        else
        {
            /* 同じ番号の鍵か、値の違う鍵か、もう1組見つけた */
        }
    }
    return check;
}

/* 工場で同じ値を書いた誤りに、起動のときに気づく（SWR-037）。
 * 同じ値だと、用途を分けた意味がなくなり、片方の鍵の漏れで、もう片方の守りも破られる */
Std_ReturnType KeyM_Init(uint8_t *first, uint8_t *second)
{
    Std_ReturnType check;
    uint8_t i;

    check = E_OK;
    if ((first != NULL) && (second != NULL))
    {
        /* 確かめられる */
    }
    else
    {
        check = E_NOT_OK; /* 番号を書く所がない */
    }
    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        if (check == E_OK)
        {
            check = CheckLater(i, first, second);
        }
        else
        {
            /* 確かめられないか、もう見つけた。知らせるのは、最初の1組だけ */
        }
    }
    return check;
}

void KeyM_OnArrival(uint8_t messageIndex)
{
    MotionAtArrival[messageIndex] = BswM_GetVehicleMotion();
}

/* 鍵を替え、替わったことを道具に知らせる */
static void Replace(uint8_t messageIndex, uint64_t counter, const uint8_t *newKey)
{
    const Bsw_MessageConfig *message;
    Std_ReturnType stored;

    message = &Bsw_Messages[messageIndex];
    stored = E_NOT_OK;
    if (newKey != NULL)
    {
        stored = Csm_KeyUpdate(message->targetKeyId, newKey);
    }
    else
    {
        /* 起きない。KeyM_OnUpdate が確かめた */
    }
    if (stored != E_OK)
    {
        /* 前の鍵のまま動く。返事をしないので、道具は替わっていないと分かる */
        Dem_Report(DEM_KEY_STORE_FAILED, message->name);
    }
    else
    {
        /* 前の鍵で始めたやり取りを、新しい鍵で続けさせない */
        Challenge_Init();
        SecPdu_DropHeld(message->targetKeyId);
        Dem_Report(DEM_KEY_UPDATED, message->name);
        SendStatus(message->statusIndex, counter);
    }
}

Std_ReturnType KeyM_OnUpdate(uint8_t messageIndex, uint64_t counter, const uint8_t *payload)
{
    Std_ReturnType result;
    uint8_t valid;
    uint8_t stopped;

    result = E_NOT_OK;
    valid = FALSE;
    stopped = FALSE;
    if (payload != NULL)
    {
        valid = IsPayloadValid(Bsw_Messages[messageIndex].targetKeyId, payload);
    }
    else
    {
        /* 中身がない */
    }
    if (valid == TRUE)
    {
        /* 停車中でないときも E_OK を返す。E_NOT_OK だと、SecPdu が「中身の誤り」も記録してしまう。
         * カウンターは使い終わっているので、録っておいて停車後に流しても通らない */
        result = E_OK;
        stopped = IsVehicleStopped(messageIndex);
    }
    else
    {
        /* 決まりと違う中身。何も変えない */
    }
    if (stopped == TRUE)
    {
        Replace(messageIndex, counter, &payload[KEY_OFFSET]);
    }
    else
    {
        /* 中身の誤りか、走行中・車速が分からない（理由は記録した） */
    }
    return result;
}
