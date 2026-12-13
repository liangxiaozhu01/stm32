#ifndef __ADKEY_H
#define __ADKEY_H

#include "stm32f10x.h"

/*
 * 6 独立按键 GPIO 定义 (另一端共地 GND，内部上拉输入 GPIO_Mode_IPU，低电平有效)
 * 避开 I2C1(PB6/7)、I2C2(PB10/11)、OLED(PB8/9)、SPI1(PA4~7)、SPI2(PB12~15)、
 * USART1(PA9/10)、USB(PA11/12)、SWD(PA13/14) 等特殊外设引脚
 */
#define KEY_LEFT_PORT	GPIOA
#define KEY_LEFT_PIN	GPIO_Pin_0		/* PA0: 左 */

#define KEY_UP_PORT		GPIOA
#define KEY_UP_PIN		GPIO_Pin_1		/* PA1: 上 */

#define KEY_DOWN_PORT	GPIOA
#define KEY_DOWN_PIN	GPIO_Pin_2		/* PA2: 下 */

#define KEY_RIGHT_PORT	GPIOA
#define KEY_RIGHT_PIN	GPIO_Pin_3		/* PA3: 右 */

#define KEY_A_PORT		GPIOB
#define KEY_A_PIN		GPIO_Pin_0		/* PB0: A 键 (确认 / 射击 / 主动作) */

#define KEY_B_PORT		GPIOB
#define KEY_B_PIN		GPIO_Pin_1		/* PB1: B 键 (跳跃 / 副动作 / 长按返回菜单) */

/* 6 键位掩码 (支持任意单键与多键同时按下识别) */
#define KEY_NONE		0x00
#define KEY_LEFT		(1 << 0)
#define KEY_UP			(1 << 1)
#define KEY_DOWN		(1 << 2)
#define KEY_RIGHT		(1 << 3)
#define KEY_A			(1 << 4)
#define KEY_B			(1 << 5)

void ADKey_Init(void);
uint8_t Key_GetMask(void);
uint8_t Key_IsPressed(uint8_t mask);

/* 兼容原单键接口 (1:左 2:上 3:下 4:右 5:A 6:B) */
uint16_t ADKey_GetADC(void);
uint8_t ADKey_ParseKey(uint16_t KeyMask);
uint8_t ADKey_GetNum(void);

#endif
