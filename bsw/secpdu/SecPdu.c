/* 守られた CAN フレームの窓口と、受ける側（SWR-010〜SWR-015）。
 * 送る側は SecPdu_Tx.c、保存を待つフレームは SecPdu_Held.c、フレームの並びは SecPdu_Bind.h */
#include "SecPdu_Bind.h"
#include "SecPdu_Held.h"
#include "SecPdu_Parse.h"
#include "SecPdu_Tx.h"

static SecPdu_ParseEntry ParseTable[BSW_MAX_MESSAGES]; /* 設定の表から、外側の解析に要る欄だけを写す */
static uint8_t Payload[BSW_MAX_PAYLOAD];               /* 復号した中身。使い終わったら、すぐ消す */
static bool Initialized;

static Std_ReturnType LoadCounter(uint8_t messageIndex);
static bool ReadChallenge(uint8_t messageIndex, uint8_t *challenge);
static Std_ReturnType Authenticate(uint8_t messageIndex, SecPdu_Freshness fresh, const uint8_t *data);
static void VerifyAndDeliver(uint8_t messageIndex, uint64_t counter, const uint8_t *data);

/* 起動のとき、保存した値を読む。送り手の予約と、ない時のファイルは、ここで保存しておく。
 * 動き始めてからだと、最初の解錠で、問いの期限の中の保存が増える */
static Std_ReturnType LoadCounter(uint8_t messageIndex)
{
    const Bsw_MessageConfig *message;
    static uint64_t stored;
    Std_ReturnType read;
    Std_ReturnType result;

    message = &Bsw_Messages[messageIndex];
    stored = 0U;
    read = NvM_ReadCounter(message->dataId, &stored);
    result = E_OK;
    SecPduHeld_SetCounter(messageIndex, stored);
    if (read == E_NOT_OK)
    {
        /* 壊れた値で動くと、再送を受け入れたり nonce を使い回したりする。動かさない */
        Dem_Report("NVM_COUNTER_INVALID", message->name);
        result = E_NOT_OK;
    }
    else if (message->isTx)
    {
        result = SecPduTx_Init(messageIndex, stored);
    }
    else if (read == E_NO_DATA)
    {
        result = NvM_WriteCounter(message->dataId, stored);
    }
    else
    {
        /* 受け手の値を読めた */
    }
    if ((result != E_OK) && (read != E_NOT_OK))
    {
        Dem_Report("NVM_WRITE_FAILED", message->name);
    }
    else
    {
        /* できた。または、読めないことを、上で記録した */
    }
    return result;
}

Std_ReturnType SecPdu_Init(void)
{
    uint8_t i;
    Std_ReturnType result;

    result = E_OK;
    Initialized = false;
    SecPduHeld_Init();
    Challenge_Init();
    if (Bsw_Ecu.messageCount > BSW_MAX_MESSAGES)
    {
        result = E_NOT_OK;
    }
    else
    {
        /* 表に入る */
    }
    for (i = 0U; (i < Bsw_Ecu.messageCount) && (result == E_OK); i++)
    {
        result = LoadCounter(i);
        ParseTable[i].canId = Bsw_Messages[i].canId;
        ParseTable[i].payloadLength = Bsw_Messages[i].payloadLength;
        ParseTable[i].isTx = Bsw_Messages[i].isTx;
    }
    Initialized = (result == E_OK);
    return result;
}

Std_ReturnType SecPdu_Transmit(uint8_t messageIndex, const uint8_t *payload)
{
    Std_ReturnType result;

    result = E_NOT_OK;
    if ((payload != NULL) && (messageIndex < Bsw_Ecu.messageCount))
    {
        if (Bsw_Messages[messageIndex].role == BSW_ROLE_COMMAND)
        {
            result = Challenge_Request(messageIndex, payload); /* 問いが届いてから送る */
        }
        else
        {
            result = SecPdu_Send(messageIndex, payload, NULL);
        }
    }
    else
    {
        /* 中身がないか、表にない番号。送らない */
    }
    return result;
}

Std_ReturnType SecPdu_Send(uint8_t messageIndex, const uint8_t *payload, const uint8_t *challenge)
{
    SecPdu_Freshness fresh;
    Std_ReturnType result;

    result = E_NOT_OK;
    fresh.counter = 0U; /* 送る側が、次の値を入れる */
    fresh.challenge = challenge;
    if ((!Initialized) || (payload == NULL) || (messageIndex >= Bsw_Ecu.messageCount))
    {
        /* 準備ができていないか、中身がないか、表にない番号。送らない */
    }
    else if ((challenge == NULL) && (Bsw_Messages[messageIndex].role == BSW_ROLE_COMMAND))
    {
        /* 要求は、問いなしでは送らない。受け手が必ず断る */
    }
    else if (Bsw_Messages[messageIndex].isTx)
    {
        result = SecPduTx_Send(messageIndex, fresh, payload);
    }
    else
    {
        /* 自分が送るメッセージではない */
    }
    return result;
}

/* 要求（COMMAND）だけは、有効な問いがなければ false。ほかのメッセージは問いを使わない */
static bool ReadChallenge(uint8_t messageIndex, uint8_t *challenge)
{
    bool ready;

    ready = (challenge != NULL);
    if (Bsw_Messages[messageIndex].role == BSW_ROLE_COMMAND)
    {
        ready = Challenge_GetValid(messageIndex, challenge);
    }
    else
    {
        /* 問いを使わない。challenge には書かない */
    }
    return ready;
}

/* 認証に通ったら、復号した中身を Payload に入れて E_OK */
static Std_ReturnType Authenticate(uint8_t messageIndex, SecPdu_Freshness fresh, const uint8_t *data)
{
    static SecPdu_Binding binding;
    const Bsw_MessageConfig *message;
    Std_ReturnType result;

    message = &Bsw_Messages[messageIndex];
    result = E_NOT_OK;
    if (data != NULL)
    {
        Csm_AeadInput in;

        SecPdu_Bind(messageIndex, fresh, &binding);
        in.nonce = binding.nonce;
        in.aad = binding.aad;
        in.aadLength = binding.aadLength;
        in.input = &data[SECPDU_COUNTER_LENGTH];
        in.inputLength = message->payloadLength;
        in.tag = &data[SECPDU_COUNTER_LENGTH + message->payloadLength];
        result = Csm_AeadDecrypt(message->keyId, in, Payload);
    }
    else
    {
        /* 確かめるものがない。認証に失敗したのと同じ扱いにする */
    }
    return result;
}

static void VerifyAndDeliver(uint8_t messageIndex, uint64_t counter, const uint8_t *data)
{
    static uint8_t challenge[CHALLENGE_LENGTH];
    const Bsw_MessageConfig *message;
    SecPdu_Freshness fresh;

    message = &Bsw_Messages[messageIndex];
    fresh.counter = counter;
    /* 問いを使う要求だけ、問いも認証の計算に入れる */
    fresh.challenge = (message->role == BSW_ROLE_COMMAND) ? challenge : NULL;
    if (counter <= SecPduHeld_GetLast(messageIndex))
    {
        Dem_Report("FRESHNESS_FAILED", message->name);
    }
    else if (!ReadChallenge(messageIndex, challenge))
    {
        /* 止めておいた要求は、ここか、次の認証（別の問い）で断る。カウンターは変えない */
        Dem_Report("CHALLENGE_MISSING", message->name);
    }
    else
    {
        if ((data == NULL) || (Authenticate(messageIndex, fresh, data) != E_OK))
        {
            Dem_Report("AUTH_FAILED", message->name);
        }
        else
        {
            SecPduHeld_Add(messageIndex, counter, Payload);
        }
        SecPdu_Wipe(Payload, sizeof(Payload));
    }
}

void SecPdu_RxIndication(uint32_t canId, const uint8_t *data, uint8_t length)
{
    if (Initialized && (data != NULL))
    {
        static SecPdu_ParseResult parsed;
        SecPdu_ParseTable table;
        SecPdu_Frame frame;

        table.entries = ParseTable;
        table.length = Bsw_Ecu.messageCount;
        frame.data = data;
        frame.canId = canId;
        frame.length = length;
        /* 形を確かめてから、認証に進む。ここで断っても、カウンターは変えない */
        SecPdu_Parse(table, frame, &parsed);
        if (parsed.status == SECPDU_PARSE_BAD_LENGTH)
        {
            Dem_Report("LENGTH_INVALID", Bsw_Messages[parsed.messageIndex].name);
        }
        else if (parsed.status == SECPDU_PARSE_OK)
        {
            VerifyAndDeliver(parsed.messageIndex, parsed.counter, data);
        }
        else
        {
            /* 受け取るメッセージではない。ほかの ECU 宛てなので、記録もしない */
        }
    }
    else
    {
        /* 準備ができていないか、中身がない。何も受け入れない */
    }
}
