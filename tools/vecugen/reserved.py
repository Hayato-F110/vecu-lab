"""設定の名前に使えない言葉の一覧。C にできない名前を、コンパイラーより先に断るために使う。

BSW_NAMES が bsw/include/ のヘッダーと同じことは、tests/gen/test_reserved_names.py が確かめる。
"""

# C11 の予約語（6.4.1）と、stdbool.h・stddef.h の名前と、stdint.h の型（7.20.1）。
# stdint.h の定数（UINT8_MAX など）は並べない
# 下線で始まる予約語（_Bool など）は、名前の形の決まり（スキーマ）が断るので、並べない
C_WORDS = frozenset(
    """
    auto break case char const continue default do double else enum extern float for goto if inline int
    long register restrict return short signed sizeof static struct switch typedef union unsigned void
    volatile while
    bool true false NULL offsetof size_t ptrdiff_t wchar_t max_align_t
    int8_t int16_t int32_t int64_t uint8_t uint16_t uint32_t uint64_t
    int_least8_t int_least16_t int_least32_t int_least64_t
    uint_least8_t uint_least16_t uint_least32_t uint_least64_t
    int_fast8_t int_fast16_t int_fast32_t int_fast64_t
    uint_fast8_t uint_fast16_t uint_fast32_t uint_fast64_t
    intptr_t uintptr_t intmax_t uintmax_t
    """.split()
)

# bsw/include/ のヘッダーが決める名前の全部。ヘッダーを変えたら、ここも直す
BSW_NAMES = frozenset(
    """
    BSWM_H BSW_CFG_H CANIF_H CHALLENGE_H CRYPTO_H CSM_H CSM_TYPES_H DEM_H ECUM_H IOHWAB_H KEYM_H NVM_H
    OS_H RTE_CBK_H SECPDU_H CSM_TAG_LENGTH
    BSW_MAX_MESSAGES BSW_MAX_PAYLOAD BSW_ROLE_CHALLENGE BSW_ROLE_COMMAND BSW_ROLE_KEY_UPDATE
    BSW_ROLE_PLAIN BSW_ROLE_START Bsw_Ecu Bsw_EcuConfig Bsw_IoKeepsLast Bsw_IoNames Bsw_MessageConfig
    Bsw_MessageRole Bsw_Messages
    BSWM_MOTION_MOVING BSWM_MOTION_STOPPED BSWM_MOTION_UNKNOWN BswM_GetVehicleMotion BswM_Init
    BswM_SetVehicleMotion
    CanIf_Init CanIf_MainFunction CanIf_Transmit
    CHALLENGE_LENGTH Challenge_GetValid Challenge_Init Challenge_MainFunction Challenge_OnArrival
    Challenge_OnChallenge Challenge_OnLost Challenge_OnStart Challenge_Request Challenge_Use
    Crypto_Decrypt Crypto_Encrypt Crypto_Random Crypto_Wipe
    CSM_KEY_LENGTH CSM_NONCE_LENGTH Csm_AeadDecrypt Csm_AeadEncrypt Csm_AeadInput Csm_AeadOutput
    Csm_AreKeysEqual Csm_DeInit Csm_Init
    Csm_IsKeyEqual Csm_KeyUpdate Csm_RandomGenerate
    DEM_AUTH_FAILED DEM_CAN_READ_FAILED DEM_CHALLENGE_MISSING DEM_CHALLENGE_TIMEOUT
    DEM_CHALLENGE_UNEXPECTED DEM_COMMAND_INVALID DEM_COUNTER_EXHAUSTED DEM_CYCLES_SKIPPED DEM_FRESHNESS_FAILED
    DEM_IO_INVALID DEM_IO_UNKNOWN DEM_KEY_REPLACED DEM_KEY_STORE_FAILED DEM_KEY_UPDATED
    DEM_KEY_UPDATE_DENIED_MOVING DEM_KEY_UPDATE_DENIED_SPEED_UNKNOWN DEM_LENGTH_INVALID DEM_NVM_BUSY
    DEM_NVM_COUNTER_INVALID DEM_NVM_LATE DEM_NVM_WRITE_FAILED DEM_PAYLOAD_INVALID DEM_RANDOM_FAILED
    DEM_TX_FAILED
    Dem_Report
    E_NOT_OK E_NO_DATA E_OK FALSE TRUE
    EcuM_Run
    IoHwAb_Write
    KEYM_STATUS_LENGTH KEYM_UPDATE_LENGTH KeyM_Init KeyM_OnArrival KeyM_OnUpdate
    NVM_BUSY NVM_DONE NVM_FAILED NvM_GetStatus NvM_Lock NvM_ReadCounter NvM_ReadKey
    NvM_RequestCounter NvM_Start NvM_Status NvM_Stop NvM_Unlock NvM_WriteCounter NvM_WriteKey
    OS_MAX_TASKS Os_AdvanceTick Os_CallTask Os_GetTick Os_MainBody Os_RunTick Os_SkipTicks
    Os_Start Os_TaskConfig Os_Tasks
    Rte_OnCyclesSkipped Rte_OnIo Rte_OnMessage Rte_OnMessageArrived Rte_OnMessageLost Rte_Start
    RTE_E_MAX_AGE_EXCEEDED RTE_E_NEVER_RECEIVED
    SECPDU_COUNTER_LENGTH SECPDU_MAX_FRAME SECPDU_OVERHEAD SECPDU_TAG_LENGTH SecPdu_DeInit SecPdu_DropHeld
    SecPdu_Init
    SecPdu_MainFunction SecPdu_RxIndication SecPdu_Send SecPdu_Transmit
    BITS_PER_BYTE BYTE_MASK NO_BITS STD_TYPES_H Std_ReturnType
    """.split()
)
