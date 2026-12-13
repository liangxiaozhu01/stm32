#include "ADKey.h"
#include "Delay.h"

/**
  * @brief  6 个独立按键 GPIO 初始化 (PA0~PA3, PB0~PB1 内部上拉输入，共地低电平有效)
  * @param  无
  * @retval 无
  */
void ADKey_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB, ENABLE);

	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;

	/* PA0:左, PA1:上, PA2:下, PA3:右 */
	GPIO_InitStructure.GPIO_Pin = KEY_LEFT_PIN | KEY_UP_PIN | KEY_DOWN_PIN | KEY_RIGHT_PIN;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	/* PB0:A键, PB1:B键 */
	GPIO_InitStructure.GPIO_Pin = KEY_A_PIN | KEY_B_PIN;
	GPIO_Init(GPIOB, &GPIO_InitStructure);
}

/**
  * @brief  读取当前所有按键状态位掩码 (支持任意单键与多键同时按下)
  * @param  无
  * @retval 6位位掩码 (KEY_LEFT ~ KEY_B 对应 bit0 ~ bit5，按下为 1)
  */
uint8_t Key_GetMask(void)
{
	uint8_t mask = KEY_NONE;

	if (GPIO_ReadInputDataBit(KEY_LEFT_PORT, KEY_LEFT_PIN) == Bit_RESET)   mask |= KEY_LEFT;
	if (GPIO_ReadInputDataBit(KEY_UP_PORT, KEY_UP_PIN) == Bit_RESET)       mask |= KEY_UP;
	if (GPIO_ReadInputDataBit(KEY_DOWN_PORT, KEY_DOWN_PIN) == Bit_RESET)   mask |= KEY_DOWN;
	if (GPIO_ReadInputDataBit(KEY_RIGHT_PORT, KEY_RIGHT_PIN) == Bit_RESET) mask |= KEY_RIGHT;
	if (GPIO_ReadInputDataBit(KEY_A_PORT, KEY_A_PIN) == Bit_RESET)         mask |= KEY_A;
	if (GPIO_ReadInputDataBit(KEY_B_PORT, KEY_B_PIN) == Bit_RESET)         mask |= KEY_B;

	return mask;
}

/**
  * @brief  判断指定单键或组合键是否同时处于按下状态
  * @param  mask 例如 KEY_RIGHT 或 (KEY_RIGHT | KEY_B)
  * @retval 1: 全部按下, 0: 未全部按下
  */
uint8_t Key_IsPressed(uint8_t mask)
{
	if (mask == KEY_NONE)
	{
		return 0;
	}
	return ((Key_GetMask() & mask) == mask) ? 1 : 0;
}

/**
  * @brief  兼容旧接口：返回 6 键实时位掩码
  * @param  无
  * @retval 按键位掩码 (0x00~0x3F)
  */
uint16_t ADKey_GetADC(void)
{
	return (uint16_t)Key_GetMask();
}

/**
  * @brief  兼容旧接口：将按键位掩码解析为单键编号
  * @param  KeyMask Key_GetMask() 返回的位掩码
  * @retval 0: 无键, 1:左, 2:上, 3:下, 4:右, 5:A, 6:B
  */
uint8_t ADKey_ParseKey(uint16_t KeyMask)
{
	if (KeyMask & KEY_A)     return 5;
	if (KeyMask & KEY_B)     return 6;
	if (KeyMask & KEY_LEFT)  return 1;
	if (KeyMask & KEY_UP)    return 2;
	if (KeyMask & KEY_DOWN)  return 3;
	if (KeyMask & KEY_RIGHT) return 4;
	return 0;
}

/**
  * @brief  获取一次消抖后的单键触发编号 (非阻塞边缘检测)
  * @param  无
  * @retval 0: 无新按键触发, 1~6: 触发的按键编号
  */
uint8_t ADKey_GetNum(void)
{
	static uint8_t LastKey = 0;
	uint8_t CurrKey;
	uint8_t ConfirmKey;

	CurrKey = ADKey_ParseKey(Key_GetMask());
	if (CurrKey != LastKey)
	{
		Delay_ms(20);
		ConfirmKey = ADKey_ParseKey(Key_GetMask());
		if (ConfirmKey == CurrKey)
		{
			LastKey = ConfirmKey;
			if (ConfirmKey != 0)
			{
				return ConfirmKey;
			}
		}
	}
	return 0;
}
