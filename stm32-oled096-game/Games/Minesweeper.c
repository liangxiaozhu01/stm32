#include "Minesweeper.h"
#include "OLED.h"
#include "ADKey.h"
#include "Delay.h"
#include "GameMenu.h"

#define MS_COLS			10
#define MS_ROWS			7
#define MS_MINES		10
#define MS_CELL			8

#define MS_PLAY			0
#define MS_WIN			1
#define MS_OVER			2

/* 紧凑 3x5 数字点阵 (1~8) 用于 8x8 格子内清晰显示周围雷数 */
static const uint8_t Digit3x5[9][5] = {
	{0x0,0x0,0x0,0x0,0x0}, /* 0 */
	{0x2,0x6,0x2,0x2,0x7}, /* 1 */
	{0x7,0x1,0x7,0x4,0x7}, /* 2 */
	{0x7,0x1,0x7,0x1,0x7}, /* 3 */
	{0x5,0x5,0x7,0x1,0x1}, /* 4 */
	{0x7,0x4,0x7,0x1,0x7}, /* 5 */
	{0x7,0x4,0x7,0x5,0x7}, /* 6 */
	{0x7,0x1,0x1,0x2,0x2}, /* 7 */
	{0x7,0x5,0x7,0x5,0x7}  /* 8 */
};

static uint8_t MsState;
static uint8_t MineMap[MS_ROWS][MS_COLS];	/* 1=有雷 */
static uint8_t AdjMap[MS_ROWS][MS_COLS];	/* 周围雷数 0~8 */
static uint8_t VisMap[MS_ROWS][MS_COLS];	/* 0=未翻开 1=已翻开 2=插旗 */

static int8_t  CurX, CurY;
static uint8_t FirstDig;
static uint8_t FlagCount;
static uint8_t OpenCount;
static uint8_t PrevKey;
static uint8_t BlinkTick;
static uint16_t MsRng;

static uint16_t MsRand(void)
{
	MsRng = (uint16_t)(MsRng * 25173U + 13849U);
	return MsRng;
}

static void PlaceMines(int8_t safeX, int8_t safeY)
{
	uint8_t placed = 0;
	int8_t r, c, dr, dc;

	while (placed < MS_MINES)
	{
		c = (int8_t)(MsRand() % MS_COLS);
		r = (int8_t)(MsRand() % MS_ROWS);
		if (MineMap[r][c]) continue;
		if (c == safeX && r == safeY) continue;
		MineMap[r][c] = 1;
		placed++;
	}

	for (r = 0; r < MS_ROWS; r++)
	{
		for (c = 0; c < MS_COLS; c++)
		{
			uint8_t cnt = 0;
			for (dr = -1; dr <= 1; dr++)
			{
				for (dc = -1; dc <= 1; dc++)
				{
					int8_t nr = r + dr;
					int8_t nc = c + dc;
					if (nr >= 0 && nr < MS_ROWS && nc >= 0 && nc < MS_COLS)
					{
						if (MineMap[nr][nc]) cnt++;
					}
				}
			}
			AdjMap[r][c] = cnt;
		}
	}
}

/* 非递归广度展开空白区域 */
static void FloodOpen(int8_t sx, int8_t sy)
{
	int8_t qx[70];
	int8_t qy[70];
	uint8_t head = 0, tail = 0;
	int8_t x, y, dr, dc;

	if (VisMap[sy][sx] != 0) return;
	VisMap[sy][sx] = 1;
	OpenCount++;
	qx[tail] = sx;
	qy[tail] = sy;
	tail++;

	while (head < tail)
	{
		x = qx[head];
		y = qy[head];
		head++;

		if (AdjMap[y][x] != 0) continue;

		for (dr = -1; dr <= 1; dr++)
		{
			for (dc = -1; dc <= 1; dc++)
			{
				int8_t nx = x + dc;
				int8_t ny = y + dr;
				if (nx >= 0 && nx < MS_COLS && ny >= 0 && ny < MS_ROWS)
				{
					if (VisMap[ny][nx] == 0 && !MineMap[ny][nx])
					{
						VisMap[ny][nx] = 1;
						OpenCount++;
						if (tail < 70)
						{
							qx[tail] = nx;
							qy[tail] = ny;
							tail++;
						}
					}
				}
			}
		}
	}
}

static void DigCell(int8_t x, int8_t y)
{
	if (VisMap[y][x] != 0) return;

	if (FirstDig)
	{
		FirstDig = 0;
		PlaceMines(x, y);
	}

	if (MineMap[y][x])
	{
		VisMap[y][x] = 1;
		MsState = MS_OVER;
		return;
	}

	FloodOpen(x, y);

	if (OpenCount >= (MS_COLS * MS_ROWS - MS_MINES))
	{
		MsState = MS_WIN;
	}
}

static void ToggleFlag(int8_t x, int8_t y)
{
	if (VisMap[y][x] == 0)
	{
		VisMap[y][x] = 2;
		FlagCount++;
	}
	else if (VisMap[y][x] == 2)
	{
		VisMap[y][x] = 0;
		if (FlagCount > 0) FlagCount--;
	}
}

void Minesweeper_Init(void)
{
	uint8_t r, c;
	MsState = MS_PLAY;
	CurX = MS_COLS / 2;
	CurY = MS_ROWS / 2;
	FirstDig = 1;
	FlagCount = 0;
	OpenCount = 0;
	PrevKey = 0;
	BlinkTick = 0;
	MsRng = (uint16_t)(TIM2->CNT ^ 0xA55A);

	for (r = 0; r < MS_ROWS; r++)
	{
		for (c = 0; c < MS_COLS; c++)
		{
			MineMap[r][c] = 0;
			AdjMap[r][c] = 0;
			VisMap[r][c] = 0;
		}
	}
}

static void DrawDigit3x5(int16_t x, int16_t y, uint8_t d)
{
	uint8_t r, c;
	if (d < 1 || d > 8) return;
	for (r = 0; r < 5; r++)
	{
		for (c = 0; c < 3; c++)
		{
			if (Digit3x5[d][r] & (4 >> c))
			{
				OLED_DrawPixel(x + c, y + r, 1);
			}
		}
	}
}

static void Render_Minesweeper(uint8_t flagReady)
{
	uint8_t r, c;
	int16_t ox = 2;
	int16_t oy = 4;
	int16_t x, y;

	OLED_ClearBuf();

	/* 绘制 10x7 雷区 */
	for (r = 0; r < MS_ROWS; r++)
	{
		for (c = 0; c < MS_COLS; c++)
		{
			x = ox + (int16_t)c * MS_CELL;
			y = oy + (int16_t)r * MS_CELL;

			if (MsState == MS_OVER && MineMap[r][c])
			{
				/* 踩雷后显示全部地雷 */
				OLED_FillRect(x + 2, y + 2, 4, 4, 1);
				OLED_DrawPixel(x + 1, y + 1, 1);
				OLED_DrawPixel(x + 6, y + 1, 1);
				OLED_DrawPixel(x + 1, y + 6, 1);
				OLED_DrawPixel(x + 6, y + 6, 1);
			}
			else if (VisMap[r][c] == 0)
			{
				/* 未翻开实心方块 */
				OLED_FillRect(x + 1, y + 1, 6, 6, 1);
			}
			else if (VisMap[r][c] == 2)
			{
				/* 小红旗图标 */
				OLED_DrawVLine(x + 2, y + 1, y + 6, 1);
				OLED_FillRect(x + 3, y + 1, 3, 3, 1);
				OLED_DrawHLine(x + 1, x + 5, y + 6, 1);
			}
			else
			{
				/* 已翻开数字或空白 */
				OLED_DrawPixel(x, y, 1);
				if (AdjMap[r][c] > 0)
				{
					DrawDigit3x5(x + 2, y + 1, AdjMap[r][c]);
				}
			}
		}
	}

	/* 闪烁光标框 */
	if (MsState == MS_PLAY && ((BlinkTick >> 1) & 1))
	{
		x = ox + (int16_t)CurX * MS_CELL;
		y = oy + (int16_t)CurY * MS_CELL;
		OLED_DrawRect(x, y, MS_CELL, MS_CELL, 1);
		if (VisMap[CurY][CurX] == 0)
		{
			OLED_DrawRect(x + 2, y + 2, 4, 4, 0);
		}
	}

	/* 右侧状态栏 */
	OLED_DrawVLine(84, 0, 63, 1);
	OLED_DrawString5x7(87, 3, "MINES", 1);
	OLED_DrawHLine(86, 126, 12, 1);

	OLED_DrawString5x7(87, 15, "M:", 1);
	OLED_DrawNum5x7(100, 15, MS_MINES, 2, 1);

	OLED_DrawString5x7(87, 25, "F:", 1);
	OLED_DrawNum5x7(100, 25, FlagCount, 2, 1);

	if (MsState == MS_WIN)
	{
		OLED_DrawString5x7(87, 38, "WIN!!", 1);
		OLED_DrawString5x7(87, 50, "A:Rty", 1);
	}
	else if (MsState == MS_OVER)
	{
		OLED_DrawString5x7(87, 38, "BOOM!", 1);
		OLED_DrawString5x7(87, 50, "A:Rty", 1);
	}
	else if (flagReady)
	{
		OLED_DrawString5x7(87, 38, ">FLAG", 1);
		OLED_DrawString5x7(87, 50, "Rel!", 1);
	}
	else
	{
		OLED_DrawString5x7(87, 38, "A:Dig", 1);
		OLED_DrawString5x7(87, 48, "1s:Fg", 1);
		OLED_DrawString5x7(87, 56, "1s:Ex", 1);
	}

	ExitHold_DrawBar();
	OLED_Update();
}

uint8_t Minesweeper_Loop(void)
{
	uint8_t key;
	uint8_t rising;

	key = Key_GetMask();
	if (ExitHold_Update(key))
	{
		return 1;
	}

	rising = (uint8_t)(key & ~PrevKey);
	if (MsState == MS_PLAY)
	{
		/* 方向键移动光标 */
		if ((rising & KEY_LEFT)  && CurX > 0)           CurX--;
		if ((rising & KEY_RIGHT) && CurX < MS_COLS - 1) CurX++;
		if ((rising & KEY_UP)    && CurY > 0)           CurY--;
		if ((rising & KEY_DOWN)  && CurY < MS_ROWS - 1) CurY++;

		/* A 键短按挖开，B 键短按直接插旗/拔旗 */
		if (rising & KEY_A)
		{
			DigCell(CurX, CurY);
		}
		if (rising & KEY_B)
		{
			ToggleFlag(CurX, CurY);
		}

		PrevKey = key;
		BlinkTick++;
		Render_Minesweeper(0);
		Delay_ms(30);
	}
	else
	{
		Render_Minesweeper(0);
		if (rising & KEY_A)
		{
			Delay_ms(200);
			Minesweeper_Init();
		}
		PrevKey = key;
		Delay_ms(40);
	}

	return 0;
}
