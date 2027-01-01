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
#define BEFORE_10S_AT_PERIOD (999U) /* SWC は、生成器が計算した回数のまま確かめる */
#define CHECK_AT_PERIOD (30U)       /* 300 ms（SWR-053） */
#define START_AT_PERIOD (20U)       /* 200 ms（SWR-052） */
#elif TEST_STEP_PERIOD_MS == 20U
#define BEFORE_10S_AT_PERIOD (499U)
#define CHECK_AT_PERIOD (15U)
#define START_AT_PERIOD (10U)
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
