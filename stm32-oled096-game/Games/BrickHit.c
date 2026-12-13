#include "BrickHit.h"
#include "OLED.h"
#include "ADKey.h"
#include "Encoder.h"
#include "Delay.h"
#include "GameMenu.h"

#define BR_ROWS		4
#define BR_COLS		10
#define BR_PLAY		0
#define BR_READY	1
#define BR_OVER		2

static uint8_t BrBricks[BR_ROWS][BR_COLS];
static int16_t BrPadX;
static int16_t BrBx, BrBy;		/* 球坐标 x8 定点 */
static int16_t BrVx, BrVy;
static uint8_t BrLives;
static uint8_t BrLevel;
static uint16_t BrScore;
static uint8_t BrLeft;
static uint8_t BrState;
static uint8_t BrPrevKey;
static int32_t BrLastEnc;

static void ResetBricks(void)
{
	uint8_t r, c;
	BrLeft = 0;
	for (r = 0; r < BR_ROWS; r++)
	{
		for (c = 0; c < BR_COLS; c++)
		{
			BrBricks[r][c] = 1;
			BrLeft++;
		}
	}
}

static void ResetBall(void)
{
	BrPadX = 52;
	BrBx = (int16_t)((BrPadX + 12) << 3);
	BrBy = (int16_t)(55 << 3);
	BrVx = (int16_t)(14 + BrLevel * 2);
	BrVy = (int16_t)(-16 - BrLevel * 2);
	BrState = BR_READY;
}

void BrickHit_Init(void)
{
	BrLives = 3;
	BrLevel = 1;
	BrScore = 0;
	BrPrevKey = 0;
	BrLastEnc = Encoder_GetCount();
	(void)Encoder_CheckButtonClick();
	ResetBricks();
	ResetBall();
}

static void Render_Breakout(void)
{
	uint8_t r, c;
	int16_t bx, by;

	OLED_ClearBuf();

	/* 顶部状态栏 */
	OLED_DrawString5x7(2, 1, "BRK", 1);
	OLED_DrawString5x7(26, 1, "SC:", 1);
	OLED_DrawNum5x7(44, 1, BrScore, 4, 1);
	OLED_DrawString5x7(74, 1, "LV:", 1);
	OLED_DrawNum5x7(92, 1, BrLevel, 1, 1);
	OLED_DrawString5x7(104, 1, "HP:", 1);
	OLED_DrawNum5x7(122, 1, BrLives, 1, 1);
	OLED_DrawHLine(0, 127, 10, 1);

	/* 砖块阵列 (10列 x 4行, 每块 11x4) */
	for (r = 0; r < BR_ROWS; r++)
	{
		for (c = 0; c < BR_COLS; c++)
		{
			if (BrBricks[r][c])
			{
				int16_t x = (int16_t)(4 + (int16_t)c * 12);
				int16_t y = (int16_t)(13 + (int16_t)r * 5);
				if (r & 1)
				{
					OLED_DrawRect(x, y, 10, 4, 1);
				}
				else
				{
					OLED_FillRect(x, y, 10, 4, 1);
				}
			}
		}
	}

	/* 挡板与弹球 */
	OLED_FillRect(BrPadX, 59, 24, 3, 1);
	bx = (int16_t)(BrBx >> 3);
	by = (int16_t)(BrBy >> 3);
	OLED_FillRect(bx - 1, by - 1, 3, 3, 1);

	if (BrState == BR_READY)
	{
		OLED_DrawString5x7(26, 42, "A/SW:LAUNCH", 1);
	}
	else if (BrState == BR_OVER)
	{
		OLED_FillRect(18, 18, 92, 30, 0);
		OLED_DrawRect(18, 18, 92, 30, 1);
		OLED_DrawString5x7(36, 22, "GAME OVER", 1);
		OLED_DrawString5x7(20, 35, "A/SW:Re 1s:Ex", 1);
	}

	ExitHold_DrawBar();
	OLED_Update();
}

uint8_t BrickHit_Loop(void)
{
	uint8_t key;
	uint8_t swClick;
	int32_t encNow, encDelta;
	int16_t bx, by;

	key = ADKey_ParseKey(ADKey_GetADC());
	if (ExitHold_Update(key))
	{
		return 1;
	}

	swClick = Encoder_CheckButtonClick();
	encNow = Encoder_GetCount();
	encDelta = encNow - BrLastEnc;
	BrLastEnc = encNow;

	if (BrState == BR_READY || BrState == BR_PLAY)
	{
		/* 旋转编码器实时丝滑控板 (每格 6px，同时兼容左右按键) */
		if (encDelta != 0)
		{
			BrPadX += (int16_t)(encDelta * 6);
		}
		if (key == 1) BrPadX -= 4;
		if (key == 4) BrPadX += 4;
		if (BrPadX < 2)   BrPadX = 2;
		if (BrPadX > 102) BrPadX = 102;
	}

	if (BrState == BR_READY)
	{
		BrBx = (int16_t)((BrPadX + 12) << 3);
		BrBy = (int16_t)(55 << 3);
		if (((key == 5 || key == 2) && BrPrevKey == 0) || swClick)
		{
			BrState = BR_PLAY;
		}
	}
	else if (BrState == BR_PLAY)
	{
		BrBx += BrVx;
		BrBy += BrVy;
		bx = (int16_t)(BrBx >> 3);
		by = (int16_t)(BrBy >> 3);

		/* 左右与顶部反弹 */
		if (bx <= 2)   { BrBx = (int16_t)(2 << 3);   if (BrVx < 0) BrVx = -BrVx; }
		if (bx >= 125) { BrBx = (int16_t)(125 << 3); if (BrVx > 0) BrVx = -BrVx; }
		if (by <= 12)  { BrBy = (int16_t)(12 << 3);  if (BrVy < 0) BrVy = -BrVy; }

		/* 挡板碰撞 (根据击中位置改变角度) */
		if (BrVy > 0 && by >= 57 && by <= 61 && bx >= BrPadX - 1 && bx <= BrPadX + 25)
		{
			int16_t hit = (int16_t)(bx - (BrPadX + 12));
			BrVy = -BrVy;
			BrVx = (int16_t)(hit * 2);
			if (BrVx > -6 && BrVx < 6) BrVx = (hit >= 0) ? 8 : -8;
		}

		/* 砖块碰撞 */
		if (by >= 13 && by < 13 + BR_ROWS * 5 && bx >= 4 && bx < 4 + BR_COLS * 12)
		{
			uint8_t r = (uint8_t)((by - 13) / 5);
			uint8_t c = (uint8_t)((bx - 4) / 12);
			if (r < BR_ROWS && c < BR_COLS && BrBricks[r][c])
			{
				BrBricks[r][c] = 0;
				BrVy = -BrVy;
				if (BrScore < 9990) BrScore += 10;
				if (BrLeft > 0) BrLeft--;
				if (BrLeft == 0)
				{
					if (BrLevel < 9) BrLevel++;
					ResetBricks();
					ResetBall();
				}
			}
		}

		/* 落底掉命 */
		if (by > 63)
		{
			if (BrLives > 1)
			{
				BrLives--;
				ResetBall();
			}
			else
			{
				BrLives = 0;
				BrState = BR_OVER;
			}
		}
	}
	else if (BrState == BR_OVER)
	{
		if ((key == 5 && BrPrevKey == 0) || swClick)
		{
			Delay_ms(150);
			BrickHit_Init();
		}
	}

	BrPrevKey = key;
	Render_Breakout();
	Delay_ms(22);
	return 0;
}
