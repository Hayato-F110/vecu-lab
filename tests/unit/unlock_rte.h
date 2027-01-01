/* スマートアンロックの単体テストの、RTE の代役と道具。SWC が読む値を決め、書いた値を覚える */
#ifndef UNLOCK_RTE_H
#define UNLOCK_RTE_H

#include "Rte.h"

#define NOT_WRITTEN (0xFFU) /* まだ書かれていない。どの名前の値とも違う値 */

/* 初めの状態に戻す。ドアは閉、車速は 0、要求はなし */
void Fake_Reset(void);

/* SWC が読む値 */
void Fake_SetDoor(DoorState_t door);
void Fake_SetDoorResult(Std_ReturnType result);
void Fake_SetSpeed(VehicleSpeed_t speed);
void Fake_SetSpeedResult(Std_ReturnType result);
/* 錠の状態。初めは、解錠で、指示のとおりにすぐ動く。Fake_StopLock のあとは、指示が来ても動かない */
void Fake_StopLock(void);
void Fake_RepairLock(void);
void Fake_SetLockState(LockState_t state);
void Fake_SetLockResult(Std_ReturnType result);

/* SWC が最後に書いた値と、書いた・読んだ回数 */
LockCommand_t Fake_Lock(void);
uint32_t Fake_LockWrites(void);
FaultState_t Fake_Fault(void);
uint32_t Fake_FaultWrites(void);
FaultState_t Fake_SpeedLost(void);
uint32_t Fake_SpeedLostWrites(void);
FaultState_t Fake_LockFault(void);
uint32_t Fake_LockFaultWrites(void);
UnlockDenied_t Fake_Denied(void);
uint32_t Fake_DeniedCount(void);
VehicleMotion_t Fake_Motion(void);
uint32_t Fake_MotionWrites(void);
uint32_t Fake_SpeedReads(void);

/* SWC を count 周期動かす。SendRequest は、要求を届けて1周期動かす */
void Steps(uint32_t count);
void SendRequest(KeyRequest_t request);
void RequestUnlock(void);

#endif
