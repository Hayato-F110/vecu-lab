/* ファジングの全部のファイルが共有する約束：起きたことの記録、起動のときに決まる値、代役の状態、入力の進み。
 * 模型の約束は fuzz_model.h、照らし合わせの約束は fuzz_check.h。
 * 書き換えられる値は、持ち主の .c が static で持つ。読むときは Get、書き換えるときは Edit の関数を通す
 * （書き換える所を、Edit で探せるように） */
#ifndef FUZZ_H
#define FUZZ_H

#include <linux/can.h>
#include <stddef.h>

#include "Bsw_Cfg.h"
#include "Csm_Types.h"
#include "NvM.h"
#include "Std_Types.h"

#define MAX_OPS (48U)   /* CanIf が1周期に読む上限（64）より小さくする */
#define MAX_ITEMS (32U) /* 周期の始めに、待っていた分がまとめて渡ることがある */
#define SLOTS (8U)
#define COUNTER_RESERVE (1024U)
#define INTERFACE ("fuzz0")
/* フレームの形（docs/standard/02-requirements.md）：[カウンター][暗号文][認証タグ]。ECU の定数は使わない */
#define COUNTER_BYTES (8U)
#define TAG_BYTES (16U)
/* 鍵の更新の中身：[替える鍵の番号 1][0 が7つ][新しい鍵 16] */
#define UPDATE_ZEROS_AT (1U)
#define UPDATE_ZEROS (7U)
#define UPDATE_KEY_AT (8U)
#define DIGEST_START (0xCBF29CE484222325U) /* 要約（ハッシュ）の始めの値。方式は FNV-1a の 64 ビット */
#define HOLD_CYCLES (20U)                  /* 200 ms。これ以上待った分は渡さない（SWR-024） */
#define SPEED_CYCLES (50U)                 /* 500 ms。渡した車速を使ってよい時間（SWR-042） */
#define SAME (0)                           /* memcmp・strcmp の、同じときの値 */
#define NONE (0U)                          /* 数えた結果が、1つもない */

/* ---- 起きたこと・起きるはずのこと ---- */

typedef enum
{
    ITEM_EVENT,   /* Dem_Report */
    ITEM_COUNTER, /* カウンターの保存の頼み。length は、両方の欄に書くなら 1 */
    ITEM_KEY,     /* 鍵の保存 */
    ITEM_RTE,     /* SWC への受け渡し */
    ITEM_LOST,    /* SWC の値を「分からない」にする */
    ITEM_TX       /* 送信 */
} ItemKind;

typedef struct
{
    ItemKind kind;
    uint8_t ok;
    const char *event;
    const char *source;
    uint32_t id; /* data_id・鍵の番号・メッセージの番号・CAN ID */
    uint64_t value;
    uint8_t length;
    uint8_t data[CANFD_MAX_DLEN];
    uint64_t stored; /* そのとき保存ずみだったカウンター（比べない。F-3 で使う） */
} Item;

typedef struct
{
    Item items[MAX_ITEMS];
    uint32_t count; /* MAX_ITEMS を超えても数える（あふれたことが、数の違いとして見つかるように） */
} ItemList;

/* ---- 起動のときに、設定から決まる値。あとは変わらない ---- */

typedef struct
{
    uint8_t commands[BSW_MAX_MESSAGES]; /* 問いを使う要求（解錠・車速）の番号 */
    uint8_t commandCount;
    uint8_t updateIndex;
    uint8_t speedIndex;
    uint8_t unlockKeyId;
    uint8_t updateKeyId;
    uint8_t speedKeyId;
    uint8_t isSender; /* ecu_a：要求の送り手 */
    uint8_t isTracing;
    uint8_t updateKey[CSM_KEY_LENGTH];
    uint8_t speedKey[CSM_KEY_LENGTH];
    uint8_t peerKey[CSM_KEY_LENGTH];
    const char *onlyRule; /* 1つの決まりだけを見る（mutate.py が使う） */
} FuzzSetup;

/* ---- 代役（不揮発メモリー・乱数・時計）の状態 ---- */

/* 頼まれた保存。waited が delay になると終わる */
typedef struct
{
    NvM_Status status;
    uint64_t value;
    uint32_t delay;
    uint32_t waited;
    uint8_t fails;
    uint8_t own; /* 届いたフレーム自身の番号（捨てたフレームの番号の保存ではない） */
} Save;

/* わざと起こす失敗 */
typedef struct
{
    uint8_t counter;
    uint8_t keySave;
    uint8_t random;
    uint8_t tx;
} Failures;

typedef struct
{
    uint32_t tick;
    uint32_t startTick;
    uint32_t randomCalls;
    uint32_t readError; /* この周期の受信の読み取りの失敗（0 なら、届いていない） */
    Failures fail;
    uint8_t lateFailure; /* 次の周期の始めに渡すときの、失敗の種類 */
    uint8_t inFlight;    /* 届いたフレームを、本物が処理している */
    uint8_t useSwc;      /* ecu_b：代役の SWC が、届いた車速から車の状態を決める */
    uint8_t hasStored[BSW_MAX_MESSAGES];
    uint8_t saveFails[BSW_MAX_MESSAGES];
    uint32_t saveDelay[BSW_MAX_MESSAGES]; /* 次に頼まれる保存が、終わるまでの周期 */
    uint64_t stored[BSW_MAX_MESSAGES];
    Save saves[BSW_MAX_MESSAGES];
    uint8_t unlockKey[CSM_KEY_LENGTH];
    uint64_t lastUnlock; /* SWC に渡った、最後の解錠の要求の番号 */
    uint64_t lastSpeed;  /* SWC に渡った、最後の車速の番号 */
    uint32_t motionTick; /* SWC が車の状態を最後に知らせた周期 */
} World;

/* ---- 入力の進みと、いま届いているフレーム ---- */

typedef enum
{
    FROM_INPUT,
    FROM_REPLAY,
    FROM_STASH
} FrameOrigin;

typedef struct
{
    struct canfd_frame frame;
    uint32_t size;
    FrameOrigin origin;
    uint8_t failure;     /* 処理する間に起こす失敗の種類 */
    uint8_t wasValid;    /* 取っておいたときに流していれば、通っていた */
    uint8_t choseOldKey; /* わざと、前の解錠用の鍵で作った（作ったあとで鍵が替わったものは数えない） */
} IncomingFrame;

typedef struct
{
    size_t inputSize;
    size_t inputUsed;
    uint32_t opsUsed;
    uint8_t hasFirst; /* 周期の最初のフレームを current に作ってある */
    uint8_t hasNext;  /* 同じ周期に、次のフレームも届く */
    IncomingFrame current;
} Flow;

enum
{
    OP_RAW,
    OP_BUILD_FIRST,
    OP_BUILD_LAST = 6,
    OP_BREAK,
    OP_REPLAY,
    OP_STASH,
    OP_UNSTASH,
    OP_TIME_FIRST,
    OP_TIME_LAST,
    OP_RESTART,
    OP_READ_ERROR,
    OP_KEY,
    OP_MOTION,
    OP_SAVE,
    OP_COUNT
};

/* 入力から作る鍵・中身の種類 */
enum
{
    KIND_UNLOCK_KEY = 1,
    KIND_UPDATE_KEY,
    KIND_PEER_KEY,
    KIND_NEW_KEY,
    KIND_FILL,
    KIND_RANDOM,
    KIND_SPEED_KEY
};

/* ---- fuzz_common.c：記録と、数・番号の助け ---- */
ItemList *Fuzz_Actual(void);
ItemList *Fuzz_Expected(void);
void Fuzz_ClearItems(void);
/* 記録を1つ足す。あふれたら、最後の置き場に書く */
Item *Fuzz_AddActual(ItemKind kind);
Item *Fuzz_AddExpected(ItemKind kind);
/* 試験の側の誤り（NULL など）なら止める */
void Fuzz_Require(uint8_t ok);
uint32_t Fuzz_Min(uint32_t a, uint32_t b);
/* 1つ増やす。いちばん大きい値なら、そのまま */
uint32_t Fuzz_Next(uint32_t value);
/* value を count で割った余り。count は 0 にしない */
uint8_t Fuzz_Pick(uint8_t value, uint8_t count);
uint64_t Fuzz_Mix(uint64_t digest, uint64_t value); /* 要約に、値を1つ混ぜる */
/* 試験のための鍵や中身を、番号から作る（値をファイルにも、この文にも書かない） */
uint64_t Fuzz_Seed(uint32_t kind, uint32_t number);
void Fuzz_Derive(uint8_t *out, uint32_t length, uint64_t seed);
void Fuzz_PutNumber(uint8_t *out, uint64_t value, uint32_t length);
uint64_t Fuzz_GetNumber(const uint8_t *in, uint32_t length);
uint8_t Fuzz_IsZero(const uint8_t *data, uint32_t length);

/* ---- fuzz_setup.c：起動のときに決まる値と、設定から番号を引く助け ---- */
const FuzzSetup *Fuzz_GetSetup(void);
void Fuzz_Prepare(void);
uint8_t Fuzz_IndexOfDataId(uint32_t dataId);
uint8_t Fuzz_IndexOfCanId(uint32_t canId, uint8_t isTx);
/* 要求・開始の合図・問いの番号から、その組の要求の番号。組に入らないメッセージなら BSW_MAX_MESSAGES */
uint8_t Fuzz_CommandOf(uint8_t index);
uint8_t Fuzz_IsSpeed(uint8_t index);
uint8_t Fuzz_FrameLength(uint8_t index);

/* ---- fuzz_report.c：届いた場面の数、違反、結果の表示 ---- */
void Fuzz_Saw(const char *name);
void Fuzz_CountFrame(void);
void Fuzz_PrintSummary(void);
void Fuzz_Violation(const char *rule, const char *text);
void Fuzz_TraceItems(void);
uint8_t Fuzz_IsAbandoned(void); /* 決まりが破れたので、この入力は捨てる */
/* 入力1つの要約。始める・混ぜる・読む・全体の要約に足す */
void Fuzz_StartDigest(void);
void Fuzz_MixBytes(const uint8_t *data, size_t length);
uint64_t Fuzz_GetDigest(void);
/* 全体の要約に足し、入力を1つ数える。前の数を返す */
void Fuzz_AddDigest(void);
uint32_t Fuzz_CountInput(void);

/* ---- fuzz_fakes.c ---- */
const World *Fuzz_GetWorld(void);
World *Fuzz_EditWorld(void);
Std_ReturnType Real_Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload);
/* 周期の始め：時間がたった保存を終わらせる */
void Fuzz_AdvanceSaves(void);

/* ---- fuzz_input.c：入力のバイト列 ---- */
const Flow *Fuzz_GetFlow(void);
Flow *Fuzz_EditFlow(void);
void Fuzz_StartInput(const uint8_t *data, size_t size);
uint8_t Fuzz_TakeByte(void);
uint8_t Fuzz_TakePick(uint8_t count); /* 1バイト読み、count で割った余り */
uint64_t Fuzz_TakeNumber(uint32_t bytes);
void Fuzz_ChooseFailure(uint8_t choice);
/* 操作を1つ使う。もう進められないなら FALSE */
uint8_t Fuzz_IsRunning(void);
void Fuzz_UseOperation(void);

/* ---- fuzz_frame.c・fuzz_build.c：フレーム ---- */
void Fuzz_BuildFrame(IncomingFrame *incoming);
void Fuzz_BreakFrame(IncomingFrame *incoming);
void Fuzz_ForgetStash(void); /* 前の入力で取っておいたフレームは、忘れる */
void Fuzz_StashFrame(void);
/* フレームの操作なら、Flow の current に作って TRUE */
uint8_t Fuzz_MakeFrame(uint8_t op);
void Fuzz_FinishFrame(void);

/* ---- fuzz_cycle.c ---- */
void Fuzz_RunCycle(void);

/* ---- fuzz_start.c：起動と、入力の始め ---- */
void Fuzz_Start(void);
void Fuzz_Reset(void);
void Fuzz_ChooseSave(uint8_t index, uint8_t choice);
void Fuzz_ReportMotion(uint8_t motion);

#endif
