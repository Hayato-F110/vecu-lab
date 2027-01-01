/* PC の上の出力（標準出力）。試験が読むもので、書けなくても、読まれなくても、錠の動きを変えない（SWR-044）。
 * 書けなかった記録の行は捨てる。書けなかった出力の値は、最後の値だけを覚えて出し直す。
 * 設定に keep_last: false
 * と書いた値（錠への指示）は、覚えずに捨てる。古い指示を出すと、そのあとに開いたドアを施錠する
 * 出力の行：ready / io <名前> <値> <tick> / event <出来事> <対象> <tick> / done <tick>
 */
#include "EcuM_Output.h"

#include <stddef.h>
#include <stdio.h> /* cppcheck-suppress misra-c2012-21.6 ; DEV-009 */

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "Bsw_Cfg.h"
#include "Dem.h"
#include "IoHwAb.h"
#include "Os.h"
#include "Posix.h"

/* 1行の長さ。4096 バイト（Linux の PIPE_BUF）以下なら、
 * パイプには全部書けるか、1文字も書かれないかのどちらか */
#define LINE_LENGTH (128U)
#define IO_FORMAT ("io %s %u %lu\n")
#define READY_FORMAT ("ready\n")
#define DONE_FORMAT ("done %lu\n")
#define EVENT_FORMAT ("event %s %s %lu\n")
#define NO_LETTERS (0U)
#define MAX_IO (255U)        /* ioCount の型の最大値。番号は 0〜254 */
#define KEEP_SPACE_MS (500U) /* 捨てた値の次の分に、場所を空ける時間。SWR-053 の 300 ms より長い */

/* まだ書けていない出力の値 */
typedef struct
{
    uint32_t tick; /* 値を決めた周期 */
    uint8_t value;
    uint8_t isWaiting;
} UnsentValue;

static size_t WriteOnce(size_t sent, size_t end);
static size_t FitLength(size_t length);
static uint8_t WriteLine(size_t length);
static uint8_t SendValue(uint8_t ioIndex);
static uint8_t IsSpaceKept(void);
static uint8_t SendUnsent(void);
static void DropUnsent(uint8_t ioIndex);
static void ForgetUnsent(void);
static uint8_t StopWaiting(void);

static char OutputLine[LINE_LENGTH];
static UnsentValue WaitingValues[MAX_IO]; /* 出力の番号ごと */
static uint8_t KeepsSpace;                /* 捨てた値があり、次の分がまだ書けていない */
static uint32_t DroppedTick;              /* 捨てた周期 */

/* OutputLine の、sent から end の前までを1回書き、書けた文字の数を返す。書けなければ 0 */
static size_t WriteOnce(size_t sent, size_t end)
{
    ssize_t written;
    size_t left;
    size_t advanced;

    advanced = 0U;
    left = end - sent;
    written = write(STDOUT_FILENO, &OutputLine[sent], left);
    if (written > NO_BYTES)
    {
        advanced = (size_t)written;
    }
    else
    {
        /* 書けない */
    }
    return advanced;
}

/* 書く長さを返す。行に収まらなければ 0。
 * 行を作れなかったとき（snprintf が負の数を返したとき）は、とても大きい長さになるので、0 になる */
static size_t FitLength(size_t length)
{
    size_t end;

    end = 0U;
    if (length < LINE_LENGTH)
    {
        end = length;
    }
    else
    {
        /* 行に収まらない。途中で切れた行は書かない */
    }
    return end;
}

/* OutputLine を書く。途中で書けなくなったら FALSE。printf
 * はためてから書くので、書けなかった分があとの行に混ざる。
 * パイプは1回で全部書ける。端末は、途中で合図が来ると書けた分だけで戻るので、残りを書く。
 * 収まらない行は書かない。何回試しても書けないので、出し直させない（TRUE を返す） */
static uint8_t WriteLine(size_t length)
{
    size_t sent;
    size_t end;
    uint32_t i;
    uint8_t ok;
    size_t advanced;

    ok = TRUE;
    sent = 0U;
    end = FitLength(length);
    for (i = 0U; i < LINE_LENGTH; i++) /* 1回に1文字以上進むので、行の長さの回数で足りる */
    {
        if (sent < end)
        {
            advanced = WriteOnce(sent, end);
            sent += advanced;
            if (advanced == NO_LETTERS)
            {
                end = 0U; /* 書けない残りは捨てる。待つと、施錠と CAN の処理が止まる */
                ok = FALSE;
            }
            else
            {
                /* 残りがあれば、次の回で書く */
            }
        }
        else
        {
            /* 書き終えたか、あきらめた */
        }
    }
    return ok;
}

/* 待っている値を1つ書く。行の全部を書けたときだけ、届いたとみなす */
static uint8_t SendValue(uint8_t ioIndex)
{
    UnsentValue *unsent;
    int length;
    uint8_t ok;

    unsent = &WaitingValues[ioIndex];
    length = snprintf(OutputLine, LINE_LENGTH, IO_FORMAT, Bsw_IoNames[ioIndex], (unsigned int)unsent->value,
                      (unsigned long)unsent->tick);
    ok = WriteLine((size_t)length);
    if (ok == FALSE)
    {
        unsent->isWaiting = TRUE;
    }
    else
    {
        unsent->isWaiting = FALSE;
        if (Bsw_IoKeepsLast[ioIndex] == FALSE)
        {
            KeepsSpace = FALSE;
        }
        else
        {
            /* 場所を空けておく値ではない */
        }
    }
    return ok;
}

/* 捨てた値の次の分のために、ほかの行を書かずにおく間か。記録の行を書かせ続けられても、指示を書けるようにする
 */
static uint8_t IsSpaceKept(void)
{
    uint32_t now;
    uint32_t elapsed;
    uint64_t elapsedMs; /* 掛けても、上の桁が消えない大きさ */

    now = Os_GetTick();
    elapsed = now - DroppedTick; /* 時計が一周しても、差は正しい */
    elapsedMs = (uint64_t)elapsed * Bsw_Ecu.tickMs;
    if (elapsedMs >= KEEP_SPACE_MS)
    {
        KeepsSpace = FALSE; /* 次の分は来ない。ほかの行も書く */
    }
    else
    {
        /* まだ待つ */
    }
    return KeepsSpace;
}

/* 待っている値を、番号の順に書く。1つ書けなければ、残りは次の機会にする。全部書けたら TRUE。
 * 場所を空けておく間は、覚える値を書かない。空けた値が書けたら、続きから書く。
 * OutputLine を使うので、行を作る前に呼ぶ */
static uint8_t SendUnsent(void)
{
    uint8_t i;
    uint8_t ok;
    uint8_t kept;

    ok = TRUE;
    for (i = 0U; i < Bsw_Ecu.ioCount; i++)
    {
        kept = IsSpaceKept();
        if ((ok == FALSE) || (WaitingValues[i].isWaiting == FALSE) ||
            ((kept == TRUE) && (Bsw_IoKeepsLast[i] == TRUE)))
        {
            /* 前の値が書けなかったか、待っていないか、場所を空けておく間。値は覚えている */
        }
        else
        {
            ok = SendValue(i);
        }
    }
    kept = IsSpaceKept();
    if (kept == TRUE)
    {
        ok = FALSE; /* 記録の行も書かせない */
    }
    else
    {
        /* 記録の行は、待っている値がなければ書ける */
    }
    return ok;
}

/* 覚えない値が残っていれば捨てる。書けなかったときも、前の番号の値が書けずに試せなかったときも */
static void DropUnsent(uint8_t ioIndex)
{
    if ((Bsw_IoKeepsLast[ioIndex] == FALSE) && (WaitingValues[ioIndex].isWaiting == TRUE))
    {
        WaitingValues[ioIndex].isWaiting = FALSE;
        KeepsSpace = TRUE;
        DroppedTick = Os_GetTick();
    }
    else
    {
        /* 書けたか、覚えておく値 */
    }
}

static void ForgetUnsent(void)
{
    uint32_t i;

    for (i = 0U; i < MAX_IO; i++)
    {
        WaitingValues[i].isWaiting = FALSE;
    }
    KeepsSpace = FALSE;
}

/* 標準出力を、書けないときは待たずに失敗を返す設定にする */
static uint8_t StopWaiting(void)
{
    uint32_t flags;
    int current;
    int error;
    uint8_t ok;

    ok = FALSE;
    current = fcntl(STDOUT_FILENO, F_GETFL);
    if (current != POSIX_FAILED)
    {
        flags = (uint32_t)current | (uint32_t)O_NONBLOCK;
        error = fcntl(STDOUT_FILENO, F_SETFL, (int)flags);
        if (error != POSIX_FAILED)
        {
            ok = TRUE;
        }
        else
        {
            /* 設定を変えられない */
        }
    }
    else
    {
        /* 今の設定を読めない。設定も変えない */
    }
    return ok;
}

/* 待たない設定はパイプだけ。端末では、標準入力も同じ設定になり、入力を待てなくなる */
Std_ReturnType EcuMOutput_Init(void)
{
    static const struct stat noStatus = {0};
    static struct stat output;
    Std_ReturnType result;
    int error;
    uint32_t kind;
    uint32_t pipeKind;
    uint8_t ready;

    ForgetUnsent();
    result = E_NOT_OK;
    error = fstat(STDOUT_FILENO, &output);
    kind = (uint32_t)output.st_mode & (uint32_t)S_IFMT;
    pipeKind = (uint32_t)S_IFIFO;
    ready = TRUE;
    if ((error == POSIX_OK) && (kind == pipeKind))
    {
        ready = StopWaiting();
    }
    else
    {
        /* ファイルか端末。そのまま使う（閉じていれば、先に /dev/null で埋めてある） */
    }
    if (ready == TRUE)
    {
        result = E_OK;
    }
    else
    {
        /* 読まれない出力に待たされうる。起動しない */
    }
    output = noStatus;
    return result;
}

void EcuMOutput_MainFunction(void)
{
    (void)SendUnsent(); /* 書けなければ、次の周期にまた試す */
}

void EcuMOutput_Ready(void)
{
    int length;

    length = snprintf(OutputLine, LINE_LENGTH, READY_FORMAT); /* 起動した直後。待っている値はない */
    (void)WriteLine((size_t)length);
}

void EcuMOutput_Done(uint32_t tick)
{
    int length;
    uint8_t ready;

    ready = SendUnsent();
    if (ready == TRUE)
    {
        length = snprintf(OutputLine, LINE_LENGTH, DONE_FORMAT, (unsigned long)tick);
        (void)WriteLine((size_t)length); /* 記録の行は、失われてよい */
    }
    else
    {
        /* 空いた場所を先に埋めて、値を遅らせない */
    }
}

Std_ReturnType IoHwAb_Write(uint8_t ioIndex, uint8_t value)
{
    Std_ReturnType result;

    result = E_NOT_OK;
    if (ioIndex < Bsw_Ecu.ioCount)
    {
        WaitingValues[ioIndex].tick = Os_GetTick();
        WaitingValues[ioIndex].value = value; /* 前の値が待っていても、置き換える */
        WaitingValues[ioIndex].isWaiting = TRUE;
        (void)SendUnsent(); /* 書けなければ、毎周期の処理が出し直す */
        DropUnsent(ioIndex);
        result = E_OK;
    }
    else
    {
        /* 表にない番号。書き出さない */
    }
    return result;
}

void Dem_Report(const char *event, const char *source)
{
    uint32_t tick;
    int length;
    uint8_t ready;

    ready = SendUnsent();
    if ((ready == TRUE) && (event != NULL) && (source != NULL))
    {
        tick = Os_GetTick();
        length = snprintf(OutputLine, LINE_LENGTH, EVENT_FORMAT, event, source, (unsigned long)tick);
        (void)WriteLine((size_t)length); /* 記録の行は、失われてよい */
    }
    else
    {
        /* 書けない値が残っているか、書くものがない */
    }
}
