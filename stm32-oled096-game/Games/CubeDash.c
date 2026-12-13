#include "CubeDash.h"
#include "OLED.h"
#include "ADKey.h"
#include "Delay.h"
#include "GameMenu.h"

#define GD_GROUND	54
#define GD_LEN		80		/* 80 格关卡 (每格 12px = 960px 赛道) */
#define GD_PLAY		0
#define GD_WIN		1
#define GD_OVER		2

/*
 * 方块冲刺赛道编码 (每字符12px):
 * '.'=平地  '^'=尖刺  '#'=台阶方块  'P'=弹跳板  'S'=飞船传送门  'C'=方块传送门  'H'=高空障碍
 */
static const char GdTrack[GD_LEN + 1] =
	"......^.....^^....#..^..##...P....^..##..^..S...H....^...H...^..C....^..#..^^...";

static int16_t GdCamX;
static int16_t GdPy;		/* 角色底边 Y (x4 定点) */
static int16_t GdVy;
static uint8_t GdOnGnd;
static uint8_t GdShip;		/* 0=方块模式 1=飞船模式 */
static uint16_t GdAtt;		/* 尝试次数 */
static uint8_t GdState;
static uint8_t GdPrevKey;
static uint8_t GdTick;

static void StartRun(void)
{
	GdCamX = 0;
	GdPy = (int16_t)(GD_GROUND << 2);
	GdVy = 0;
	GdOnGnd = 1;
	GdShip = 0;
	GdState = GD_PLAY;
}

void CubeDash_Init(void)
{
	GdAtt = 1;
	GdPrevKey = 0;
	GdTick = 0;
	StartRun();
}

static void StepCubeDash(uint8_t key)
{
	uint8_t hold = (key & (KEY_UP | KEY_RIGHT | KEY_B)) ? 1 : 0;
	int16_t worldX, py, prevPy, idx;
	char ch;

	GdCamX += 4;
	worldX = (int16_t)(GdCamX + 24);
	if (worldX >= GD_LEN * 12)
	{
		GdState = GD_WIN;
		return;
	}

	prevPy = (int16_t)(GdPy >> 2);
	if (GdShip)
	{
		/* 飞船模式: 按住上升，松开下降 */
		GdVy += hold ? -4 : 3;
		if (GdVy < -16) GdVy = -16;
		if (GdVy > 16)  GdVy = 16;
		GdPy += GdVy;
		if ((GdPy >> 2) < 18) { GdPy = (int16_t)(18 << 2); GdVy = 0; }
		if ((GdPy >> 2) > GD_GROUND) { GdPy = (int16_t)(GD_GROUND << 2); GdVy = 0; }
		GdOnGnd = 0;
	}
	else
	{
		if (hold && GdOnGnd)
		{
			GdVy = -26;
			GdOnGnd = 0;
		}
		GdPy += GdVy;
		GdVy += 4;
		if (GdVy > 24) GdVy = 24;
		GdOnGnd = 0;
	}

	py = (int16_t)(GdPy >> 2);
	if (py >= GD_GROUND)
	{
		GdPy = (int16_t)(GD_GROUND << 2);
		GdVy = 0;
		GdOnGnd = 1;
		py = GD_GROUND;
	}

	/* 检测角色所在赛道格 */
	idx = (int16_t)(worldX / 12);
	if (idx >= 0 && idx < GD_LEN)
	{
		ch = GdTrack[idx];
		if (ch == 'S') GdShip = 1;
		else if (ch == 'C') GdShip = 0;
		else if (ch == 'P' && py >= GD_GROUND - 4)
		{
			GdVy = -32;
			GdOnGnd = 0;
		}
		else if (ch == '^')
		{
			int16_t locX = (int16_t)(worldX % 12);
			if (locX >= 3 && locX <= 9 && py > GD_GROUND - 8)
			{
				GdState = GD_OVER;
			}
		}
		else if (ch == '#')
		{
			int16_t top = (int16_t)(GD_GROUND - 11);
			if (prevPy <= top + 2 && py >= top && GdVy >= 0)
			{
				GdPy = (int16_t)(top << 2);
				GdVy = 0;
				GdOnGnd = 1;
			}
			else if (py > top + 2)
			{
				GdState = GD_OVER;
			}
		}
		else if (ch == 'H')
		{
			/* 飞船段高空障碍柱 */
			if (py - 8 < 32)
			{
				GdState = GD_OVER;
			}
		}
	}
}

static void Render_CubeDash(void)
{
	int16_t startIdx, i, sx, py, pct;
	char ch;

	OLED_ClearBuf();

	/* 顶部进度条与尝试次数 */
	pct = (int16_t)(((int32_t)(GdCamX + 24) * 100) / (GD_LEN * 12));
	if (pct > 100) pct = 100;
	OLED_DrawString5x7(2, 1, "CD", 1);
	OLED_DrawRect(18, 2, 54, 6, 1);
	OLED_FillRect(20, 4, (int16_t)(pct / 2), 2, 1);
	OLED_DrawString5x7(76, 1, "ATT:", 1);
	OLED_DrawNum5x7(100, 1, GdAtt, 3, 1);
	OLED_DrawHLine(0, 127, 10, 1);

	/* 地面 */
	OLED_DrawHLine(0, 127, GD_GROUND, 1);
	for (i = 0; i < 8; i++)
	{
		int16_t gx = (int16_t)(((i * 16) - (GdCamX & 15)) & 127);
		OLED_DrawPixel(gx, GD_GROUND + 3, 1);
	}

	/* 赛道障碍渲染 */
	startIdx = (int16_t)(GdCamX / 12);
	for (i = startIdx; i < startIdx + 12 && i < GD_LEN; i++)
	{
		ch = GdTrack[i];
		if (ch == '.') continue;
		sx = (int16_t)(i * 12 - GdCamX);

		if (ch == '^')
		{
			/* 三角尖刺 */
			OLED_DrawHLine(sx + 1, sx + 10, GD_GROUND - 1, 1);
			OLED_DrawHLine(sx + 2, sx + 9, GD_GROUND - 3, 1);
			OLED_DrawHLine(sx + 3, sx + 8, GD_GROUND - 5, 1);
			OLED_DrawHLine(sx + 4, sx + 7, GD_GROUND - 7, 1);
			OLED_DrawPixel(sx + 5, GD_GROUND - 9, 1);
			OLED_DrawPixel(sx + 6, GD_GROUND - 9, 1);
		}
		else if (ch == '#')
		{
			OLED_FillRect(sx, GD_GROUND - 11, 12, 11, 1);
			OLED_DrawRect(sx + 2, GD_GROUND - 9, 8, 7, 0);
		}
		else if (ch == 'P')
		{
			OLED_FillRect(sx + 2, GD_GROUND - 3, 8, 3, 1);
			OLED_DrawHLine(sx + 4, sx + 7, GD_GROUND - 5, 1);
		}
		else if (ch == 'S' || ch == 'C')
		{
			/* 传送门 */
			OLED_DrawRect(sx + 3, 16, 6, 36, 1);
			OLED_DrawVLine(sx + 5, 18, 50, (GdTick & 2) ? 1 : 0);
		}
		else if (ch == 'H')
		{
			OLED_FillRect(sx + 1, 11, 10, 21, 1);
			OLED_DrawRect(sx + 3, 13, 6, 17, 0);
		}
	}

	/* 玩家几何方块 / 飞船 */
	py = (int16_t)(GdPy >> 2);
	if (GdShip)
	{
		OLED_FillRect(18, py - 5, 11, 4, 1);
		OLED_DrawRect(21, py - 8, 5, 3, 1);
		OLED_DrawPixel(29, py - 3, 1);
	}
	else
	{
		OLED_DrawRect(20, py - 8, 8, 8, 1);
		if (GdOnGnd)
		{
			OLED_DrawPixel(22, py - 6, 1);
			OLED_DrawPixel(25, py - 6, 1);
			OLED_DrawHLine(22, 25, py - 3, 1);
		}
		else
		{
			/* 空中旋转效果 */
			OLED_DrawRect(22, py - 6, 4, 4, 1);
		}
	}

	if (GdState != GD_PLAY)
	{
		OLED_FillRect(16, 18, 96, 30, 0);
		OLED_DrawRect(16, 18, 96, 30, 1);
		OLED_DrawString5x7(22, 22, (GdState == GD_WIN) ? "100% COMPLETE!" : "CRASHED!", 1);
		OLED_DrawString5x7(20, 35, "UP/A:Retry", 1);
	}

	ExitHold_DrawBar();
	OLED_Update();
}

uint8_t CubeDash_Loop(void)
{
	uint8_t key;

	key = Key_GetMask();
	if (ExitHold_Update(key))
	{
		return 1;
	}

	GdTick++;
	if (GdState == GD_PLAY)
	{
		StepCubeDash(key);
	}
	else if ((key & (KEY_A | KEY_B | KEY_UP)) && !(GdPrevKey & (KEY_A | KEY_B | KEY_UP)))
	{
		if (GdState == GD_OVER && GdAtt < 999) GdAtt++;
		else if (GdState == GD_WIN) GdAtt = 1;
		StartRun();
	}

	GdPrevKey = key;
	Render_CubeDash();
	Delay_ms(24);
	return 0;
}
