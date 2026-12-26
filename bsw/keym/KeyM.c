/* 鍵の更新（SWR-030〜SWR-036）と、起動のときの鍵の確かめ（SWR-037）。AUTOSAR の KeyM に当たる。
 * 更新の道具が、更新専用の鍵で守った新しい鍵を送る → 保存して切り替える → 新しい鍵で作った返事を送る。
 * 暗号化・認証・再送の検知は SecPdu がする。ここに来る値は、どれも認証に通っている。
 * 中身：[替える鍵の番号 1][0 が7つ][新しい鍵 16]。返事の中身：[受け入れた更新のカウンター 8]
 */
#include "Bsw.h"

#define KEY_OFFSET (KEYM_UPDATE_LENGTH - CSM_KEY_LENGTH)

static uint8_t MotionAtArrival[BSW_MAX_MESSAGES]; /* 更新が届いた時点の、車の状態 */

static bool IsKeyInUse(uint8_t targetKeyId, const uint8_t *newKey);
static bool IsPayloadValid(uint8_t targetKeyId, const uint8_t *payload);
static bool IsVehicleStopped(uint8_t messageIndex);
static void SendStatus(uint8_t statusIndex, uint64_t counter);

/* 新しい鍵が、替える鍵のほかに、この ECU が持つどれかの鍵と同じ値か。
 * 更新専用の鍵と同じ値にすると、解錠用の鍵の漏れで、鍵を替えられてしまう。
 * 車速の鍵と同じ値にすると、用途を分けた意味がなくなる */
static bool IsKeyInUse(uint8_t targetKeyId, const uint8_t *newKey)
{
    uint8_t i;
    bool inUse;

    inUse = (newKey == NULL); /* 値がなければ、使ってよいと言えない */
    for (i = 0U; (i < Bsw_Ecu.messageCount) && (!inUse); i++)
    {
        uint8_t keyId;

        keyId = Bsw_Messages[i].keyId;
        /* 替える鍵と同じ値は、道具の送り直しなので受け入れる */
        inUse = (keyId != targetKeyId) && Csm_IsKeyEqual(keyId, newKey);
    }
    return inUse;
}

/* 断るときは、何も変えない（SWR-030） */
static bool IsPayloadValid(uint8_t targetKeyId, const uint8_t *payload)
{
    uint32_t i;
    uint8_t rest;

    rest = 0U;
    for (i = 1U; (i < KEY_OFFSET) && (payload != NULL); i++)
    {
        rest |= payload[i];
    }
    return (payload != NULL) && (payload[0] == targetKeyId) && (rest == 0U) &&
           (!IsKeyInUse(targetKeyId, &payload[KEY_OFFSET]));
}

/* 走行中と、車の状態が分からないときは、正しい更新でも鍵を替えない（SWR-036） */
static bool IsVehicleStopped(uint8_t messageIndex)
{
    const char *name;
    uint8_t motion;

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

    if (motion == BSWM_MOTION_MOVING)
    {
        Dem_Report("KEY_UPDATE_DENIED_MOVING", name);
    }
    else if (motion != BSWM_MOTION_STOPPED)
    {
        Dem_Report("KEY_UPDATE_DENIED_SPEED_UNKNOWN", name);
    }
    else
    {
        /* 停車中。鍵を替えてよい */
    }
    return motion == BSWM_MOTION_STOPPED;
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
}

/* 工場で同じ値を書いた誤りに、起動のときに気づく（SWR-037）。
 * 同じ値だと、用途を分けた意味がなくなり、片方の鍵の漏れで、もう片方の守りも破られる */
Std_ReturnType KeyM_Init(uint8_t *first, uint8_t *second)
{
    uint8_t i;
    uint8_t j;
    Std_ReturnType check;

    check = ((first == NULL) || (second == NULL)) ? E_NOT_OK : E_OK;
    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        for (j = i + 1U; (j < Bsw_Ecu.messageCount) && (check == E_OK); j++)
        {
            uint8_t a;
            uint8_t b;

            a = Bsw_Messages[i].keyId;
            b = Bsw_Messages[j].keyId;
            /* 1つの鍵を、いくつかのメッセージで使うのは、誤りではない */
            if ((a != b) && Csm_AreKeysEqual(a, b))
            {
                *first = a;
                *second = b;
                check = E_NOT_OK;
            }
            else
            {
                /* 同じ鍵か、値の違う鍵。問題ない */
            }
        }
    }
    return check;
}

void KeyM_OnArrival(uint8_t messageIndex)
{
    MotionAtArrival[messageIndex] = BswM_GetVehicleMotion();
}

Std_ReturnType KeyM_OnUpdate(uint8_t messageIndex, uint64_t counter, const uint8_t *payload)
{
    const Bsw_MessageConfig *message;
    Std_ReturnType result;

    message = &Bsw_Messages[messageIndex];
    result = E_OK;
    if ((payload == NULL) || (!IsPayloadValid(message->targetKeyId, payload)))
    {
        result = E_NOT_OK;
    }
    else if (!IsVehicleStopped(messageIndex))
    {
        /* 理由はもう記録した。E_NOT_OK を返すと、SecPdu が「中身の誤り」も記録してしまう。
         * カウンターは使い終わっているので、録っておいて停車後に流しても通らない */
    }
    else if (Csm_KeyUpdate(message->targetKeyId, &payload[KEY_OFFSET]) != E_OK)
    {
        /* 前の鍵のまま動く。返事をしないので、道具は替わっていないと分かる */
        Dem_Report("KEY_STORE_FAILED", message->name);
    }
    else
    {
        /* 前の鍵で始めたやり取りを、新しい鍵で続けさせない */
        Challenge_Init();
        SecPdu_DropHeld(message->targetKeyId);
        Dem_Report("KEY_UPDATED", message->name);
        SendStatus(message->statusIndex, counter);
    }
    return result;
}
