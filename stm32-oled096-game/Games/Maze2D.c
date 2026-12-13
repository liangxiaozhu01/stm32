#include "Maze2D.h"
#include "OLED.h"
#include "ADKey.h"
#include "Delay.h"
#include "GameMenu.h"

#define M2_W		17
#define M2_H		13
#define M2_STACK	64

static uint8_t M2Map[M2_H][M2_W];	/* 1=墙, 0=路 */
static uint8_t M2StackX[M2_STACK];
static uint8_t M2StackY[M2_STACK];
static int8_t  M2Px, M2Py;
static uint16_t M2Rng;
static uint8_t M2Level;
static uint16_t M2Steps;
static uint8_t M2PrevKey;
static uint8_t M2Tick;

static uint16_t M2Rand(void)
{
	M2Rng = (uint16_t)(M2Rng * 25173U + 13849U);
	return M2Rng;
}

static void GenMaze2D(void)
{
	uint8_t r, c, top, cnt, pick, d;
	uint8_t dirs[4];
	int8_t cx, cy, nx, ny;
	static const int8_t dx[4] = { 0, 2, 0, -2 };
	static const int8_t dy[4] = { -2, 0, 2, 0 };

	for (r = 0; r < M2_H; r++)
	{
		for (c = 0; c < M2_W; c++)
		{
			M2Map[r][c] = 1;
		}
	}

	top = 0;
	M2StackX[0] = 1;
	M2StackY[0] = 1;
	M2Map[1][1] = 0;

	while (1)
	{
		cx = (int8_t)M2StackX[top];
		cy = (int8_t)M2StackY[top];
		cnt = 0;

		for (d = 0; d < 4; d++)
		{
			nx = (int8_t)(cx + dx[d]);
			ny = (int8_t)(cy + dy[d]);
			if (nx > 0 && nx < M2_W - 1 && ny > 0 && ny < M2_H - 1 && M2Map[ny][nx] == 1)
			{
				dirs[cnt++] = d;
			}
		}

		if (cnt > 0)
		{
			pick = dirs[M2Rand() % cnt];
			nx = (int8_t)(cx + dx[pick]);
			ny = (int8_t)(cy + dy[pick]);
			M2Map[cy + (dy[pick] >> 1)][cx + (dx[pick] >> 1)] = 0;
			M2Map[ny][nx] = 0;
			if (top + 1 < M2_STACK)
			{
				top++;
				M2StackX[top] = (uint8_t)nx;
				M2StackY[top] = (uint8_t)ny;
			}
		}
		else
		{
			if (top == 0) break;
			top--;
		}
	}

	M2Px = 1;
	M2Py = 1;
	M2Steps = 0;
}

void Maze2D_Init(void)
{
	M2Rng = (uint16_t)(TIM2->CNT ^ 0x3B71);
	M2Level = 1;
	M2PrevKey = 0;
	M2Tick = 0;
	GenMaze2D();
}

static void Render_Maze2D(void)
{
	uint8_t r, c;
	int16_t ox = 2, oy = 6, x, y;

	OLED_ClearBuf();

	/* 左侧 17x13 迷宫 (每格 4x4 = 68x52) */
	for (r = 0; r < M2_H; r++)
	{
		for (c = 0; c < M2_W; c++)
		{
			if (M2Map[r][c])
			{
				OLED_FillRect(ox + (int16_t)c * 4, oy + (int16_t)r * 4, 4, 4, 1);
			}
		}
	}

	/* 终点闪烁标记 (15, 11) */
	x = ox + (M2_W - 2) * 4;
	y = oy + (M2_H - 2) * 4;
	if (M2Tick & 4)
	{
		OLED_DrawRect(x, y, 4, 4, 1);
	}
	else
	{
		OLED_FillRect(x + 1, y + 1, 2, 2, 1);
	}

	/* 玩家 */
	x = ox + (int16_t)M2Px * 4;
	y = oy + (int16_t)M2Py * 4;
	OLED_FillRect(x + 1, y + 1, 2, 2, 1);
	if (M2Tick & 2)
	{
		OLED_DrawPixel(x, y + 1, 1);
		OLED_DrawPixel(x + 3, y + 1, 1);
	}

	/* 右侧状态栏 */
	OLED_DrawVLine(72, 0, 63, 1);
	OLED_DrawString5x7(76, 4, "MAZE 2D", 1);
	OLED_DrawHLine(76, 125, 13, 1);

	OLED_DrawString5x7(76, 18, "LV:", 1);
	OLED_DrawNum5x7(96, 18, M2Level, 2, 1);

	OLED_DrawString5x7(76, 29, "ST:", 1);
	OLED_DrawNum5x7(96, 29, M2Steps, 3, 1);

	OLED_DrawString5x7(76, 43, "A:New", 1);
	OLED_DrawString5x7(76, 53, "1s:Menu", 1);

	ExitHold_DrawBar();
	OLED_Update();
}

uint8_t Maze2D_Loop(void)
{
	uint8_t key;
	int8_t nx = M2Px, ny = M2Py;

	key = ADKey_ParseKey(ADKey_GetADC());
	if (ExitHold_Update(key))
	{
		return 1;
	}

	M2Tick++;
	if (key != M2PrevKey && key != 0)
	{
		if (key == 1)      nx--;
		else if (key == 4) nx++;
		else if (key == 2) ny--;
		else if (key == 3) ny++;
		else if (key == 5)
		{
			GenMaze2D();
			M2PrevKey = key;
			Render_Maze2D();
			Delay_ms(30);
			return 0;
		}

		if (nx >= 0 && nx < M2_W && ny >= 0 && ny < M2_H && M2Map[ny][nx] == 0)
		{
			M2Px = nx;
			M2Py = ny;
			if (M2Steps < 999) M2Steps++;
			if (M2Px == M2_W - 2 && M2Py == M2_H - 2)
			{
				M2Level++;
				GenMaze2D();
			}
		}
	}

	M2PrevKey = key;
	Render_Maze2D();
	Delay_ms(30);
	return 0;
}
