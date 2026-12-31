/* CAN の口（Linux の SocketCAN）。SocketCAN を呼ぶのはこのファイルだけ。CAN FD のフレームだけを扱う */
#include "CanIf.h"

#include <errno.h>
#include <stddef.h>
#include <string.h>

#include <linux/can.h>
#include <linux/can/raw.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#include "Dem.h"
#include "SecPdu.h"

/* 1周期に読むフレームの上限。大量のフレームを送られても、Runnable の実行を止めないため（SWR-016） */
#define MAX_FRAMES_PER_TICK (64U)
#define NAME_LENGTH ((size_t)IFNAMSIZ) /* 口の名前の長さ。終わりの印も入る */
#define REQUEST_LENGTH (sizeof(struct ifreq))
#define ADDRESS_LENGTH (sizeof(struct sockaddr_can))
#define ENABLE_LENGTH (sizeof(int))
#define FRAME_LENGTH (sizeof(struct canfd_frame))

static int Socket; /* 閉じている間は -1。CanIf_Init が、使う前に入れる */
static char Interface[NAME_LENGTH];
/* 読めないことを記録ずみ。続く間は、くり返し記録しない */
static bool Failed; /* cppcheck-suppress misra-c2012-8.9 ; DEV-003 */

static void Close(void);
static bool Attach(void);
static Std_ReturnType Open(void);
static void HandleReadError(bool empty, bool gone);
static bool ReadFrame(void);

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

/* 開いた口を、CAN FD を受ける設定にして、名前の示す CAN につなぐ */
static bool Attach(void)
{
    static struct ifreq request;
    static struct sockaddr_can address;
    static int enable;
    int enabled;
    int found;
    int bound;
    bool ok;

    enable = 1;
    (void)memset(&request, 0, REQUEST_LENGTH);
    (void)memset(&address, 0, ADDRESS_LENGTH);
    (void)memcpy(request.ifr_name, Interface, NAME_LENGTH);
    enabled = setsockopt(Socket, SOL_CAN_RAW, CAN_RAW_FD_FRAMES, &enable, ENABLE_LENGTH);
    found = ioctl(Socket, SIOCGIFINDEX, &request);
    ok = (enabled == 0) && (found == 0);
    if (ok == true)
    {
        address.can_family = AF_CAN;
        address.can_ifindex = request.ifr_ifindex;
        bound = bind(Socket, (const struct sockaddr *)&address, ADDRESS_LENGTH);
        ok = (bound == 0);
    }
    else
    {
        /* CAN FD を使えないか、その名前の口がない */
    }
    return ok;
}

static Std_ReturnType Open(void)
{
    uint32_t kind;
    Std_ReturnType result;
    bool ok;

    result = E_OK;
    ok = false;
    kind = (uint32_t)SOCK_RAW | (uint32_t)SOCK_NONBLOCK | (uint32_t)SOCK_CLOEXEC;
    Socket = socket(PF_CAN, (int)kind, CAN_RAW);
    if (Socket >= 0)
    {
        ok = Attach();
    }
    else
    {
        /* 口を作れない */
    }
    if (ok == false)
    {
        Close();
        result = E_NOT_OK;
    }
    else
    {
        /* 開けた */
    }
    return result;
}

Std_ReturnType CanIf_Init(const char *interfaceName)
{
    Std_ReturnType result;
    size_t length;
    size_t size;
    bool fits;

    result = E_NOT_OK;
    Socket = -1;
    fits = false;
    if (interfaceName != NULL)
    {
        length = strlen(interfaceName);
        size = length + 1U; /* 終わりの文字まで */
        fits = (size <= NAME_LENGTH);
    }
    else
    {
        /* 名前がない */
    }
    if (fits == true)
    {
        (void)memcpy(Interface, interfaceName, size);
        result = Open();
    }
    else
    {
        /* 名前がないか、長すぎる。切り詰めて、別の口を開かない */
    }
    return result;
}

/* 「届いていない」（empty）以外は記録する。口が消えていたら（gone）閉じ、次の周期に開き直す（SWR-019） */
static void HandleReadError(bool empty, bool gone)
{
    bool isNew;

    isNew = (!empty) && (!Failed);
    if (isNew == true)
    {
        Dem_Report("CAN_READ_FAILED", Interface);
    }
    else
    {
        /* 届いていないだけか、記録ずみ */
    }
    Failed = !empty;
    if (gone == true)
    {
        Close();
    }
    else
    {
        /* 口は残っている。次の周期も、同じ口から読む */
    }
}

Std_ReturnType CanIf_Transmit(uint32_t canId, const uint8_t *data, uint8_t length)
{
    static struct canfd_frame frame;
    ssize_t size;
    Std_ReturnType result;
    bool ok;

    result = E_NOT_OK;
    (void)memset(&frame, 0, FRAME_LENGTH);
    ok = (data != NULL) && (length <= CANFD_MAX_DLEN);
    if (ok == true)
    {
        frame.can_id = canId;
        frame.len = length;
        (void)memcpy(frame.data, data, length);
        size = write(Socket, &frame, CANFD_MTU);
        ok = (size == (ssize_t)CANFD_MTU);
    }
    else
    {
        /* 中身がないか、長すぎる。切り詰めて送らない */
    }
    if (ok == true)
    {
        result = E_OK;
    }
    else
    {
        /* 送れない。記録は SecPdu がする */
    }
    return result;
}

/* 1つ読んで渡す。もう届いていないか、読めなければ false */
static bool ReadFrame(void)
{
    static struct canfd_frame frame;
    ssize_t size;
    bool more;
    bool empty;
    bool gone;
    bool isFd;

    size = read(Socket, &frame, FRAME_LENGTH);
    more = (size > 0);
    isFd = (size == (ssize_t)CANFD_MTU) && (frame.len <= CANFD_MAX_DLEN);
    if (more == false)
    {
        /* cppcheck-suppress misra-c2012-22.10 ; DEV-012 */
        empty = (size == 0) || (errno == EAGAIN) || (errno == EINTR);
        gone = (!empty) && (errno == ENODEV); /* cppcheck-suppress misra-c2012-22.10 ; DEV-012 */
        HandleReadError(empty, gone);
    }
    else if (isFd == true)
    {
        /* 標準の ID だけを見る。拡張 ID・エラーのフレームは、印のビットが残るので一致しない */
        SecPdu_RxIndication(frame.can_id, frame.data, frame.len);
    }
    else
    {
        /* 従来の CAN のフレーム。この仕様では使わない */
    }
    return more;
}

void CanIf_MainFunction(void)
{
    uint32_t i;
    Std_ReturnType opened;
    bool more;

    opened = E_OK;
    if (Socket < 0)
    {
        opened = Open();
    }
    else
    {
        /* もう開いている */
    }
    more = (opened == E_OK);
    for (i = 0U; i < MAX_FRAMES_PER_TICK; i++)
    {
        if (more == true)
        {
            more = ReadFrame();
        }
        else
        {
            /* 口が開かないか、届いた分を読み終えた */
        }
    }
}
