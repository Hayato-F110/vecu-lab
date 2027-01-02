/* 生成した RTE（ecu_b）の単体テストの道具。時計の代役と、値を届ける・読む所 */
#ifndef RTE_BENCH_H
#define RTE_BENCH_H

#include "Rte.h"

#define VEHICLE_SPEED (5U) /* config/system.yaml の messages の順。この ECU が送受信するものだけを数える */
#define DOOR_STATE (1U)    /* 同じ設定の、io につなぐ口の順 */
#define DOOR_MAX_AGE (20U) /* 200 ms は、10 ms の周期で 20 回。設定から読まずに書く */
#define LAST_VALID_AGE (19U)
#define SPEED_MAX_AGE (50U) /* 500 ms は、10 ms の周期で 50 回。設定から読まずに書く */
#define LAST_ARRIVED (49U)
#define SOME_TICK (7000U)
#define SPEED_0 (0U)
#define SPEED_3 (3U)
#define SPEED_4 (4U)

/* RTE が読む周期の番号を、試験の変数にする */
void RteBench_UseClock(const uint32_t *tick);

/* 車速のフレームの中身を届ける */
Std_ReturnType RteBench_Receive(uint8_t speed);

/* SWC が読む値。AssertSpeed は、読む関数の戻り値も見る。AssertArrived は、値を見ず、届いていることだけを見る
 */
uint8_t RteBench_ReadSpeed(void);
void RteBench_AssertSpeed(Std_ReturnType result, uint8_t speed);
void RteBench_AssertArrived(void);
uint8_t RteBench_ReadDoor(void);

#endif
