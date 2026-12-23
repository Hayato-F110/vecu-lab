/* 鍵の更新（SWR-030〜SWR-034）。AUTOSAR の KeyM に当たる。
 * 更新の道具が、更新専用の鍵で守った新しい鍵を送る → 保存して切り替える → 新しい鍵で作った返事を送る。
 * 暗号化・認証・再送の検知は SecPdu がする。ここに来る値は、どれも認証に通っている。
 * 中身：[替える鍵の番号 1][0 が7つ][新しい鍵 16]。返事の中身：[受け入れた更新のカウンター 8]
 */
#include "Bsw.h"

#define KEY_OFFSET (KEYM_UPDATE_LENGTH - CSM_KEY_LENGTH)

/* 断るときは、何も変えない（SWR-030） */
static bool IsPayloadValid(const Bsw_MessageConfig *message, const uint8_t *payload)
{
    uint8_t rest = 0U;

    for (uint32_t i = 1U; i < KEY_OFFSET; i++)
    {
        rest |= payload[i];
    }
    /* 更新専用の鍵と同じ値にすると、解錠用の鍵の漏れで、鍵を替えられてしまう */
    return (payload[0] == message->targetKeyId) && (rest == 0U) &&
           (!Csm_IsKeyEqual(message->keyId, &payload[KEY_OFFSET]));
}

static void SendStatus(uint8_t statusIndex, uint64_t counter)
{
    uint8_t status[KEYM_STATUS_LENGTH];
    uint64_t rest = counter;

    for (uint32_t i = KEYM_STATUS_LENGTH; i > 0U; i--)
    {
        status[i - 1U] = (uint8_t)(rest & 0xFFU);
        rest >>= 8U;
    }
    /* 送れなくても、鍵は戻さない。道具が送り直す。失敗は SecPdu が記録する */
    (void)SecPdu_Send(statusIndex, status, NULL);
}

Std_ReturnType KeyM_OnUpdate(uint8_t messageIndex, uint64_t counter, const uint8_t *payload)
{
    const Bsw_MessageConfig *const message = &Bsw_Messages[messageIndex];
    Std_ReturnType result = E_OK;

    if (!IsPayloadValid(message, payload))
    {
        result = E_NOT_OK;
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
        Dem_Report("KEY_UPDATED", message->name);
        SendStatus(message->statusIndex, counter);
    }
    return result;
}
