#include "Gomoku.h"
#include "OLED.h"
#include "ADKey.h"
#include "Delay.h"
#include "GameMenu.h"

#define GM_N		9
#define GM_PLAY		0
#define GM_WIN		1
#define GM_LOSE		2
#define GM_DRAW		3

static uint8_t GmBoard[GM_N][GM_N];	/* 0=空 1=玩家(实心) 2=AI(空心) */
static int8_t  GmCurX, GmCurY;
static uint8_t GmState;
static uint8_t GmMoves;
static uint8_t GmPrevKey;
static uint8_t GmTick;

static const int8_t GmDirs[4][2] = { {1,0}, {0,1}, {1,1}, {1,-1} };

void Gomoku_Init(void)
{
	uint8_t r, c;
	for (r = 0; r < GM_N; r++)
	{
		for (c = 0; c < GM_N; c++)
		{
			GmBoard[r][c] = 0;
		}
	}
	GmCurX = 4;
	GmCurY = 4;
	GmState = GM_PLAY;
	GmMoves = 0;
	GmPrevKey = 0;
	GmTick = 0;
}

static uint8_t CheckFive(int8_t x, int8_t y, uint8_t who)
{
	uint8_t d;
	int8_t dx, dy, nx, ny, cnt;

	for (d = 0; d < 4; d++)
	{
		dx = GmDirs[d][0];
		dy = GmDirs[d][1];
		cnt = 1;

		nx = (int8_t)(x + dx);
		ny = (int8_t)(y + dy);
		while (nx >= 0 && nx < GM_N && ny >= 0 && ny < GM_N && GmBoard[ny][nx] == who)
		{
			cnt++;
			nx += dx;
			ny += dy;
		}

		nx = (int8_t)(x - dx);
		ny = (int8_t)(y - dy);
		while (nx >= 0 && nx < GM_N && ny >= 0 && ny < GM_N && GmBoard[ny][nx] == who)
		{
			cnt++;
			nx -= dx;
			ny -= dy;
		}

		if (cnt >= 5) return 1;
	}
	return 0;
}

static int16_t EvalPoint(int8_t x, int8_t y, uint8_t who)
{
	uint8_t d;
	int8_t dx, dy, nx, ny, cnt, open;
	int16_t score = 0;

	for (d = 0; d < 4; d++)
	{
		dx = GmDirs[d][0];
		dy = GmDirs[d][1];
		cnt = 1;
		open = 0;

		nx = (int8_t)(x + dx);
		ny = (int8_t)(y + dy);
		while (nx >= 0 && nx < GM_N && ny >= 0 && ny < GM_N && GmBoard[ny][nx] == who)
		{
			cnt++;
			nx += dx;
			ny += dy;
		}
		if (nx >= 0 && nx < GM_N && ny >= 0 && ny < GM_N && GmBoard[ny][nx] == 0) open++;

		nx = (int8_t)(x - dx);
		ny = (int8_t)(y - dy);
		while (nx >= 0 && nx < GM_N && ny >= 0 && ny < GM_N && GmBoard[ny][nx] == who)
		{
			cnt++;
			nx -= dx;
			ny -= dy;
		}
		if (nx >= 0 && nx < GM_N && ny >= 0 && ny < GM_N && GmBoard[ny][nx] == 0) open++;

		if (cnt >= 5) score += 10000;
		else if (cnt == 4 && open == 2) score += 2000;
		else if (cnt == 4 && open == 1) score += 400;
		else if (cnt == 3 && open == 2) score += 300;
		else if (cnt == 3 && open == 1) score += 40;
		else if (cnt == 2 && open == 2) score += 20;
		else if (cnt == 2 && open == 1) score += 5;
	}
	return score;
}

static void AiMove(void)
{
	int8_t r, c, bestX = -1, bestY = -1;
	int16_t bestScore = -1, sc, atk, def;

	for (r = 0; r < GM_N; r++)
	{
		for (c = 0; c < GM_N; c++)
		{
			if (GmBoard[r][c] != 0) continue;
			atk = EvalPoint(c, r, 2);
			def = EvalPoint(c, r, 1);
			sc = (int16_t)(atk + (def * 9) / 10 + (8 - ((c > 4 ? c - 4 : 4 - c) + (r > 4 ? r - 4 : 4 - r))));
			if (sc > bestScore)
			{
				bestScore = sc;
				bestX = c;
				bestY = r;
			}
		}
	}

	if (bestX >= 0)
	{
		GmBoard[bestY][bestX] = 2;
		GmMoves++;
		if (CheckFive(bestX, bestY, 2))
		{
			GmState = GM_LOSE;
		}
		else if (GmMoves >= GM_N * GM_N)
		{
			GmState = GM_DRAW;
		}
	}
}

static void Render_Gomoku(void)
{
	uint8_t i, r, c;
	int16_t ox = 6, oy = 6, px, py;

	OLED_ClearBuf();

	/* 9x9 棋盘 (每格 6px, 范围 6..54) */
	for (i = 0; i < GM_N; i++)
	{
		OLED_DrawHLine(ox, ox + 48, oy + (int16_t)i * 6, 1);
		OLED_DrawVLine(ox + (int16_t)i * 6, oy, oy + 48, 1);
	}

	for (r = 0; r < GM_N; r++)
	{
		for (c = 0; c < GM_N; c++)
		{
			px = ox + (int16_t)c * 6;
			py = oy + (int16_t)r * 6;
			if (GmBoard[r][c] == 1)
			{
				/* 玩家: 实心圆点 */
				OLED_FillRect(px - 2, py - 2, 5, 5, 1);
			}
			else if (GmBoard[r][c] == 2)
			{
				/* AI: 空心白子 */
				OLED_FillRect(px - 2, py - 2, 5, 5, 0);
				OLED_DrawRect(px - 2, py - 2, 5, 5, 1);
			}
		}
	}

	/* 闪烁光标 */
	if (GmState == GM_PLAY && (GmTick & 4))
	{
		px = ox + (int16_t)GmCurX * 6;
		py = oy + (int16_t)GmCurY * 6;
		OLED_DrawPixel(px - 3, py - 3, 1);
		OLED_DrawPixel(px + 3, py - 3, 1);
		OLED_DrawPixel(px - 3, py + 3, 1);
		OLED_DrawPixel(px + 3, py + 3, 1);
	}

	/* 右侧状态栏 */
	OLED_DrawVLine(64, 0, 63, 1);
	OLED_DrawString5x7(68, 4, "GOMOKU", 1);
	OLED_DrawHLine(68, 124, 13, 1);

	OLED_FillRect(70, 18, 5, 5, 1);
	OLED_DrawString5x7(78, 17, "YOU", 1);
	OLED_DrawRect(70, 28, 5, 5, 1);
	OLED_DrawString5x7(78, 27, "CPU", 1);

	if (GmState == GM_WIN)
	{
		OLED_DrawString5x7(68, 40, "YOU WIN!", 1);
		OLED_DrawString5x7(68, 52, "A:Again", 1);
	}
	else if (GmState == GM_LOSE)
	{
		OLED_DrawString5x7(68, 40, "CPU WIN!", 1);
		OLED_DrawString5x7(68, 52, "A:Again", 1);
	}
	else if (GmState == GM_DRAW)
	{
		OLED_DrawString5x7(68, 40, "DRAW!", 1);
		OLED_DrawString5x7(68, 52, "A:Again", 1);
	}
	else
	{
		OLED_DrawString5x7(68, 42, "A:Put", 1);
		OLED_DrawString5x7(68, 53, "1s:Menu", 1);
	}

	ExitHold_DrawBar();
	OLED_Update();
}

uint8_t Gomoku_Loop(void)
{
	uint8_t key;

	key = ADKey_ParseKey(ADKey_GetADC());
	if (ExitHold_Update(key))
	{
		return 1;
	}

	GmTick++;
	if (key != GmPrevKey && key != 0)
	{
		if (GmState == GM_PLAY)
		{
			if (key == 1 && GmCurX > 0) GmCurX--;
			else if (key == 4 && GmCurX < GM_N - 1) GmCurX++;
			else if (key == 2 && GmCurY > 0) GmCurY--;
			else if (key == 3 && GmCurY < GM_N - 1) GmCurY++;
			else if (key == 5 && GmBoard[GmCurY][GmCurX] == 0)
			{
				GmBoard[GmCurY][GmCurX] = 1;
				GmMoves++;
				if (CheckFive(GmCurX, GmCurY, 1))
				{
					GmState = GM_WIN;
				}
				else if (GmMoves >= GM_N * GM_N)
				{
					GmState = GM_DRAW;
				}
				else
				{
					AiMove();
				}
			}
		}
		else if (key == 5)
		{
			Delay_ms(150);
			Gomoku_Init();
		}
	}

	GmPrevKey = key;
	Render_Gomoku();
	Delay_ms(30);
	return 0;
}
