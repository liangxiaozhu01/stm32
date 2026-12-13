#ifndef __OLED_H
#define __OLED_H

#include "stm32f10x.h"

void OLED_Init(void);
void OLED_SetRotate180(uint8_t enable);
void OLED_Clear(void);

/* 显存帧缓冲绘图接口 (128x64) */
void OLED_ClearBuf(void);
void OLED_Update(void);
void OLED_DrawPixel(int16_t x, int16_t y, uint8_t color);
void OLED_DrawVLine(int16_t x, int16_t y0, int16_t y1, uint8_t color);
void OLED_DrawVLinePattern(int16_t x, int16_t y0, int16_t y1, uint8_t shade);
void OLED_DrawHLine(int16_t x0, int16_t x1, int16_t y, uint8_t color);
void OLED_DrawRect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color);
void OLED_FillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color);
void OLED_DrawChar5x7(int16_t x, int16_t y, char ch, uint8_t color);
void OLED_DrawString5x7(int16_t x, int16_t y, const char *str, uint8_t color);
void OLED_DrawNum5x7(int16_t x, int16_t y, uint32_t num, uint8_t len, uint8_t color);

#endif
