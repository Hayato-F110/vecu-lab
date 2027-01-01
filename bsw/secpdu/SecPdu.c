/* 守られた CAN フレームの窓口と、受ける側（SWR-010〜SWR-015）。
 * 送る側は SecPdu_Tx.c、保存を待つフレームは SecPdu_Held.c、フレームの並びは SecPdu_Bind.h */
#include "SecPdu.h"

#include <stddef.h>

#include "Bsw_Cfg.h"
#include "Challenge.h"
#include "Csm.h"
#include "Csm_Types.h"
#include "Dem.h"
#include "NvM.h"
#include "SecPdu_Bind.h"
#include "SecPdu_Held.h"
#include "SecPdu_Parse.h"
#include "SecPdu_Tx.h"

static Std_ReturnType SaveFirst(uint8_t messageIndex, Std_ReturnType read, uint64_t stored);
static Std_ReturnType LoadCounter(uint8_t messageIndex);
static uint8_t ReadChallenge(uint8_t messageIndex, uint8_t *challenge);
static Std_ReturnType Authenticate(uint8_t messageIndex, SecPdu_Freshness fresh, const uint8_t *data);
static void FillParseEntry(uint8_t messageIndex);
static void Accept(uint8_t messageIndex, SecPdu_Freshness fresh, const uint8_t *data);
static void VerifyAndDeliver(uint8_t messageIndex, uint64_t counter, const uint8_t *data);

static SecPdu_ParseEntry ParseTable[BSW_MAX_MESSAGES]; /* 設定の表から、外側の解析に要る欄だけを写す */
static uint8_t DecryptedPayload[BSW_MAX_PAYLOAD];      /* 復号した中身。使い終わったら、すぐ消す */
static uint8_t Initialized;

/* 使い終わった作業用の値を 0 に戻すための、空の値 */

/* 送り手の予約と、ない時のファイルは、起動のときに保存しておく。
 * 動き始めてからだと、最初の解錠で、問いの期限の中の保存が増える */
static Std_ReturnType SaveFirst(uint8_t messageIndex, Std_ReturnType read, uint64_t stored)
{
    const Bsw_MessageConfig *message;
    Std_ReturnType result;

    message = &Bsw_Messages[messageIndex];
    result = E_OK;
    if (message->isTx == TRUE)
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
    if (result != E_OK)
    {
        Dem_Report(DEM_NVM_WRITE_FAILED, message->name);
    }
    else
    {
        /* できた */
    }
    return result;
}

/* 起動のとき、保存した値を読む */
static Std_ReturnType LoadCounter(uint8_t messageIndex)
{
    const Bsw_MessageConfig *message;
    static uint64_t stored;
    Std_ReturnType read;
    Std_ReturnType result;

    message = &Bsw_Messages[messageIndex];
    stored = 0U;
    result = E_NOT_OK;
    read = NvM_ReadCounter(message->dataId, &stored);
    SecPduHeld_SetCounter(messageIndex, stored);
    if (read == E_NOT_OK)
    {
        /* 壊れた値で動くと、再送を受け入れたり nonce を使い回したりする。動かさない */
        Dem_Report(DEM_NVM_COUNTER_INVALID, message->name);
    }
    else
    {
        result = SaveFirst(messageIndex, read, stored);
    }
    stored = 0U;
    return result;
}

static void FillParseEntry(uint8_t messageIndex)
{
    ParseTable[messageIndex].canId = Bsw_Messages[messageIndex].canId;
    ParseTable[messageIndex].payloadLength = Bsw_Messages[messageIndex].payloadLength;
    ParseTable[messageIndex].isTx = Bsw_Messages[messageIndex].isTx;
}

Std_ReturnType SecPdu_Init(void)
{
    uint8_t i;
    Std_ReturnType result;

    result = E_OK;
    Initialized = FALSE;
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
    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        if (result == E_OK)
        {
            result = LoadCounter(i);
            FillParseEntry(i);
        }
        else
        {
            /* 表に入らないか、前のメッセージで失敗した。残りは読まない */
        }
    }
    if (result == E_OK)
    {
        Initialized = TRUE;
    }
    else
    {
        /* 理由は記録した。動かさない */
    }
    return result;
}

void SecPdu_DeInit(void)
{
    Initialized = FALSE;
    SecPduHeld_Init();
}

Std_ReturnType SecPdu_Transmit(uint8_t messageIndex, const uint8_t *payload)
{
    Std_ReturnType result;
    uint8_t usable;

    result = E_NOT_OK;
    if ((payload != NULL) && (messageIndex < Bsw_Ecu.messageCount))
    {
        usable = TRUE;
    }
    else
    {
        usable = FALSE;
    }
    if ((usable == TRUE) && (Bsw_Messages[messageIndex].role == BSW_ROLE_COMMAND))
    {
        result = Challenge_Request(messageIndex, payload); /* 問いが届いてから送る */
    }
    else if (usable == TRUE)
    {
        result = SecPdu_Send(messageIndex, payload, NULL);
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
    uint8_t usable;
    uint8_t unprotected;

    result = E_NOT_OK;
    fresh.counter = 0U; /* 送る側が、次の値を入れる */
    fresh.challenge = challenge;
    if ((Initialized == TRUE) && (payload != NULL) && (messageIndex < Bsw_Ecu.messageCount))
    {
        usable = TRUE;
    }
    else
    {
        usable = FALSE;
    }
    /* 要求は、問いなしでは送らない。受け手が必ず断る */
    if ((usable == TRUE) && (challenge == NULL) && (Bsw_Messages[messageIndex].role == BSW_ROLE_COMMAND))
    {
        unprotected = TRUE;
    }
    else
    {
        unprotected = FALSE;
    }
    if ((usable == TRUE) && (unprotected == FALSE) && (Bsw_Messages[messageIndex].isTx == TRUE))
    {
        result = SecPduTx_Send(messageIndex, fresh, payload);
    }
    else
    {
        /* 準備ができていないか、中身・問いがないか、自分が送るメッセージではない。送らない */
    }
    return result;
}

/* 要求（COMMAND）だけは、有効な問いがなければ FALSE。ほかのメッセージは問いを使わない */
static uint8_t ReadChallenge(uint8_t messageIndex, uint8_t *challenge)
{
    uint8_t ready;

    if (challenge != NULL)
    {
        ready = TRUE;
    }
    else
    {
        ready = FALSE;
    }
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

/* 認証に通ったら、復号した中身を DecryptedPayload に入れて E_OK */
static Std_ReturnType Authenticate(uint8_t messageIndex, SecPdu_Freshness fresh, const uint8_t *data)
{
    static const SecPdu_Binding noBinding = {.aadLength = 0U};
    static SecPdu_Binding binding;
    const Bsw_MessageConfig *message;
    Std_ReturnType result;
    Csm_AeadInput in;

    message = &Bsw_Messages[messageIndex];
    result = E_NOT_OK;
    if (data != NULL)
    {
        SecPdu_Bind(messageIndex, fresh, &binding);
        in.nonce = binding.nonce;
        in.aad = binding.aad;
        in.aadLength = binding.aadLength;
        in.input = &data[SECPDU_COUNTER_LENGTH];
        in.inputLength = message->payloadLength;
        in.tag = &data[SECPDU_COUNTER_LENGTH + message->payloadLength];
        result = Csm_AeadDecrypt(message->keyId, in, DecryptedPayload);
    }
    else
    {
        /* 確かめるものがない。認証に失敗したのと同じ扱いにする */
    }
    binding = noBinding;
    return result;
}

static void VerifyAndDeliver(uint8_t messageIndex, uint64_t counter, const uint8_t *data)
{
    static uint8_t challenge[CHALLENGE_LENGTH];
    const Bsw_MessageConfig *message;
    SecPdu_Freshness fresh;
    uint64_t last;
    uint8_t ready;

    message = &Bsw_Messages[messageIndex];
    fresh.counter = counter;
    fresh.challenge = NULL;
    if (message->role == BSW_ROLE_COMMAND)
    {
        fresh.challenge = challenge; /* 問いを使う要求だけ、問いも認証の計算に入れる */
    }
    else
    {
        /* 問いを使わない */
    }
    last = SecPduHeld_GetLast(messageIndex);
    ready = ReadChallenge(messageIndex, challenge);
    if (counter <= last)
    {
        Dem_Report(DEM_FRESHNESS_FAILED, message->name);
    }
    else if (ready == FALSE)
    {
        /* 止めておいた要求は、ここか、次の認証（別の問い）で断る。カウンターは変えない */
        Dem_Report(DEM_CHALLENGE_MISSING, message->name);
    }
    else if (data != NULL)
    {
        Accept(messageIndex, fresh, data);
    }
    else
    {
        /* 起きない。SecPdu_RxIndication が確かめた */
    }
    SecPdu_Wipe(challenge, CHALLENGE_LENGTH);
}

/* 認証に通ったフレームだけを、カウンターの保存へ進める */
static void Accept(uint8_t messageIndex, SecPdu_Freshness fresh, const uint8_t *data)
{
    Std_ReturnType result;

    result = E_NOT_OK;
    if (data != NULL)
    {
        result = Authenticate(messageIndex, fresh, data);
    }
    else
    {
        /* 確かめるものがない。認証に失敗したのと同じ扱いにする */
    }
    if (result != E_OK)
    {
        Dem_Report(DEM_AUTH_FAILED, Bsw_Messages[messageIndex].name);
    }
    else
    {
        SecPduHeld_Add(messageIndex, fresh.counter, DecryptedPayload);
    }
    SecPdu_Wipe(DecryptedPayload, BSW_MAX_PAYLOAD);
}

void SecPdu_RxIndication(uint32_t canId, const uint8_t *data, uint8_t length)
{
    static const SecPdu_ParseResult noResult = {.status = SECPDU_PARSE_IGNORED};
    static SecPdu_ParseResult parsed;
    SecPdu_ParseTable table;
    SecPdu_Frame frame;

    parsed.status = SECPDU_PARSE_IGNORED;
    if ((Initialized == TRUE) && (data != NULL))
    {
        table.entries = ParseTable;
        table.length = Bsw_Ecu.messageCount;
        frame.data = data;
        frame.canId = canId;
        frame.length = length;
        /* 形を確かめてから、認証に進む。ここで断っても、カウンターは変えない */
        SecPdu_Parse(table, frame, &parsed);
    }
    else
    {
        /* 準備ができていないか、中身がない。何も受け入れない */
    }
    if (parsed.status == SECPDU_PARSE_BAD_LENGTH)
    {
        Dem_Report(DEM_LENGTH_INVALID, Bsw_Messages[parsed.messageIndex].name);
    }
    else if (parsed.status == SECPDU_PARSE_OK)
    {
        VerifyAndDeliver(parsed.messageIndex, parsed.counter, data);
    }
    else
    {
        /* 受け取るメッセージではない。ほかの ECU 宛てなので、記録もしない */
    }
    parsed = noResult;
}
