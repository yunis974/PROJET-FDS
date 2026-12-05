#include "gpio.h"
#include <stdint.h>
#include "lcd.h"
#include "I2C.h"
#include "adc.h"
#include "PCA9685.h"
#include "delay.h"

#define ABS(X) ((X) < 0 ? -(X) : (X))
#define ANGLE_THRESHOLD 5

#define NB_SERVO 5

typedef struct
{
    uint8_t x;
    uint8_t y;
}screen_loc;

typedef struct 
{
    char *name;
    uint8_t angles[NB_SERVO];
    
} pose_t;




int main(void)
{
    //init
    delay_init(8000000); //8Mhz
    LCD_Init();
    LCD_Clear();
    I2C_Init();
    ADC1_Init();
    PCA9685_Init();

    //variables
    uint8_t data = 0;
    uint32_t previous_time;
    char screen_variable_arr[7][8] = 
    {
        "000\xDF",
        "000\xDF",
        "000\xDF",
        "000\xDF",
        "000\xDF",
        "-.--g",
        "Repos"
    };


    static const screen_loc screen_loc_arr[] = {
        {3,1},  //M1
        {3,2},  //M2
        {3,3},  //M3
        {11,2},  //M4
        {11,3},  //M5
        {15,1},  //Poids
        {8,0}   //Etat

        
    };
    static const pose_t poses[] = 
    {
        {"Init", {90, 40, 95, 90, 0}},
        {"setup-dep", {90, 40, 0, 160, 0}},

    };

    static uint8_t value_buff[] ={ 
        90,
        55,
        2,
        125,
        180,
        198,
    };



    static uint8_t len[] = {
        3,
        3,
        3,
        3,
        3,
        4,

    };

    static const char screen_static_info[4][21] = {
        "Etat: ",
        "M1:XXXX Poids: -.--g",
        "M2:XXXX M4:XXXX",
        "M3:XXXX M5:XXXX"
    };


    for (uint8_t i = 0; i < 5; i++)
    {
        PCA9685_SetAngle(i,poses[1].angles[i]);
        value_buff[i] = poses[1].angles[i];
    }
    if(!(I2C_ReadRegister(PCA9685_ADDR, PCA9685_MODE1, &data)))
    {
        LCD_SendString("I2C Error");
        return 1;
    }

    for (uint8_t i = 0; i < 4; i++)
    {
        LCD_SetCursor(i, 0);
        LCD_SendString(screen_static_info[i]);
    }


    previous_time = delay_millis();


    while(1)
    {

        
        uint32_t now = delay_millis();
        if (now - previous_time > 100)
        {

            for (uint8_t i = 0; i < 7; i++)
            {   
                if (i < 6)
                {
                    LCD_ValueToString(value_buff[i], screen_variable_arr[i], len[i]);
                }
                LCD_SetCursor(screen_loc_arr[i].y, screen_loc_arr[i].x);
                LCD_SendString(screen_variable_arr[i]);
            }
            previous_time = delay_millis();
        }

    }

    return 0;
}
