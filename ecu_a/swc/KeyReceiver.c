/* キー受付の SWC（SWR-001）。解錠の要求だけを、1回の操作につき1回送る。暗号と CAN は知らない */
#include "Rte.h"

void KeyReceiver_Step(void)
{
    static KeyRequest_t request;
    Std_ReturnType received;
    bool requested;

    request = KEYREQUEST_NONE;
    received = Rte_Receive_KeyReceiver_KeyInput(&request);
    requested = (received == E_OK) && (request == KEYREQUEST_UNLOCK);
    if (requested == true)
    {
        /* 送れなかったことは、BSW が Dem に記録する。ここでは送り直さない（ユーザーがもう一度操作する） */
        (void)Rte_Send_KeyReceiver_UnlockRequest(request);
    }
    else
    {
        /* 操作がない。送らない */
    }
}
