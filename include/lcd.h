#ifndef lcd_h
#define lcd_h

#include <stdbool.h>
#include <stdint.h>


void LCD_Init(void);
void LCD_Command(bool RW, bool RS, uint8_t data);
void LCD_WriteChar(char character);

void LCD_GPIO_Init(void);
void WriteToPin(uint8_t pin, bool value);
void LCD_Send4Bits(uint8_t data);
void LCD_SendString(const char *string);
void LCD_Clear(void);
void LCD_SetCursor(uint8_t row, uint8_t col);

void LCD_ValueToString(uint16_t value, char *buf, uint8_t len);

#endif


