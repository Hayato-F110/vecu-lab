/* モデルから生成した C に、入力の CSV を1周期ずつ入れ、出力の CSV を書く（比較用。ECU には載せない）。
 * 入出力の形は smart_unlock_csv.c と同じ。値の意味は cases.py。モデルの値が CSV の値なので、置き換えはない */
#include "smart_unlock_model.h"
#include <stdio.h>
#include <stdlib.h>

#define LINE_LENGTH (64)
#define FIELDS (3) /* 1行の値の数 */
#define DOOR_MAX (2U)
#define SPEED_MAX (250U)
#define SPEED_UNKNOWN (254U)
#define BAD_INPUT (2) /* 入力が決まりと違うときの、終わりの番号 */

int main(void)
{
    char line[LINE_LENGTH];
    unsigned int request;
    unsigned int door;
    unsigned int speed;
    int status = EXIT_SUCCESS;

    smart_unlock_model_initialize();
    if (fgets(line, (int)sizeof(line), stdin) == NULL)
    {
        status = BAD_INPUT;
    }
    (void)puts("lock,fault,deny,motion,state"); /* 出なければ、比べる側で落ちる */
    while ((status == EXIT_SUCCESS) && (fgets(line, (int)sizeof(line), stdin) != NULL))
    {
        char rest;

        if ((sscanf(line, "%u,%u,%u %c", &request, &door, &speed, &rest) != FIELDS) || (request > 1U) ||
            (door > DOOR_MAX) || ((speed > SPEED_MAX) && (speed != SPEED_UNKNOWN)))
        {
            (void)fprintf(stderr, "codegen_csv: 入力の行が、決まりと違う\n"); /* 終わりの番号でも分かる */
            status = BAD_INPUT;
        }
        else
        {
            smart_unlock_model_U.request = (uint8_T)request;
            smart_unlock_model_U.door = (uint8_T)door;
            smart_unlock_model_U.speed = (uint8_T)speed;
            smart_unlock_model_step();
            /* 出なければ、比べる側で落ちる */
            (void)printf("%u,%u,%u,%u,%u\n", smart_unlock_model_Y.lock, smart_unlock_model_Y.fault,
                         smart_unlock_model_Y.deny, smart_unlock_model_Y.motion, smart_unlock_model_Y.state);
        }
    }
    return status;
}
