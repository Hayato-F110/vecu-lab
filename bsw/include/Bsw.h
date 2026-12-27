/* 基本ソフト（BSW）の層の口。上の層は下の層の「口」だけを使う。
 *   RTE → SecPdu（暗号化・認証・再送の検知。SecOC に当たる） → Csm → Crypto（wolfSSL を呼ぶのはここだけ）
 *         SecPdu ⇔ Challenge（1回だけ使える値「問い」の管理。SecOC の新しさの値の管理 FVM に当たる）
 *         SecPdu ⇔ KeyM（鍵の更新。AUTOSAR の KeyM に当たる） → Csm
 *                                                         → CanIf（SocketCAN を呼ぶのはここだけ）
 *   RTE → BswM（車の状態を持つ。AUTOSAR の BswM に当たる） ← KeyM が聞く
 *   RTE → IoHwAb（ドア・錠・キーの模擬とのやり取り）
 */
#ifndef BSW_H
#define BSW_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "Std_Types.h"

/* ---- 生成した設定の形（中身は Bsw_Cfg.c） ---- */
/* BSW の中での役割。問い（チャレンジ・レスポンス）は、START → CHALLENGE → COMMAND の順に流れる */
typedef enum
{
    BSW_ROLE_PLAIN = 0, /* 役割なし（鍵の更新の返事も、送るだけなのでここ） */
    BSW_ROLE_COMMAND,   /* 問いを認証の計算に含める、守りたい要求 */
    BSW_ROLE_START,     /* 要求の送り手 → 受け手：問いがほしい */
    BSW_ROLE_CHALLENGE, /* 受け手 → 送り手：問い */
    BSW_ROLE_KEY_UPDATE /* 更新の道具 → ECU：新しい鍵 */
} Bsw_MessageRole;

typedef struct
{
    const char *name;
    uint32_t canId;
    uint16_t dataId;
    uint8_t keyId;
    uint8_t payloadLength;
    bool isTx;
    Bsw_MessageRole role;
    uint8_t commandIndex; /* 以下の4つは、問いの役割だけが使う。組になる3つのメッセージの番号 */
    uint8_t startIndex;
    uint8_t challengeIndex;
    uint32_t timeoutTicks; /* 問いの有効期間（受け手）と、問いを待つ時間（送り手） */
    uint8_t targetKeyId;   /* 以下の2つは、KEY_UPDATE だけが使う。替える鍵の番号 */
    uint8_t statusIndex;   /* 替えたあとに送る返事のメッセージの番号 */
} Bsw_MessageConfig;

typedef struct
{
    void (*entry)(void);
    uint32_t periodTicks;
} Os_TaskConfig;

/* この ECU に1つだけの値 */
typedef struct
{
    const char *name;
    uint32_t tickMs;
    /* 保存がこれより長くかかったフレームは渡さない。古い車速を、新しい値と信じないため（SWR-024） */
    uint32_t holdLimitTicks;
    uint8_t messageCount; /* Bsw_Messages の数 */
    uint8_t ioCount;      /* Bsw_IoNames の数 */
    uint8_t taskCount;    /* Os_Tasks の数 */
} Bsw_EcuConfig;

#define BSW_MAX_MESSAGES (8U)
#define BSW_MAX_PAYLOAD (40U)
#define OS_MAX_TASKS (8U)

extern const Bsw_EcuConfig Bsw_Ecu;
extern const Bsw_MessageConfig Bsw_Messages[];
extern const char *const Bsw_IoNames[];
extern const Os_TaskConfig Os_Tasks[];

/* ---- 生成した RTE が持つ入口 ---- */
/* 受け渡す値を、設定の初めの値にする。ほかの Rte_ の関数より先に、1回呼ぶ */
void Rte_Start(void);
Std_ReturnType Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload);
/* 認証に通った新しい値が届いたのに、渡せない。前の値を信じ続けないよう「分からない」にさせる */
void Rte_OnMessageLost(uint8_t messageIndex);
Std_ReturnType Rte_OnIo(uint8_t ioIndex, uint8_t value);

/* ---- SecPdu：守られたフレームの形は [カウンター 8][暗号文 n][認証タグ 16] ---- */
#define SECPDU_COUNTER_LENGTH (8U)
#define SECPDU_TAG_LENGTH (16U)
#define SECPDU_OVERHEAD (SECPDU_COUNTER_LENGTH + SECPDU_TAG_LENGTH)
#define SECPDU_MAX_FRAME (SECPDU_OVERHEAD + BSW_MAX_PAYLOAD)

Std_ReturnType SecPdu_Init(void);
Std_ReturnType SecPdu_Transmit(uint8_t messageIndex, const uint8_t *payload);
void SecPdu_RxIndication(uint32_t canId, const uint8_t *data, uint8_t length);
void SecPdu_MainFunction(void); /* EcuM から、1周期に1回。保存できたフレームを、届いた順に渡す */
/* 鍵が替わった。その鍵で守られ、保存を待っているフレームを、渡さずに捨てさせる */
void SecPdu_DropHeld(uint8_t keyId);
/* 1フレームを守って送る。challenge は認証の計算にだけ含める値（なければ NULL）。Challenge が使う */
Std_ReturnType SecPdu_Send(uint8_t messageIndex, const uint8_t *payload, const uint8_t *challenge);

/* ---- Challenge：問いの管理（SWR-020〜SWR-023）。番号は、どれも COMMAND のメッセージの番号 ---- */
#define CHALLENGE_LENGTH (8U)

void Challenge_Init(void);
/* 1周期に1回、送り手でも受け手でも必ず呼ぶ。送り手の待ち時間切れを見て、受け手の期限の切れた問いを片付ける。
 * 呼ばないと、時計が一周したあとに、古い問いが有効に戻る */
void Challenge_MainFunction(void);
/* 送り手 */
Std_ReturnType Challenge_Request(uint8_t commandIndex, const uint8_t *payload);
void Challenge_OnArrival(uint8_t commandIndex); /* 問いが届いた。時間内かは、ここで決める */
void Challenge_OnChallenge(uint8_t commandIndex, const uint8_t *challenge); /* 保存できた。答える */
/* 届いた問いを渡せなかった（保存の失敗・遅れ、鍵の交換）。待ち時間の数え方を戻す */
void Challenge_OnLost(uint8_t commandIndex);
/* 受け手 */
Std_ReturnType Challenge_OnStart(uint8_t commandIndex, const uint8_t *payload);
bool Challenge_GetValid(uint8_t commandIndex, uint8_t *challenge);
void Challenge_Use(uint8_t commandIndex);

/* ---- BswM：SWC が知らせた車の状態（SWR-036） ---- */
#define BSWM_MOTION_UNKNOWN (0U)
#define BSWM_MOTION_MOVING (1U)
#define BSWM_MOTION_STOPPED (2U)

void BswM_Init(void);                       /* 「分からない」に戻す */
void BswM_SetVehicleMotion(uint8_t motion); /* 決まりにない値は「分からない」になる */
uint8_t BswM_GetVehicleMotion(void);

/* ---- KeyM：鍵の更新（SWR-030〜SWR-037）。中身は [替える鍵の番号 1][0 が7つ][新しい鍵 16] ---- */
#define KEYM_UPDATE_LENGTH (24U)
#define KEYM_STATUS_LENGTH (8U) /* 受け入れた更新のカウンター */

/* 起動のとき、鍵を読んだ直後に1回呼ぶ。持っている鍵のどれか2つが同じ値なら E_NOT_OK（SWR-037）で、
 * first・second に、その2つの鍵の番号を入れる */
Std_ReturnType KeyM_Init(uint8_t *first, uint8_t *second);
/* 認証に通ったとき（保存の前）に呼ぶ。受けた時点の車の状態を覚える */
void KeyM_OnArrival(uint8_t messageIndex);
/* 認証に通り、カウンターを保存したあとに呼ぶ。中身が決まりと違えば E_NOT_OK */
Std_ReturnType KeyM_OnUpdate(uint8_t messageIndex, uint64_t counter, const uint8_t *payload);

/* ---- Csm：上の層は鍵の番号だけを知る ---- */
#define CSM_KEY_LENGTH (16U)
#define CSM_NONCE_LENGTH (12U)

typedef struct
{
    const uint8_t *nonce; /* CSM_NONCE_LENGTH バイト。同じ鍵で2回使わない */
    const uint8_t *aad;   /* 暗号化はしないが、改ざんは検知するデータ */
    uint32_t aadLength;
    const uint8_t *input;
    uint32_t inputLength;
    const uint8_t *tag; /* 復号だけが使う。確かめる認証タグ（SECPDU_TAG_LENGTH バイト） */
} Csm_AeadInput;

/* 暗号化の結果を書く所 */
typedef struct
{
    uint8_t *data; /* 入力と同じ長さ */
    uint8_t *tag;  /* SECPDU_TAG_LENGTH バイト */
} Csm_AeadOutput;

Std_ReturnType Csm_Init(void);
Std_ReturnType Csm_AeadEncrypt(uint8_t keyId, Csm_AeadInput in, Csm_AeadOutput out);
Std_ReturnType Csm_AeadDecrypt(uint8_t keyId, Csm_AeadInput in, uint8_t *output);
/* 新しい鍵を保存し、保存できてから使い始める。失敗したら、前の鍵のまま */
Std_ReturnType Csm_KeyUpdate(uint8_t keyId, const uint8_t *value);
bool Csm_IsKeyEqual(uint8_t keyId, const uint8_t *value);            /* かかる時間から、値を推測させない */
bool Csm_AreKeysEqual(uint8_t firstKeyId, uint8_t secondKeyId);      /* 値を外に出さずに、2つの鍵を比べる */
Std_ReturnType Csm_RandomGenerate(uint8_t *output, uint32_t length); /* 予測できない値 */

/* ---- Crypto：暗号ドライバー ---- */
Std_ReturnType Crypto_Encrypt(const uint8_t *key, Csm_AeadInput in, Csm_AeadOutput out);
Std_ReturnType Crypto_Decrypt(const uint8_t *key, Csm_AeadInput in, uint8_t *output);
Std_ReturnType Crypto_Random(uint8_t *output, uint32_t length);

/* ---- NvM：電源を切っても残す値。ファイルで真似る ---- */
/* NvM_ReadCounter は、NvM_Start の前だけに呼ぶ。保存のスレッドと、置き場所の名前を共用しているため */
Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value); /* 工場出荷の状態（なし）は E_NO_DATA */
/* 終わるまで待つ保存。起動のときに使う。ファイルがなければ作る */
Std_ReturnType NvM_WriteCounter(uint16_t blockId, uint64_t value);
/* 待たない保存。頼んだあと、NvM_GetStatus が NVM_BUSY でなくなるまで、同じ番号を頼まない。
 * both なら、2つの欄の両方に書く（あとで片方が壊れても、前の値に戻らない） */
typedef enum
{
    NVM_FAILED = 0,
    NVM_DONE,
    NVM_BUSY
} NvM_Status;
void NvM_RequestCounter(uint16_t blockId, uint64_t value, bool both);
NvM_Status NvM_GetStatus(uint16_t blockId); /* 最後に頼んだ保存の結果 */
Std_ReturnType NvM_Start(void); /* ここから、頼まれた保存を裏で進める。呼ぶまでは、その場で終える */
void NvM_Stop(void);            /* 途中の保存を終えてから、裏の処理を止める */
Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key); /* ない・壊れているときは E_NOT_OK */
Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key);

/* ---- CanIf ---- */
Std_ReturnType CanIf_Init(const char *interfaceName);
Std_ReturnType CanIf_Transmit(uint32_t canId, const uint8_t *data, uint8_t length);
void CanIf_MainFunction(void);

/* ---- IoHwAb ---- */
Std_ReturnType IoHwAb_Write(uint8_t ioIndex, uint8_t value);

/* ---- Dem：故障とセキュリティの出来事の記録 ---- */
void Dem_Report(const char *event, const char *source);

/* ---- Os / EcuM ---- */
uint32_t Os_GetTick(void);
void Os_AdvanceTick(void); /* 周期の最初に1回。受信もタイマーも SWC も、同じ時刻を見る */
void Os_RunTick(void);
/* body を、OS を始めた状態で1回動かし、終わったら E_OK で戻る。始められなければ、動かさずに E_NOT_OK */
Std_ReturnType Os_Start(void (*body)(void));
Std_ReturnType EcuM_Run(char *const argv[]); /* main の引数。NULL で終わる */

#endif
