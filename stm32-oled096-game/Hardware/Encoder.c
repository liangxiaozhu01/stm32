#include "Encoder.h"

/* 格雷码正交状态迁移表：索引 = (上次AB << 2) | 本次AB
 * 顺时针：11(3) -> 01(1) -> 00(0) -> 10(2) -> 11(3)，每一步 +1
 * 逆时针：11(3) -> 10(2) -> 00(0) -> 01(1) -> 11(3)，每一步 -1
 * 抖动来回跳变时 +1 与 -1 自动抵消，天然抗抖
 */
static const int8_t kQuadTable[16] =
{
	 0, -1,  1,  0,
	 1,  0,  0, -1,
	-1,  0,  0,  1,
	 0,  1, -1,  0
};

static volatile int32_t s_count = 0;
static volatile int8_t  s_stepAccum = 0;
static volatile uint8_t s_lastAB = 0x03;
static volatile uint8_t s_lastDir = ENCODER_DIR_IDLE;

static volatile uint8_t s_btnStable = 0;	/* 1=按下，0=松开 */
static volatile uint8_t s_btnDebounce = 0;
static volatile uint8_t s_btnClickFlag = 0;	/* 按键单击事件标志 */

static uint8_t Encoder_ReadAB(void)
{
	uint8_t a = (GPIO_ReadInputDataBit(ENCODER_PORT, ENCODER_CLK_PIN) == Bit_SET) ? 1 : 0;
	uint8_t b = (GPIO_ReadInputDataBit(ENCODER_PORT, ENCODER_DT_PIN) == Bit_SET) ? 1 : 0;
	return (uint8_t)((a << 1) | b);
}

static void TIM3_EncoderSample_Init(void)
{
	TIM_TimeBaseInitTypeDef TIM_InitStruct;
	NVIC_InitTypeDef NVIC_InitStruct;

	RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM3, ENABLE);

	/* 72MHz / 72 = 1MHz，计数 1000 = 1ms 采样周期 */
	TIM_InitStruct.TIM_Prescaler = 72 - 1;
	TIM_InitStruct.TIM_CounterMode = TIM_CounterMode_Up;
	TIM_InitStruct.TIM_Period = 1000 - 1;
	TIM_InitStruct.TIM_ClockDivision = TIM_CKD_DIV1;
	TIM_InitStruct.TIM_RepetitionCounter = 0;
	TIM_TimeBaseInit(TIM3, &TIM_InitStruct);

	TIM_ITConfig(TIM3, TIM_IT_Update, ENABLE);

	NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);
	NVIC_InitStruct.NVIC_IRQChannel = TIM3_IRQn;
	NVIC_InitStruct.NVIC_IRQChannelPreemptionPriority = 1;
	NVIC_InitStruct.NVIC_IRQChannelSubPriority = 0;
	NVIC_InitStruct.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&NVIC_InitStruct);

	TIM_Cmd(TIM3, ENABLE);
}

void Encoder_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStruct;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);

	/* PB12(CLK), PB10(DT), PB11(SW) 均配置为上拉输入 */
	GPIO_InitStruct.GPIO_Pin = ENCODER_CLK_PIN | ENCODER_DT_PIN | ENCODER_SW_PIN;
	GPIO_InitStruct.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(ENCODER_PORT, &GPIO_InitStruct);

	s_lastAB = Encoder_ReadAB();
	s_count = 0;
	s_stepAccum = 0;
	s_lastDir = ENCODER_DIR_IDLE;
	s_btnStable = 0;
	s_btnDebounce = 0;
	s_btnClickFlag = 0;

	TIM3_EncoderSample_Init();
}

void TIM3_IRQHandler(void)
{
	uint8_t currAB;
	int8_t delta;
	uint8_t rawPressed;

	if (TIM_GetITStatus(TIM3, TIM_IT_Update) != RESET)
	{
		TIM_ClearITPendingBit(TIM3, TIM_IT_Update);

		/* 1. 正交解码（每转过 1 格 = 4 个状态变化，计数 ±1） */
		currAB = Encoder_ReadAB();
		if (currAB != s_lastAB)
		{
			delta = kQuadTable[(s_lastAB << 2) | currAB];
			s_lastAB = currAB;
			s_stepAccum = (int8_t)(s_stepAccum + delta);

			if (s_stepAccum >= 4)
			{
				s_stepAccum -= 4;
				s_count++;
				s_lastDir = ENCODER_DIR_CW;
			}
			else if (s_stepAccum <= -4)
			{
				s_stepAccum += 4;
				s_count--;
				s_lastDir = ENCODER_DIR_CCW;
			}
		}

		/* 2. SW 按键 20ms 消抖（低电平有效） */
		rawPressed = (GPIO_ReadInputDataBit(ENCODER_PORT, ENCODER_SW_PIN) == Bit_RESET) ? 1 : 0;
		if (rawPressed != s_btnStable)
		{
			s_btnDebounce++;
			if (s_btnDebounce >= 20)
			{
				s_btnDebounce = 0;
				s_btnStable = rawPressed;
				if (s_btnStable == 1)
				{
					s_btnClickFlag = 1;
				}
			}
		}
		else
		{
			s_btnDebounce = 0;
		}
	}
}

int32_t Encoder_GetCount(void)
{
	return s_count;
}

void Encoder_ResetCount(void)
{
	s_count = 0;
	s_stepAccum = 0;
	s_lastDir = ENCODER_DIR_IDLE;
}

uint8_t Encoder_GetDirection(void)
{
	return s_lastDir;
}

uint8_t Encoder_IsButtonPressed(void)
{
	return s_btnStable;
}

uint8_t Encoder_CheckButtonClick(void)
{
	if (s_btnClickFlag)
	{
		s_btnClickFlag = 0;
		return 1;
	}
	return 0;
}
