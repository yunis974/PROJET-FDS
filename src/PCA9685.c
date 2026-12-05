#include "PCA9685.h"

const servo_bound servo_bound_array[] =
{
     {310, 410, 0},
     {319, 411, 0},
     {245, 359, 10} ,
     {0x104, 0x17F, 0}, 
     {0x0E4, 0x19A, 0}
};

#include "I2C.h"
#include "delay.h"

/**
 * @brief Init PCA9685
 *
 * Put the PCA9685 in sleep, set the prescaler for 50 Hz,
 * then wake it up
 *
 * @return true
 */
bool PCA9685_Init(void)
{
    I2C_WriteRegister(PCA9685_ADDR, PCA9685_MODE1, PCA9685_SLEEP); 
    I2C_WriteRegister(PCA9685_ADDR, PCA9685_PRESCALE, PCA9685_PRESCALE_VALUE); 
    I2C_WriteRegister(PCA9685_ADDR, PCA9685_MODE1, PCA9685_WAKE); 
    delay_ms(1);

    return true;
}

/**
 * @brief Set PWM on a channel
 *
 * Write the ON and OFF counts of the desired channel
 *
 * @param canal Desired channel (0 to 15)
 * @param start Count where the output goes high (0 to 4095)
 * @param end Count where the output goes low (0 to 4095)
 * @return false if a parameter is out of range, true otherwise
 */
bool PCA9685_SetPWM(uint8_t canal,uint16_t start,uint16_t end)
{
    if (canal > PCA9685_CH_MAX || start > PCA9685_PWM_MAX || end > PCA9685_PWM_MAX)
    {
        return false;
    }

    uint8_t reg = PCA9685_LED0_ON_L + (4 * canal);
    
    I2C_WriteRegister(PCA9685_ADDR, reg, start & 0xFF);
    I2C_WriteRegister(PCA9685_ADDR, reg + 1, start >> 8);

    I2C_WriteRegister(PCA9685_ADDR, reg + 2, end & 0xFF);
    I2C_WriteRegister(PCA9685_ADDR, reg + 3, end >> 8);

    return true;

}   



/**
 * @brief Read the current position of a channel in percent
 *
 * Read the OFF count of the channel (ON is always 0) and convert it
 * back to a percentage with the servo bounds
 *
 * @param canal Desired channel (0 to 4)
 * @return Position in percent (0 to 100), 0 on error
 */
int16_t PCA9685_ReadCanal(uint8_t canal)
{
    if (canal >= sizeof(servo_bound_array) / sizeof(servo_bound_array[0]))
    {
        return 0;
    }

    uint8_t reg = PCA9685_LED0_ON_L + (4 * canal);
    uint8_t off_l = 0;
    uint8_t off_h = 0;

    if (!I2C_ReadRegister(PCA9685_ADDR, reg + 2, &off_l) ||
        !I2C_ReadRegister(PCA9685_ADDR, reg + 3, &off_h))
    {
        return 0;
    }

    int32_t min = servo_bound_array[canal].min;
    int32_t max = servo_bound_array[canal].max;

    int32_t ticks = ((off_h & 0x0F) << 8) | off_l;

    int32_t angle = ((ticks - min) * 180) / (max - min);

    if (angle < 0)   angle = 0;
    if (angle > 180) angle = 180;

    return (int16_t)angle;
}



/**
 * @brief Set servo angle
 *
 * Convert the angle to a pulse between PCA9685_SERVO_MIN
 * and PCA9685_SERVO_MAX and send it on the desired channel
 *
 * @param canal Desired channel (0 to 15)
 * @param angle Desired angle (0 to 180, clamped)
 * @return false if the channel is out of range, true otherwise
 */
bool PCA9685_SetAngle(uint8_t canal,uint8_t angle)
{
    if (angle > 180)
    {
        angle = 180;
    }

    int32_t min = servo_bound_array[canal].min;
    int32_t max = servo_bound_array[canal].max;

    uint16_t ticks = (uint16_t)(min + ((int32_t)angle * (max - min)) / 180 + servo_bound_array[canal].offset);

    return PCA9685_SetPWM(canal, 0, ticks);
}