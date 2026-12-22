/* 基本ソフト（BSW）の層の口。上の層は下の層の「口」だけを使う。
 *   RTE → SecPdu（暗号化・認証・再送の検知。SecOC に当たる） → Csm → Crypto（wolfSSL を呼ぶのはここだけ）
 *                                                         → CanIf（SocketCAN を呼ぶのはここだけ）
 *   RTE → IoHwAb（ドア・錠・キーの模擬とのやり取り）
 */
#ifndef BSW_H
#define BSW_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "Std_Types.h"

/* ---- 生成した設定の形（中身は Bsw_Cfg.c） ---- */
typedef struct
{
    const char *name;
    uint32_t canId;
    uint16_t dataId;
    uint8_t keyId;
    uint8_t payloadLength;
    bool isTx;
} Bsw_MessageConfig;

typedef struct
{
    void (*entry)(void);
    uint32_t periodTicks;
} Os_TaskConfig;

#define BSW_MAX_MESSAGES (8U)
#define BSW_MAX_PAYLOAD (40U)

extern const char *const Bsw_EcuName;
extern const uint32_t Bsw_TickMs;
extern const Bsw_MessageConfig Bsw_Messages[];
extern const uint8_t Bsw_MessageCount;
extern const char *const Bsw_IoNames[];
extern const uint8_t Bsw_IoCount;
extern const Os_TaskConfig Os_Tasks[];
extern const uint8_t Os_TaskCount;

/* ---- 生成した RTE が持つ入口 ---- */
Std_ReturnType Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload);
Std_ReturnType Rte_OnIo(uint8_t ioIndex, uint8_t value);

/* ---- SecPdu：守られたフレームの形は [カウンター 8][暗号文 n][認証タグ 16] ---- */
#define SECPDU_COUNTER_LENGTH (8U)
#define SECPDU_TAG_LENGTH (16U)
#define SECPDU_OVERHEAD (SECPDU_COUNTER_LENGTH + SECPDU_TAG_LENGTH)
#define SECPDU_MAX_FRAME (SECPDU_OVERHEAD + BSW_MAX_PAYLOAD)

Std_ReturnType SecPdu_Init(void);
Std_ReturnType SecPdu_Transmit(uint8_t messageIndex, const uint8_t *payload);
void SecPdu_RxIndication(uint32_t canId, const uint8_t *data, uint8_t length);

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
} Csm_AeadInput;

Std_ReturnType Csm_Init(void);
Std_ReturnType Csm_AeadEncrypt(uint8_t keyId, const Csm_AeadInput *in, uint8_t *output, uint8_t *tag);
Std_ReturnType Csm_AeadDecrypt(uint8_t keyId, const Csm_AeadInput *in, const uint8_t *tag, uint8_t *output);

/* ---- Crypto：暗号ドライバー ---- */
Std_ReturnType Crypto_Encrypt(const uint8_t *key, const Csm_AeadInput *in, uint8_t *output, uint8_t *tag);
Std_ReturnType Crypto_Decrypt(const uint8_t *key, const Csm_AeadInput *in, const uint8_t *tag,
                              uint8_t *output);

/* ---- NvM：電源を切っても残す値。ファイルで真似る ---- */
Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value); /* 工場出荷の状態（なし）は E_NO_DATA */
Std_ReturnType NvM_WriteCounter(uint16_t blockId, uint64_t value);
Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key);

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
void Os_RunTick(void);
int EcuM_Run(int argc, char *const argv[]);

#endif
