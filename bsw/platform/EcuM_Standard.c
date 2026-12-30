/* 標準入力・標準出力・標準エラー（0〜2番）が閉じたまま起動したときの守り。
 * 閉じたままだと、次に開いた CAN の口が0番になり、フレームの中身を入力の行として読んでしまう */
#include "EcuM_Standard.h"

#include <fcntl.h>
#include <unistd.h>

#include "Posix.h"

#define NUMBER_COUNT (3) /* 0・1・2 */
#define EMPTY_DEVICE ("/dev/null")

_Static_assert(NUMBER_COUNT == (STDERR_FILENO + 1), "NUMBER_COUNT covers standard input, output and error");

/* 空いているいちばん小さい番号で開くので、小さい番号から順に見る */
uint8_t EcuMStandard_Fill(void)
{
    int number;
    int state;
    int opened;
    uint8_t ok;

    ok = TRUE;
    for (number = STDIN_FILENO; number < NUMBER_COUNT; number++)
    {
        opened = number;
        state = fcntl(number, F_GETFD);
        if ((ok == TRUE) && (state == POSIX_FAILED))
        {
            opened = open(EMPTY_DEVICE, O_RDWR);
        }
        else
        {
            /* 開いているので、変えない。または、前の番号を埋められず、失敗を返す */
        }
        if (opened != number)
        {
            ok = FALSE;
        }
        else
        {
            /* 開いていたか、埋めた */
        }
    }
    return ok;
}
