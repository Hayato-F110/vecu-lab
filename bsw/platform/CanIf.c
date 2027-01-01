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
#include "Posix.h"
#include "SecPdu.h"

/* 1周期に読むフレームの上限。大量のフレームを送られても、Runnable の実行を止めないため（SWR-016） */
#define MAX_FRAMES_PER_TICK (64U)
#define NAME_LENGTH (16U) /* 口の名前の長さ。終わりの印も入る */
#define WHOLE_FRAME (72)  /* 読み書きした長さが、CAN FD のフレーム1つ分 */
#define CLOSED (-1)       /* Socket が、どのファイルの番号でもない */
#define USE_CAN_FD (1)    /* CAN FD のフレームを受ける設定の値 */

static void Close(void);
static uint8_t JoinBus(uint32_t index);
static uint8_t Attach(void);
static Std_ReturnType Open(void);
static void RecordFailure(void);
static void HandleReadError(void);
static void Deliver(const struct canfd_frame *frame, uint32_t length);
static uint8_t ReadFrame(void);

static const struct canfd_frame NoFrame = {0};

/* 閉じている間は CLOSED。閉じたあとの番号は、別のファイルが使うことがある。CanIf_Init が、使う前に入れる */
static int Socket;
static char Interface[NAME_LENGTH];
/* 読めないことを記録ずみ。続く間は、くり返し記録しない */
static uint8_t Failed;

static void Close(void)
{
    if (Socket >= FIRST_FILE)
    {
        (void)close(Socket); /* 失敗しても、この番号はもう使わない */
    }
    else
    {
        /* もう閉じている */
    }
    Socket = CLOSED;
}

/* 開いた口を、番号の示す CAN につなぐ */
static uint8_t JoinBus(uint32_t index)
{
    static const struct sockaddr_can noAddress = {0};
    static struct sockaddr_can address;
    socklen_t length;
    int error;
    uint8_t ok;

    address = noAddress;
    address.can_family = AF_CAN;
    address.can_ifindex = (int)index;
    length = sizeof(address);
    error = bind(Socket, (const struct sockaddr *)&address, length);
    if (error == POSIX_OK)
    {
        ok = TRUE;
    }
    else
    {
        ok = FALSE;
    }
    address = noAddress;
    return ok;
}

/* 開いた口を、CAN FD を受ける設定にして、名前の示す CAN につなぐ */
static uint8_t Attach(void)
{
    static const struct ifreq noRequest = {0};
    static struct ifreq request;
    static int enable;
    socklen_t length;
    int enabled;
    int found;
    uint8_t ok;

    request = noRequest;
    (void)memcpy(request.ifr_name, Interface, NAME_LENGTH);
    enable = USE_CAN_FD;
    length = sizeof(enable);
    enabled = setsockopt(Socket, SOL_CAN_RAW, CAN_RAW_FD_FRAMES, &enable, length);
    found = ioctl(Socket, SIOCGIFINDEX, &request);
    if ((enabled == POSIX_OK) && (found == POSIX_OK))
    {
        ok = JoinBus((uint32_t)request.ifr_ifindex);
    }
    else
    {
        /* CAN FD を使えないか、その名前の口がない */
        ok = FALSE;
    }
    request = noRequest;
    enable = 0;
    return ok;
}

static Std_ReturnType Open(void)
{
    uint32_t kind;
    Std_ReturnType result;
    uint8_t ok;

    kind = (uint32_t)SOCK_RAW | (uint32_t)SOCK_NONBLOCK | (uint32_t)SOCK_CLOEXEC;
    Socket = socket(PF_CAN, (int)kind, CAN_RAW);
    if (Socket >= FIRST_FILE)
    {
        ok = Attach();
    }
    else
    {
        /* 口を作れない */
        ok = FALSE;
    }
    if (ok == TRUE)
    {
        result = E_OK;
    }
    else
    {
        Close();
        result = E_NOT_OK;
    }
    return result;
}

Std_ReturnType CanIf_Init(const char *interfaceName)
{
    Std_ReturnType result;
    size_t length;
    size_t size;

    result = E_NOT_OK;
    Socket = CLOSED;
    length = NAME_LENGTH;
    if (interfaceName != NULL)
    {
        length = strlen(interfaceName);
    }
    else
    {
        /* 名前がない。長すぎる名前と同じように断る */
    }
    if (length < NAME_LENGTH)
    {
        size = length + 1U; /* 終わりの文字まで */
        (void)memcpy(Interface, interfaceName, size);
        result = Open();
    }
    else
    {
        /* 名前がないか、長すぎる。切り詰めて、別の口を開かない */
    }
    return result;
}

/* 読めないことを、続く間は1回だけ記録する */
static void RecordFailure(void)
{
    if (Failed == FALSE)
    {
        Dem_Report(DEM_CAN_READ_FAILED, Interface);
    }
    else
    {
        /* 記録ずみ */
    }
    Failed = TRUE;
}

/* 「届いていない」以外は記録する。口が消えていたら閉じ、次の周期に開き直す（SWR-019）。
 * errno は、成功した関数も変えてよいので、read のすぐあとに呼ぶ */
static void HandleReadError(void)
{
    int error;

    error = errno;
    if ((error == EAGAIN) || (error == EINTR))
    {
        Failed = FALSE; /* 届いていないだけ */
    }
    else if (error == ENODEV)
    {
        RecordFailure();
        Close();
    }
    else
    {
        /* 口は残っている。次の周期も、同じ口から読む */
        RecordFailure();
    }
}

Std_ReturnType CanIf_Transmit(uint32_t canId, const uint8_t *data, uint8_t length)
{
    static struct canfd_frame frame;
    ssize_t size;
    Std_ReturnType result;
    uint8_t longest;

    result = E_NOT_OK;
    longest = (uint8_t)CANFD_MAX_DLEN;
    if ((data != NULL) && (length <= longest))
    {
        frame = NoFrame;
        frame.can_id = canId;
        frame.len = length;
        (void)memcpy(frame.data, data, length);
        size = write(Socket, &frame, CANFD_MTU);
        if (size == WHOLE_FRAME)
        {
            result = E_OK;
        }
        else
        {
            /* 送れないか、口が閉じている。記録は SecPdu がする */
        }
    }
    else
    {
        /* 中身がないか、長すぎる。切り詰めて送らない */
    }
    frame = NoFrame;
    return result;
}

/* CAN FD のフレームだけを渡す */
static void Deliver(const struct canfd_frame *frame, uint32_t length)
{
    if ((frame != NULL) && (length == CANFD_MTU) && (frame->len <= CANFD_MAX_DLEN))
    {
        /* 標準の ID だけを見る。拡張 ID・エラーのフレームは、印のビットが残るので一致しない */
        SecPdu_RxIndication(frame->can_id, frame->data, frame->len);
    }
    else
    {
        /* 従来の CAN のフレーム。この仕様では使わない */
    }
}

/* 1つ読んで渡す。もう届いていないか、読めなければ FALSE */
static uint8_t ReadFrame(void)
{
    static struct canfd_frame frame;
    size_t length;
    ssize_t size;
    uint8_t more;

    length = sizeof(frame);
    more = FALSE;
    size = read(Socket, &frame, length);
    if (size > NO_BYTES)
    {
        more = TRUE;
        Deliver(&frame, (uint32_t)size);
    }
    else if (size == NO_BYTES)
    {
        Failed = FALSE; /* 届いていないだけ */
    }
    else
    {
        HandleReadError();
    }
    frame = NoFrame;
    return more;
}

void CanIf_MainFunction(void)
{
    uint32_t i;
    Std_ReturnType opened;
    uint8_t more;

    opened = E_OK;
    if (Socket < FIRST_FILE)
    {
        opened = Open();
    }
    else
    {
        /* もう開いている */
    }
    if (opened == E_OK)
    {
        more = TRUE;
    }
    else
    {
        more = FALSE;
    }
    for (i = 0U; i < MAX_FRAMES_PER_TICK; i++)
    {
        if (more == TRUE)
        {
            more = ReadFrame();
        }
        else
        {
            /* 口が開かないか、届いた分を読み終えた */
        }
    }
}
