#ifndef __ENCODER_H
#define __ENCODER_H

#include "stm32f10x.h"

/* 编码器引脚定义（PB12/PB10/PB11，避开 6 按键 PA0~PA3/PB0~PB1、OLED PB8/PB9 与 W25Qxx PA4~PA7）
 * CLK -> PB12
 * DT  -> PB10
 * SW  -> PB11
 * 采样定时器：TIM3（1ms 中断，避开主菜单占用的 TIM2）
 */
#define ENCODER_PORT		GPIOB
#define ENCODER_CLK_PIN		GPIO_Pin_12
#define ENCODER_DT_PIN		GPIO_Pin_10
#define ENCODER_SW_PIN		GPIO_Pin_11

#define ENCODER_DIR_IDLE	0
#define ENCODER_DIR_CW		1	/* 顺时针 */
#define ENCODER_DIR_CCW		2	/* 逆时针 */

void Encoder_Init(void);
int32_t Encoder_GetCount(void);
void Encoder_ResetCount(void);
uint8_t Encoder_GetDirection(void);
uint8_t Encoder_IsButtonPressed(void);
uint8_t Encoder_CheckButtonClick(void);

#endif
