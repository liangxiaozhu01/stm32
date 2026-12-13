#include "TicTacToe.h"
#include "OLED.h"
#include "ADKey.h"
#include "Delay.h"
#include "GameMenu.h"

#define TTT_PLAY	0
#define TTT_WIN		1
#define TTT_LOSE	2
#define TTT_DRAW	3

static uint8_t TttBoard[9];	/* 0=空 1=玩家(X) 2=AI(O) */
static uint8_t TttCur;
static uint8_t TttState;
static uint8_t TttWins, TttLoses;
static uint8_t TttPrevKey;
static uint8_t TttTick;

static const uint8_t TttLines[8][3] = {
	{0,1,2},{3,4,5},{6,7,8},
	{0,3,6},{1,4,7},{2,5,8},
	{0,4,8},{2,4,6}
};

static void ResetBoard(void)
{
	uint8_t i;
	for (i = 0; i < 9; i++) TttBoard[i] = 0;
	TttCur = 4;
	TttState = TTT_PLAY;
}

void TicTacToe_Init(void)
{
	TttWins = 0;
	TttLoses = 0;
	TttPrevKey = 0;
	TttTick = 0;
	ResetBoard();
}

static uint8_t CheckWinner(uint8_t who)
{
	uint8_t i;
	for (i = 0; i < 8; i++)
	{
		if (TttBoard[TttLines[i][0]] == who &&
		    TttBoard[TttLines[i][1]] == who &&
		    TttBoard[TttLines[i][2]] == who)
		{
			return 1;
		}
	}
	return 0;
}

static uint8_t IsFull(void)
{
	uint8_t i;
	for (i = 0; i < 9; i++)
	{
		if (TttBoard[i] == 0) return 0;
	}
	return 1;
}

static void TttAiMove(void)
{
	uint8_t i;
	static const uint8_t pref[9] = { 4, 0, 2, 6, 8, 1, 3, 5, 7 };

	/* 1. 能赢直接赢 */
	for (i = 0; i < 9; i++)
	{
		if (TttBoard[i] == 0)
		{
			TttBoard[i] = 2;
			if (CheckWinner(2)) return;
			TttBoard[i] = 0;
		}
	}
	/* 2. 堵住玩家制胜点 */
	for (i = 0; i < 9; i++)
	{
		if (TttBoard[i] == 0)
		{
			TttBoard[i] = 1;
			if (CheckWinner(1))
			{
				TttBoard[i] = 2;
				return;
			}
			TttBoard[i] = 0;
		}
	}
	/* 3. 按中心->四角->四边优先级落子 */
	for (i = 0; i < 9; i++)
	{
		if (TttBoard[pref[i]] == 0)
		{
			TttBoard[pref[i]] = 2;
			return;
		}
	}
}

static void Render_TicTacToe(void)
{
	uint8_t i, r, c, k;
	int16_t ox = 5, oy = 5, x, y;

	OLED_ClearBuf();

	/* 3x3 井字棋盘 (54x54, 每格 18x18) */
	OLED_DrawVLine(ox + 18, oy, oy + 53, 1);
	OLED_DrawVLine(ox + 36, oy, oy + 53, 1);
	OLED_DrawHLine(ox, ox + 53, oy + 18, 1);
	OLED_DrawHLine(ox, ox + 53, oy + 36, 1);

	for (i = 0; i < 9; i++)
	{
		r = (uint8_t)(i / 3);
		c = (uint8_t)(i % 3);
		x = ox + (int16_t)c * 18;
		y = oy + (int16_t)r * 18;

		if (TttBoard[i] == 1)
		{
			/* 绘制粗 X */
			for (k = 0; k < 10; k++)
			{
				OLED_DrawPixel(x + 4 + k, y + 4 + k, 1);
				OLED_DrawPixel(x + 5 + k, y + 4 + k, 1);
				OLED_DrawPixel(x + 13 - k, y + 4 + k, 1);
				OLED_DrawPixel(x + 12 - k, y + 4 + k, 1);
			}
		}
		else if (TttBoard[i] == 2)
		{
			/* 绘制粗 O */
			OLED_DrawRect(x + 4, y + 4, 10, 10, 1);
			OLED_DrawRect(x + 5, y + 5, 8, 8, 1);
		}
	}

	/* 光标框 */
	if (TttState == TTT_PLAY && (TttTick & 4))
	{
		r = (uint8_t)(TttCur / 3);
		c = (uint8_t)(TttCur % 3);
		OLED_DrawRect(ox + (int16_t)c * 18 + 2, oy + (int16_t)r * 18 + 2, 14, 14, 1);
	}

	/* 右侧状态栏 */
	OLED_DrawVLine(64, 0, 63, 1);
	OLED_DrawString5x7(68, 4, "TIC-TAC", 1);
	OLED_DrawHLine(68, 124, 13, 1);

	OLED_DrawString5x7(68, 17, "W:", 1);
	OLED_DrawNum5x7(80, 17, TttWins, 2, 1);
	OLED_DrawString5x7(96, 17, "L:", 1);
	OLED_DrawNum5x7(108, 17, TttLoses, 2, 1);

	if (TttState == TTT_WIN)
	{
		OLED_DrawString5x7(68, 32, "YOU WIN!", 1);
		OLED_DrawString5x7(68, 46, "A:Next", 1);
	}
	else if (TttState == TTT_LOSE)
	{
		OLED_DrawString5x7(68, 32, "CPU WIN!", 1);
		OLED_DrawString5x7(68, 46, "A:Next", 1);
	}
	else if (TttState == TTT_DRAW)
	{
		OLED_DrawString5x7(68, 32, "DRAW!", 1);
		OLED_DrawString5x7(68, 46, "A:Next", 1);
	}
	else
	{
		OLED_DrawString5x7(68, 34, "A:Put X", 1);
		OLED_DrawString5x7(68, 52, "1s:Menu", 1);
	}

	ExitHold_DrawBar();
	OLED_Update();
}

uint8_t TicTacToe_Loop(void)
{
	uint8_t key;
	uint8_t r, c;

	key = ADKey_ParseKey(ADKey_GetADC());
	if (ExitHold_Update(key))
	{
		return 1;
	}

	TttTick++;
	if (key != TttPrevKey && key != 0)
	{
		if (TttState == TTT_PLAY)
		{
			r = (uint8_t)(TttCur / 3);
			c = (uint8_t)(TttCur % 3);
			if (key == 1 && c > 0) c--;
			else if (key == 4 && c < 2) c++;
			else if (key == 2 && r > 0) r--;
			else if (key == 3 && r < 2) r++;
			TttCur = (uint8_t)(r * 3 + c);

			if (key == 5 && TttBoard[TttCur] == 0)
			{
				TttBoard[TttCur] = 1;
				if (CheckWinner(1))
				{
					TttState = TTT_WIN;
					if (TttWins < 99) TttWins++;
				}
				else if (IsFull())
				{
					TttState = TTT_DRAW;
				}
				else
				{
					TttAiMove();
					if (CheckWinner(2))
					{
						TttState = TTT_LOSE;
						if (TttLoses < 99) TttLoses++;
					}
					else if (IsFull())
					{
						TttState = TTT_DRAW;
					}
				}
			}
		}
		else if (key == 5)
		{
			ResetBoard();
		}
	}

	TttPrevKey = key;
	Render_TicTacToe();
	Delay_ms(30);
	return 0;
}
