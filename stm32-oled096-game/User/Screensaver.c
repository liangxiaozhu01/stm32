#include "Screensaver.h"
#include "OLED.h"
#include "ADKey.h"
#include "Encoder.h"
#include "Delay.h"

#define NUM_RAIN_COLS	21

static uint16_t SceneFrame;
static uint16_t SsRng;
static int32_t SsLastEncCount;

static int8_t RainY[NUM_RAIN_COLS];
static uint8_t RainSpd[NUM_RAIN_COLS];

static uint16_t SsRand(void)
{
	SsRng = (uint16_t)(SsRng * 25173U + 13849U);
	return SsRng;
}

/* ================= 数字雨屏保 ================= */
static void Render_SceneRain(void)
{
	uint8_t c, k;
	char ch;

	OLED_ClearBuf();

	for (c = 0; c < NUM_RAIN_COLS; c++)
	{
		int16_t x = 1 + (int16_t)c * 6;
		RainY[c] += (int8_t)RainSpd[c];
		if (RainY[c] > 84)
		{
			RainY[c] = (int8_t)(-(int16_t)(SsRand() % 24));
			RainSpd[c] = (uint8_t)(2 + (SsRand() % 3));
		}

		for (k = 0; k < 4; k++)
		{
			int16_t y = (int16_t)RainY[c] - (int16_t)k * 8;
			if (y >= -6 && y < 64)
			{
				ch = (char)('0' + ((c * 7 + k * 3 + (SceneFrame >> 1)) % 42));
				OLED_DrawChar5x7(x, y, ch, 1);
			}
		}
	}

	/* 中间反色小徽章 */
	OLED_FillRect(26, 25, 76, 15, 0);
	OLED_DrawRect(26, 25, 76, 15, 1);
	OLED_DrawString5x7(31, 29, "STM32 OS", 1);

	OLED_Update();
}

/* ================= 对外接口 ================= */
void Screensaver_Init(void)
{
	uint8_t i;

	SsRng = (uint16_t)(TIM2->CNT ^ 0x4D2A);
	SceneFrame = 0;
	SsLastEncCount = Encoder_GetCount();
	(void)Encoder_CheckButtonClick();

	for (i = 0; i < NUM_RAIN_COLS; i++)
	{
		RainY[i] = (int8_t)((int16_t)(SsRand() % 64) - 20);
		RainSpd[i] = (uint8_t)(2 + (SsRand() % 3));
	}
}

/* 返回 1 表示用户按下任意键或操作旋转编码器唤醒，退回游戏主页 */
uint8_t Screensaver_Loop(void)
{
	uint8_t key;

	key = ADKey_ParseKey(ADKey_GetADC());
	if (key != 0 ||
		Encoder_GetCount() != SsLastEncCount ||
		Encoder_CheckButtonClick() ||
		Encoder_IsButtonPressed())
	{
		return 1;
	}

	Render_SceneRain();
	SceneFrame++;

	Delay_ms(25);
	return 0;
}
