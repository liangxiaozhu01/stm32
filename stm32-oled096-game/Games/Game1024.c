#include "Game1024.h"
#include "OLED.h"
#include "ADKey.h"
#include "Delay.h"
#include "GameMenu.h"

#define G2_PLAY			0
#define G2_OVER			1
#define G2_WIN			2

/* 紧凑 3x5 数字点阵 (0~9)，确保 1024/2048 四位数也能居中整齐显示 */
static const uint8_t MiniNum[10][5] = {
	{0x7,0x5,0x5,0x5,0x7}, /* 0 */
	{0x2,0x6,0x2,0x2,0x7}, /* 1 */
	{0x7,0x1,0x7,0x4,0x7}, /* 2 */
	{0x7,0x1,0x7,0x1,0x7}, /* 3 */
	{0x5,0x5,0x7,0x1,0x1}, /* 4 */
	{0x7,0x4,0x7,0x1,0x7}, /* 5 */
	{0x7,0x4,0x7,0x5,0x7}, /* 6 */
	{0x7,0x1,0x1,0x2,0x2}, /* 7 */
	{0x7,0x5,0x7,0x5,0x7}, /* 8 */
	{0x7,0x5,0x7,0x1,0x7}  /* 9 */
};

static uint8_t G2State;
static uint16_t Grid[4][4];
static uint16_t G2Score;
static uint8_t PrevKey;
static uint16_t G2Rng;

static uint16_t G2Rand(void)
{
	G2Rng = (uint16_t)(G2Rng * 25173U + 13849U);
	return G2Rng;
}

static void SpawnTile(void)
{
	uint8_t emptyR[16], emptyC[16];
	uint8_t cnt = 0;
	uint8_t r, c, pick;

	for (r = 0; r < 4; r++)
	{
		for (c = 0; c < 4; c++)
		{
			if (Grid[r][c] == 0)
			{
				emptyR[cnt] = r;
				emptyC[cnt] = c;
				cnt++;
			}
		}
	}

	if (cnt == 0) return;
	pick = (uint8_t)(G2Rand() % cnt);
	Grid[emptyR[pick]][emptyC[pick]] = ((G2Rand() % 10) == 0) ? 4 : 2;
}

static uint8_t HasValidMove(void)
{
	uint8_t r, c;
	for (r = 0; r < 4; r++)
	{
		for (c = 0; c < 4; c++)
		{
			if (Grid[r][c] == 0) return 1;
			if (c < 3 && Grid[r][c] == Grid[r][c + 1]) return 1;
			if (r < 3 && Grid[r][c] == Grid[r + 1][c]) return 1;
		}
	}
	return 0;
}

/* 压缩并合并长度为 4 的一行/列，返回是否发生变化 */
static uint8_t SlideLine(uint16_t line[4])
{
	uint16_t tmp[4] = {0, 0, 0, 0};
	uint16_t out[4] = {0, 0, 0, 0};
	uint8_t i, idx = 0, outIdx = 0;
	uint8_t moved = 0;

	for (i = 0; i < 4; i++)
	{
		if (line[i] != 0) tmp[idx++] = line[i];
	}

	i = 0;
	while (i < idx)
	{
		if (i + 1 < idx && tmp[i] == tmp[i + 1])
		{
			out[outIdx] = (uint16_t)(tmp[i] * 2);
			G2Score += out[outIdx];
			if (out[outIdx] >= 1024) G2State = G2_WIN;
			outIdx++;
			i += 2;
		}
		else
		{
			out[outIdx++] = tmp[i];
			i++;
		}
	}

	for (i = 0; i < 4; i++)
	{
		if (line[i] != out[i]) moved = 1;
		line[i] = out[i];
	}
	return moved;
}

/* dir: 1=左 2=上 3=下 4=右 */
static void MoveBoard(uint8_t dir)
{
	uint8_t r, c;
	uint8_t changed = 0;
	uint16_t line[4];

	if (dir == 1)
	{
		for (r = 0; r < 4; r++)
		{
			for (c = 0; c < 4; c++) line[c] = Grid[r][c];
			if (SlideLine(line)) changed = 1;
			for (c = 0; c < 4; c++) Grid[r][c] = line[c];
		}
	}
	else if (dir == 4)
	{
		for (r = 0; r < 4; r++)
		{
			for (c = 0; c < 4; c++) line[c] = Grid[r][3 - c];
			if (SlideLine(line)) changed = 1;
			for (c = 0; c < 4; c++) Grid[r][3 - c] = line[c];
		}
	}
	else if (dir == 2)
	{
		for (c = 0; c < 4; c++)
		{
			for (r = 0; r < 4; r++) line[r] = Grid[r][c];
			if (SlideLine(line)) changed = 1;
			for (r = 0; r < 4; r++) Grid[r][c] = line[r];
		}
	}
	else if (dir == 3)
	{
		for (c = 0; c < 4; c++)
		{
			for (r = 0; r < 4; r++) line[r] = Grid[3 - r][c];
			if (SlideLine(line)) changed = 1;
			for (r = 0; r < 4; r++) Grid[3 - r][c] = line[r];
		}
	}

	if (changed)
	{
		SpawnTile();
		if (G2State == G2_PLAY && !HasValidMove())
		{
			G2State = G2_OVER;
		}
	}
}

void Game1024_Init(void)
{
	uint8_t r, c;
	G2State = G2_PLAY;
	G2Score = 0;
	PrevKey = 0;
	G2Rng = (uint16_t)(TIM2->CNT ^ 0x7E31);

	for (r = 0; r < 4; r++)
	{
		for (c = 0; c < 4; c++)
		{
			Grid[r][c] = 0;
		}
	}
	SpawnTile();
	SpawnTile();
}

static void DrawMiniDigit(int16_t x, int16_t y, uint8_t d, uint8_t color)
{
	uint8_t r, c;
	if (d > 9) return;
	for (r = 0; r < 5; r++)
	{
		for (c = 0; c < 3; c++)
		{
			if (MiniNum[d][r] & (4 >> c))
			{
				OLED_DrawPixel(x + c, y + r, color);
			}
		}
	}
}

static void DrawCellValue(int16_t cx, int16_t cy, uint16_t val)
{
	uint8_t digits[4];
	uint8_t len = 0;
	uint8_t i;
	int16_t startX, startY;
	uint8_t color = (val >= 128) ? 0 : 1;

	/* >=128 的高阶方块用反色高亮显示 */
	if (val >= 128)
	{
		OLED_FillRect(cx + 1, cy + 1, 21, 12, 1);
	}

	while (val > 0 && len < 4)
	{
		digits[len++] = (uint8_t)(val % 10);
		val /= 10;
	}

	startX = cx + (23 - (int16_t)(len * 4 - 1)) / 2;
	startY = cy + 5;
	for (i = 0; i < len; i++)
	{
		DrawMiniDigit(startX + (int16_t)i * 4, startY, digits[len - 1 - i], color);
	}
}

static void Render_Game2048(void)
{
	uint8_t r, c;
	int16_t cx, cy;

	OLED_ClearBuf();

	/* 左侧 4x4 棋盘 (每格 23x14, 总计 93x57) */
	for (r = 0; r < 4; r++)
	{
		for (c = 0; c < 4; c++)
		{
			cx = 2 + (int16_t)c * 23;
			cy = 3 + (int16_t)r * 14;
			OLED_DrawRect(cx, cy, 23, 14, 1);
			if (Grid[r][c] > 0)
			{
				DrawCellValue(cx, cy, Grid[r][c]);
			}
		}
	}

	/* 右侧分数栏 (x = 97..127) */
	OLED_DrawString5x7(99, 3, "1024", 1);
	OLED_DrawHLine(98, 126, 12, 1);
	OLED_DrawString5x7(99, 16, "SCR:", 1);
	OLED_DrawNum5x7(99, 25, G2Score, 4, 1);

	if (G2State == G2_WIN)
	{
		OLED_DrawString5x7(99, 38, "WIN!", 1);
		OLED_DrawString5x7(99, 48, "A:Rst", 1);
	}
	else if (G2State == G2_OVER)
	{
		OLED_DrawString5x7(99, 38, "OVER", 1);
		OLED_DrawString5x7(99, 48, "A:Rst", 1);
	}
	else
	{
		OLED_DrawString5x7(99, 40, "A:Rst", 1);
		OLED_DrawString5x7(99, 51, "1s:Ex", 1);
	}

	ExitHold_DrawBar();
	OLED_Update();
}

uint8_t Game1024_Loop(void)
{
	uint8_t key;

	key = ADKey_ParseKey(ADKey_GetADC());
	if (ExitHold_Update(key))
	{
		return 1;
	}

	if (key != PrevKey)
	{
		if (G2State == G2_PLAY)
		{
			if (key >= 1 && key <= 4)
			{
				MoveBoard(key);
			}
			else if (key == 5)
			{
				Game1024_Init();
			}
		}
		else if (key == 5)
		{
			Delay_ms(200);
			Game1024_Init();
		}
	}
	PrevKey = key;

	Render_Game2048();
	Delay_ms(30);
	return 0;
}
