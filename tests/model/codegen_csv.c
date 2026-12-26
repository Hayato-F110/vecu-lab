/* モデルから生成した C に、入力の CSV を1周期ずつ入れ、出力の CSV を書く（比較用。ECU には載せない）。
 * 入出力の形は smart_unlock_csv.c と同じ。値の意味は cases.py。モデルの値が CSV の値なので、置き換えはない */
#include "smart_unlock_model.h"
#include <stdio.h>

int main(void)
{
    char line[64];
    unsigned int request;
    unsigned int door;
    unsigned int speed;
    int status = 0;

    smart_unlock_model_initialize();
    if (fgets(line, (int)sizeof(line), stdin) == NULL)
    {
        status = 2;
    }
    (void)puts("lock,fault,deny,motion,state");
    while ((status == 0) && (fgets(line, (int)sizeof(line), stdin) != NULL))
    {
        char rest;

        if ((sscanf(line, "%u,%u,%u %c", &request, &door, &speed, &rest) != 3) || (request > 1U) ||
            (door > 2U) || ((speed > 250U) && (speed != 254U)))
        {
            (void)fprintf(stderr, "codegen_csv: 入力の行が、決まりと違う\n");
            status = 2;
        }
        else
        {
            smart_unlock_model_U.request = (uint8_T)request;
            smart_unlock_model_U.door = (uint8_T)door;
            smart_unlock_model_U.speed = (uint8_T)speed;
            smart_unlock_model_step();
            (void)printf("%u,%u,%u,%u,%u\n", smart_unlock_model_Y.lock, smart_unlock_model_Y.fault,
                         smart_unlock_model_Y.deny, smart_unlock_model_Y.motion, smart_unlock_model_Y.state);
        }
    }
    return status;
}
