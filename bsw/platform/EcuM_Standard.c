/* 標準入力・標準出力・標準エラー（0〜2番）が閉じたまま起動したときの守り。
 * 閉じたままだと、次に開いた CAN の口が0番になり、フレームの中身を入力の行として読んでしまう */
#include "EcuM_Standard.h"

#include <fcntl.h>
#include <unistd.h>

#define NUMBER_COUNT (STDERR_FILENO + 1) /* 0・1・2 */

/* 空いているいちばん小さい番号で開くので、小さい番号から順に見る */
bool EcuMStandard_Fill(void)
{
    int number;
    int state;
    int opened;
    bool ok;

    ok = true;
    for (number = STDIN_FILENO; number < NUMBER_COUNT; number++)
    {
        bool isClosed;

        state = fcntl(number, F_GETFD);
        isClosed = ok && (state < 0);
        if (isClosed == true)
        {
            opened = open("/dev/null", O_RDWR);
            ok = (opened == number);
        }
        else
        {
            /* 開いているので、変えない。または、前の番号を埋められず、失敗を返す */
        }
    }
    return ok;
}
