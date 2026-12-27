/* CAN の口。SocketCAN を呼ぶのはここだけ */
#ifndef CAN_IF_H
#define CAN_IF_H

#include "Std_Types.h"

Std_ReturnType CanIf_Init(const char *interfaceName);
Std_ReturnType CanIf_Transmit(uint32_t canId, const uint8_t *data, uint8_t length);
void CanIf_MainFunction(void);

#endif
