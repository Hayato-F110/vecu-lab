/* RTE への知らせを見ないテストの代役。呼ばれても何もしない */
#include "Rte_Cbk.h"

void Rte_OnMessageArrived(uint8_t messageIndex)
{
    (void)messageIndex;
}

void Rte_OnMessageLost(uint8_t messageIndex)
{
    (void)messageIndex;
}
