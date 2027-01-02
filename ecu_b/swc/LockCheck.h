/* SmartUnlock の中の、錠の担当。指示を出し、錠が動いたかを確かめ、出し直すかを決める（SWR-052〜SWR-054）。
 * 使うのは SmartUnlock.c だけ。車の状態（施錠・解錠のまま など）は、SmartUnlock.c が持つ */
#ifndef LOCKCHECK_H
#define LOCKCHECK_H

#include "Rte.h"

/* 錠について、この周期に分かったこと。状態をどう変えるかは、SmartUnlock.c が決める */
typedef enum
{
    LOCKRESULT_NONE = 0,        /* 変わりない */
    LOCKRESULT_UNSAFE_TO_LOCK,  /* 施錠を確かめる間に、ドアが「閉」でなくなった。出し直さない */
    LOCKRESULT_NOT_LOCKED,      /* 決めた回数だけ出しても、施錠されなかった */
    LOCKRESULT_UNLOCK_REPEATED, /* 解錠の指示を、もう一度出した */
    LOCKRESULT_LATE_UNLOCKED,   /* 前にやめた解錠の指示が、あとで読まれて解錠になった */
    LOCKRESULT_HAND_LOCKED,     /* 指示していないのに、施錠になった */
    LOCKRESULT_HAND_UNLOCKED    /* 指示していないのに、解錠になった */
} LockCheck_Result;

/* 新しい判断の1回目の指示を出し、次の周期から確かめる。前の確かめは捨てる */
void LockCheck_Order(LockCommand_t command);

/* 前の指示の確かめを捨てる。新しい要求が通った周期に、LockCheck_Judge より先に呼ぶ */
void LockCheck_Cancel(void);

/* 毎周期1回呼ぶ。錠の状態を読み、確かめを1周期進め、故障が変われば知らせる */
LockCheck_Result LockCheck_Judge(DoorState_t door, VehicleMotion_t motion);

#endif
