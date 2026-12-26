/* CAN の口（Linux の SocketCAN）。SocketCAN を呼ぶのはこのファイルだけ。CAN FD のフレームだけを扱う */
#include <errno.h>
#include <linux/can.h>
#include <linux/can/raw.h>
#include <net/if.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#include "Bsw.h"

/* 1周期に読むフレームの上限。大量のフレームを送られても、Runnable の実行を止めないため（SWR-016） */
#define MAX_FRAMES_PER_TICK (64U)

static int Socket = -1;
static char Interface[IFNAMSIZ];
static bool Failed = false;
static void Close(void);
static Std_ReturnType Open(void);
static void HandleReadError(int error);

/* 読めないことを記録ずみ。続く間は、くり返し記録しない */

static void Close(void)
{
    if (Socket >= 0)
    {
        (void)close(Socket); /* 失敗しても、この番号はもう使わない */
    }
    else
    {
        /* もう閉じている */
    }
    Socket = -1;
}

static Std_ReturnType Open(void)
{
    struct ifreq request;
    struct sockaddr_can address;
    const int enable = 1;
    Std_ReturnType result = E_NOT_OK;

    (void)memset(&request, 0, sizeof(request));
    (void)memset(&address, 0, sizeof(address));
    (void)memcpy(request.ifr_name, Interface, sizeof(request.ifr_name));
    Socket = socket(PF_CAN, SOCK_RAW | SOCK_NONBLOCK | SOCK_CLOEXEC, CAN_RAW);
    if ((Socket >= 0) && (setsockopt(Socket, SOL_CAN_RAW, CAN_RAW_FD_FRAMES, &enable, sizeof(enable)) == 0) &&
        (ioctl(Socket, SIOCGIFINDEX, &request) == 0))
    {
        address.can_family = AF_CAN;
        address.can_ifindex = request.ifr_ifindex;
        if (bind(Socket, (const struct sockaddr *)&address, sizeof(address)) == 0)
        {
            result = E_OK;
        }
        else
        {
            /* 口につなげない。下で閉じる */
        }
    }
    else
    {
        /* 口を用意できない。下で閉じる */
    }
    if (result != E_OK)
    {
        Close();
    }
    else
    {
        /* 開けた */
    }
    return result;
}

Std_ReturnType CanIf_Init(const char *interfaceName)
{
    Std_ReturnType result = E_NOT_OK;

    if (strlen(interfaceName) < sizeof(Interface))
    {
        (void)strcpy(Interface, interfaceName);
        result = Open();
    }
    else
    {
        /* 名前が長すぎる。切り詰めて、別の口を開かない */
    }
    return result;
}

/* 「届いていない」以外は記録する。口が消えていたら閉じ、次の周期に開き直す（SWR-019） */
static void HandleReadError(int error)
{
    if ((error == EAGAIN) || (error == EINTR))
    {
        Failed = false;
    }
    else
    {
        if (!Failed)
        {
            Dem_Report("CAN_READ_FAILED", Interface);
        }
        else
        {
            /* 記録ずみ */
        }
        Failed = true;
        if (error == ENODEV)
        {
            Close();
        }
        else
        {
            /* 口は残っている。次の周期も、同じ口から読む */
        }
    }
}

Std_ReturnType CanIf_Transmit(uint32_t canId, const uint8_t *data, uint8_t length)
{
    struct canfd_frame frame;
    Std_ReturnType result = E_NOT_OK;

    (void)memset(&frame, 0, sizeof(frame));
    if (length <= sizeof(frame.data))
    {
        frame.can_id = canId;
        frame.len = length;
        (void)memcpy(frame.data, data, length);
        if (write(Socket, &frame, CANFD_MTU) == (ssize_t)CANFD_MTU)
        {
            result = E_OK;
        }
        else
        {
            /* 送れない。記録は SecPdu がする */
        }
    }
    else
    {
        /* 長すぎる。切り詰めて送らない */
    }
    return result;
}

void CanIf_MainFunction(void)
{
    bool more = (Socket >= 0) || (Open() == E_OK);

    for (uint32_t i = 0U; (i < MAX_FRAMES_PER_TICK) && more; i++)
    {
        struct canfd_frame frame;
        const ssize_t size = read(Socket, &frame, sizeof(frame));

        if (size <= 0)
        {
            HandleReadError((size < 0) ? errno : EAGAIN);
            more = false;
        }
        else if ((size == (ssize_t)CANFD_MTU) && (frame.len <= sizeof(frame.data)))
        {
            /* 標準の ID だけを見る。拡張 ID・エラーのフレームは、印のビットが残るので一致しない */
            SecPdu_RxIndication(frame.can_id, frame.data, frame.len);
        }
        else
        {
            /* 従来の CAN のフレーム。この仕様では使わない */
        }
    }
}
