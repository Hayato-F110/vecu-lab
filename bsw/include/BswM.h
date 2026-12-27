/* SWC が知らせた車の状態を持つ（SWR-036。AUTOSAR の BswM に当たる） */
#ifndef BSW_M_H
#define BSW_M_H

#include "Std_Types.h"

#define BSWM_MOTION_UNKNOWN (0U)
#define BSWM_MOTION_MOVING (1U)
#define BSWM_MOTION_STOPPED (2U)

void BswM_Init(void);                       /* 「分からない」に戻す */
void BswM_SetVehicleMotion(uint8_t motion); /* 決まりにない値は「分からない」になる */
uint8_t BswM_GetVehicleMotion(void);

#endif
