/* 再施錠のテストの、Runnable の周期（test_smart_unlock.c） */
#ifndef UNLOCK_PERIOD_H
#define UNLOCK_PERIOD_H

/* 使う側は、先に Rte.h を取り込む（下で、Rte.h の値を替えるため）。
 * 周期を変えても10秒が変わらないことを見るため、CMake が 20 ms の版も作る。
 * BEFORE_10S_AT_PERIOD は、10秒の1回前。SWC の側の回数とは別に、ここに書く */
#ifndef TEST_STEP_PERIOD_MS
#define TEST_STEP_PERIOD_MS (10U)
#endif
#if TEST_STEP_PERIOD_MS == 10U
#define BEFORE_10S_AT_PERIOD (999U)  /* SWC は、生成器が計算した回数のまま確かめる */
#define CHECK_AT_PERIOD (30U)        /* 300 ms（SWR-053） */
#define START_AT_PERIOD (20U)        /* 200 ms（SWR-052） */
#define RELOCK_AT_PERIOD (1000U)     /* 10秒。施錠の周期 */
#define TO_STEP_BEFORE_RELOCK (998U) /* 10秒の2回前 */
#define BEFORE_CHECK (29U)           /* 300 ms の1回前 */
#define TWO_CHECKS (60U)             /* 2回分の確かめ */
#define THREE_CHECKS (90U)           /* 3回分の確かめ */
#define BEFORE_THREE_CHECKS (89U)
#define BEFORE_START (19U)                   /* 200 ms の1回前 */
#define CHECK_TO_BEFORE_RELOCK (969U)        /* 確かめの終わりから、10秒の1回前まで */
#define TWO_CHECKS_AND_BEFORE_RELOCK (1059U) /* 3回目の指示から、10秒の1回前まで */
#define FEW_STEPS_TO_BEFORE_CHECK (24U)      /* FEW_STEPS のあと、300 ms の1回前まで */
#define ONE_STEP_TO_BEFORE_CHECK (28U)       /* 1回のあと、300 ms の1回前まで */
#define LATE_MOVE_TO_BEFORE_RELOCK (997U)    /* 要求の2回あとから、10秒の1回前まで */
#elif TEST_STEP_PERIOD_MS == 20U
#define BEFORE_10S_AT_PERIOD (499U)
#define CHECK_AT_PERIOD (15U)
#define START_AT_PERIOD (10U)
#define RELOCK_AT_PERIOD (500U)
#define TO_STEP_BEFORE_RELOCK (498U)
#define BEFORE_CHECK (14U)
#define TWO_CHECKS (30U)
#define THREE_CHECKS (45U)
#define BEFORE_THREE_CHECKS (44U)
#define BEFORE_START (9U)
#define CHECK_TO_BEFORE_RELOCK (484U)
#define TWO_CHECKS_AND_BEFORE_RELOCK (529U)
#define FEW_STEPS_TO_BEFORE_CHECK (9U)
#define ONE_STEP_TO_BEFORE_CHECK (13U)
#define LATE_MOVE_TO_BEFORE_RELOCK (497U)
#undef SMARTUNLOCK_STEP_RELOCK_TIMEOUT_COUNT
#define SMARTUNLOCK_STEP_RELOCK_TIMEOUT_COUNT (500U)
#undef SMARTUNLOCK_STEP_LOCK_CHECK_COUNT
#define SMARTUNLOCK_STEP_LOCK_CHECK_COUNT (15U)
#undef SMARTUNLOCK_STEP_LOCK_START_WAIT_COUNT
#define SMARTUNLOCK_STEP_LOCK_START_WAIT_COUNT (10U)
#else
#error "この周期の、10秒の回数を足す"
#endif

#endif
