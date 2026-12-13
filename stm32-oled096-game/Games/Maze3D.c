#include "Maze3D.h"
#include "OLED.h"
#include "ADKey.h"
#include "Encoder.h"
#include "Delay.h"
#include "GameMenu.h"

/* ================= 常量与地图配置 ================= */
#define FP_SHIFT		8
#define MAZE_W			12
#define MAZE_H			12
#define MAZE_LEVELS		3

#define MZ_PLAY			0
#define MZ_WIN			1

/* 256 步正弦查找表 (放大 256 倍) */
static const int16_t MazeSin[256] = {
	   0,   6,  13,  19,  25,  31,  38,  44,  50,  56,  62,  68,  74,  80,  86,  92,
	  98, 104, 109, 115, 121, 126, 132, 137, 142, 147, 152, 157, 162, 167, 172, 177,
	 181, 185, 190, 194, 198, 202, 206, 209, 213, 216, 220, 223, 226, 229, 231, 234,
	 237, 239, 241, 243, 245, 247, 248, 250, 251, 252, 253, 254, 255, 255, 256, 256,
	 256, 256, 256, 255, 255, 254, 253, 252, 251, 250, 248, 247, 245, 243, 241, 239,
	 237, 234, 231, 229, 226, 223, 220, 216, 213, 209, 206, 202, 198, 194, 190, 185,
	 181, 177, 172, 167, 162, 157, 152, 147, 142, 137, 132, 126, 121, 115, 109, 104,
	  98,  92,  86,  80,  74,  68,  62,  56,  50,  44,  38,  31,  25,  19,  13,   6,
	   0,  -6, -13, -19, -25, -31, -38, -44, -50, -56, -62, -68, -74, -80, -86, -92,
	 -98,-104,-109,-115,-121,-126,-132,-137,-142,-147,-152,-157,-162,-167,-172,-177,
	-181,-185,-190,-194,-198,-202,-206,-209,-213,-216,-220,-223,-226,-229,-231,-234,
	-237,-239,-241,-243,-245,-247,-248,-250,-251,-252,-253,-254,-255,-255,-256,-256,
	-256,-256,-256,-255,-255,-254,-253,-252,-251,-250,-248,-247,-245,-243,-241,-239,
	-237,-234,-231,-229,-226,-223,-220,-216,-213,-209,-206,-202,-198,-194,-190,-185,
	-181,-177,-172,-167,-162,-157,-152,-147,-142,-137,-132,-126,-121,-115,-109,-104,
	 -98, -92, -86, -80, -74, -68, -62, -56, -50, -44, -38, -31, -25, -19, -13,  -6
};

/*
 * 3 关 12x12 迷宫地图
 * 0 = 通路, 1 = 墙壁, 2 = 出口大门 (需要钥匙才能开启)
 */
static const uint8_t MazeMaps[MAZE_LEVELS][MAZE_H][MAZE_W] = {
	/* Level 1: 起点(1,1), 钥匙(10,1), 出口大门(10,11) */
	{
		{1,1,1,1,1,1,1,1,1,1,1,1},
		{1,0,0,0,1,0,0,0,0,0,0,1},
		{1,0,1,0,1,0,1,1,1,1,0,1},
		{1,0,1,0,0,0,0,0,0,1,0,1},
		{1,0,1,1,1,1,1,1,0,1,0,1},
		{1,0,0,0,0,0,0,1,0,0,0,1},
		{1,1,1,1,0,1,0,1,1,1,0,1},
		{1,0,0,0,0,1,0,0,0,1,0,1},
		{1,0,1,1,1,1,1,1,0,1,0,1},
		{1,0,0,0,0,0,0,0,0,1,0,1},
		{1,1,1,1,1,1,1,1,0,0,0,1},
		{1,1,1,1,1,1,1,1,1,1,2,1}
	},
	/* Level 2: 起点(1,1), 钥匙(1,10), 出口大门(11,5) */
	{
		{1,1,1,1,1,1,1,1,1,1,1,1},
		{1,0,0,0,0,0,1,0,0,0,0,1},
		{1,1,1,1,1,0,1,0,1,1,0,1},
		{1,0,0,0,1,0,0,0,1,0,0,1},
		{1,0,1,0,1,1,1,0,1,0,1,1},
		{1,0,1,0,0,0,1,0,0,0,0,2},
		{1,0,1,1,1,0,1,1,1,1,0,1},
		{1,0,0,0,1,0,0,0,0,1,0,1},
		{1,1,1,0,1,1,1,1,0,1,0,1},
		{1,0,0,0,0,0,0,1,0,0,0,1},
		{1,0,1,1,1,1,0,0,0,1,0,1},
		{1,1,1,1,1,1,1,1,1,1,1,1}
	},
	/* Level 3: 起点(1,1), 钥匙(5,5), 出口大门(10,11) */
	{
		{1,1,1,1,1,1,1,1,1,1,1,1},
		{1,0,0,0,1,0,0,0,0,0,0,1},
		{1,0,1,0,1,0,1,1,1,1,0,1},
		{1,0,1,0,0,0,1,0,0,1,0,1},
		{1,0,1,1,1,0,1,0,1,1,0,1},
		{1,0,0,0,1,0,0,0,0,0,0,1},
		{1,1,1,0,1,1,1,1,1,1,0,1},
		{1,0,0,0,0,0,0,0,0,1,0,1},
		{1,0,1,1,1,1,1,1,0,1,0,1},
		{1,0,1,0,0,0,0,1,0,0,0,1},
		{1,0,0,0,1,1,0,0,0,1,0,1},
		{1,1,1,1,1,1,1,1,1,1,2,1}
	}
};

/* 每关钥匙所在的网格坐标 (x, y) */
static const uint8_t KeyTilePos[MAZE_LEVELS][2] = {
	{10, 1},
	{1, 10},
	{5, 5}
};

/* 8x8 钥匙像素点阵 */
static const uint8_t SpriteKey[8] = {
	0x18,	/* ...##... */
	0x24,	/* ..#..#.. */
	0x24,	/* ..#..#.. */
	0x18,	/* ...##... */
	0x08,	/* ....#... */
	0x0E,	/* ....###. */
	0x08,	/* ....#... */
	0x0E	/* ....###. */
};

/* ================= 游戏状态 ================= */
static uint8_t MzState;
static uint8_t CurLevel;
static int16_t Px;
static int16_t Py;
static uint8_t PAngle;

static int16_t KeyX;
static int16_t KeyY;
static uint8_t HasKey;
static uint8_t ShowMinimap;
static uint8_t PrevKey5;
static int32_t MzLastEnc;

static uint16_t FrameTick;
static uint16_t TotalSecs;
static uint16_t LastSecCnt;

static const char *MzBanner;
static uint8_t MzBannerTimer;

static uint16_t MzZBuf[64];

/* ================= 辅助函数 ================= */
static int16_t MSin(uint8_t a)
{
	return MazeSin[a];
}

static int16_t MCos(uint8_t a)
{
	return MazeSin[(uint8_t)(a + 64)];
}

static int32_t MAbs(int32_t v)
{
	return (v < 0) ? -v : v;
}

static uint8_t GetTile(int16_t x, int16_t y)
{
	int16_t mx = x >> FP_SHIFT;
	int16_t my = y >> FP_SHIFT;
	if (mx < 0 || mx >= MAZE_W || my < 0 || my >= MAZE_H)
	{
		return 1;
	}
	return MazeMaps[CurLevel][my][mx];
}

static void SetBanner(const char *msg, uint8_t frames)
{
	MzBanner = msg;
	MzBannerTimer = frames;
}

static void LoadLevel(uint8_t lv)
{
	CurLevel = lv;
	Px = (1 << FP_SHIFT) + 128;
	Py = (1 << FP_SHIFT) + 128;
	PAngle = 0;

	KeyX = ((int16_t)KeyTilePos[lv][0] << FP_SHIFT) + 128;
	KeyY = ((int16_t)KeyTilePos[lv][1] << FP_SHIFT) + 128;
	HasKey = 0;

	if (lv == 0) SetBanner("Lv1: Find the Key!", 45);
	else if (lv == 1) SetBanner("Lv2: Find the Key!", 45);
	else SetBanner("Lv3: Final Maze!", 45);
}

void Maze3D_Init(void)
{
	MzState = MZ_PLAY;
	ShowMinimap = 0;
	PrevKey5 = 0;
	MzLastEnc = Encoder_GetCount();
	(void)Encoder_CheckButtonClick();
	FrameTick = 0;
	TotalSecs = 0;
	LastSecCnt = TIM2->CNT;
	LoadLevel(0);
}

/* ================= 3D 渲染 ================= */
static void Maze_Render3D(void)
{
	uint8_t col;
	uint8_t rayAngle;
	int16_t rayDirX, rayDirY;
	int16_t mapX, mapY;
	int32_t deltaDistX, deltaDistY;
	int32_t sideDistX, sideDistY;
	int8_t stepX, stepY;
	uint8_t hitTile, side, steps;
	int32_t rawDist, perpDist;
	int16_t wallH, yTop, yBot;
	uint8_t shade;
	int16_t sx, y;

	/* 地板点阵 */
	for (y = 35; y < 64; y += 3)
	{
		for (sx = (y & 3); sx < 128; sx += 8)
		{
			OLED_DrawPixel(sx, y, 1);
		}
	}

	for (col = 0; col < 64; col++)
	{
		rayAngle = (uint8_t)(PAngle - 21 + ((uint16_t)col * 42) / 64);
		rayDirX = MCos(rayAngle);
		rayDirY = MSin(rayAngle);

		mapX = Px >> FP_SHIFT;
		mapY = Py >> FP_SHIFT;

		deltaDistX = (rayDirX == 0) ? 30000 : MAbs((int32_t)65536 / rayDirX);
		deltaDistY = (rayDirY == 0) ? 30000 : MAbs((int32_t)65536 / rayDirY);

		if (rayDirX < 0)
		{
			stepX = -1;
			sideDistX = ((int32_t)(Px & 0xFF) * deltaDistX) >> FP_SHIFT;
		}
		else
		{
			stepX = 1;
			sideDistX = ((int32_t)(256 - (Px & 0xFF)) * deltaDistX) >> FP_SHIFT;
		}

		if (rayDirY < 0)
		{
			stepY = -1;
			sideDistY = ((int32_t)(Py & 0xFF) * deltaDistY) >> FP_SHIFT;
		}
		else
		{
			stepY = 1;
			sideDistY = ((int32_t)(256 - (Py & 0xFF)) * deltaDistY) >> FP_SHIFT;
		}

		hitTile = 0;
		side = 0;
		steps = 0;
		while (hitTile == 0 && steps < 18)
		{
			if (sideDistX < sideDistY)
			{
				sideDistX += deltaDistX;
				mapX += stepX;
				side = 0;
			}
			else
			{
				sideDistY += deltaDistY;
				mapY += stepY;
				side = 1;
			}
			if (mapX < 0 || mapX >= MAZE_W || mapY < 0 || mapY >= MAZE_H)
			{
				hitTile = 1;
			}
			else
			{
				hitTile = MazeMaps[CurLevel][mapY][mapX];
			}
			steps++;
		}

		rawDist = (side == 0) ? (sideDistX - deltaDistX) : (sideDistY - deltaDistY);
		if (rawDist < 32) rawDist = 32;

		perpDist = (rawDist * MCos((uint8_t)(rayAngle - PAngle))) >> FP_SHIFT;
		if (perpDist < 32) perpDist = 32;
		if (perpDist > 4000) perpDist = 4000;

		MzZBuf[col] = (uint16_t)perpDist;

		wallH = (int16_t)((256L * 54L) / perpDist);
		if (wallH > 64) wallH = 64;
		yTop = 32 - (wallH >> 1);
		yBot = 32 + (wallH >> 1);
		sx = (int16_t)col * 2;

		if (hitTile == 2)
		{
			/* 出口大门: 竖条铁栅栏纹理，一眼区分普通墙 */
			if (col & 1)
			{
				OLED_DrawVLine(sx, yTop, yBot, 1);
				OLED_DrawVLine(sx + 1, yTop, yBot, 0);
			}
			else
			{
				OLED_DrawPixel(sx, yTop, 1);
				OLED_DrawPixel(sx, yBot, 1);
				OLED_DrawPixel(sx, 32, 1);
			}
		}
		else
		{
			if (perpDist < 340) shade = side ? 1 : 0;
			else if (perpDist < 720) shade = side ? 2 : 1;
			else if (perpDist < 1200) shade = 2;
			else shade = 3;

			OLED_DrawVLinePattern(sx, yTop, yBot, shade);
			OLED_DrawVLinePattern(sx + 1, yTop, yBot, shade);
		}
	}
}

/* 绘制悬浮旋转感 3D 钥匙 */
static void Maze_RenderKeySprite(void)
{
	int32_t dx, dy, cosA, sinA, forward, right;
	int16_t screenX, size, half, x0, y0, px, py;
	int16_t bob;
	uint8_t tx, ty, zCol;

	if (HasKey) return;

	dx = KeyX - Px;
	dy = KeyY - Py;
	cosA = MCos(PAngle);
	sinA = MSin(PAngle);

	forward = (dx * cosA + dy * sinA) >> FP_SHIFT;
	right   = (-dx * sinA + dy * cosA) >> FP_SHIFT;

	if (forward < 48 || forward > 2400) return;

	screenX = (int16_t)(64 + (right * 96) / forward);
	size = (int16_t)((256L * 34L) / forward);
	if (size < 6) size = 6;
	if (size > 38) size = 38;

	bob = ((FrameTick >> 2) & 1) ? -2 : 2;
	half = size >> 1;
	x0 = screenX - half;
	y0 = 32 - half + bob;

	for (px = 0; px < size; px++)
	{
		int16_t sx = x0 + px;
		if (sx < 0 || sx >= 128) continue;
		zCol = (uint8_t)(sx >> 1);
		if ((uint16_t)forward >= MzZBuf[zCol]) continue;

		tx = (uint8_t)(((int32_t)px * 8) / size);
		for (py = 0; py < size; py++)
		{
			int16_t sy = y0 + py;
			if (sy < 9 || sy >= 64) continue;
			ty = (uint8_t)(((int32_t)py * 8) / size);
			if (SpriteKey[ty] & (0x80 >> tx))
			{
				OLED_DrawPixel(sx, sy, 1);
			}
		}
	}
}

/* ================= 小地图叠加层 ================= */
static void Maze_RenderMinimap(void)
{
	uint8_t mx, my;
	int16_t ox = 76;
	int16_t oy = 12;
	int16_t pxMap, pyMap, dirX, dirY;

	/* 黑底白框 (12*4 + 2 = 50x50) */
	OLED_FillRect(ox - 1, oy - 1, 50, 50, 0);
	OLED_DrawRect(ox - 1, oy - 1, 50, 50, 1);

	for (my = 0; my < MAZE_H; my++)
	{
		for (mx = 0; mx < MAZE_W; mx++)
		{
			uint8_t t = MazeMaps[CurLevel][my][mx];
			if (t == 1)
			{
				OLED_FillRect(ox + mx * 4, oy + my * 4, 4, 4, 1);
			}
			else if (t == 2)
			{
				/* 出口大门在地图上以闪烁空心框显示 */
				if ((FrameTick >> 2) & 1)
				{
					OLED_DrawRect(ox + mx * 4, oy + my * 4, 4, 4, 1);
				}
			}
		}
	}

	/* 钥匙位置 (未拾取时闪烁显示) */
	if (!HasKey && ((FrameTick >> 1) & 1))
	{
		OLED_FillRect(ox + (KeyX >> FP_SHIFT) * 4 + 1,
		              oy + (KeyY >> FP_SHIFT) * 4 + 1, 2, 2, 1);
	}

	/* 玩家位置 + 朝向指示点 */
	pxMap = ox + (int16_t)((Px * 4) >> FP_SHIFT);
	pyMap = oy + (int16_t)((Py * 4) >> FP_SHIFT);
	OLED_FillRect(pxMap - 1, pyMap - 1, 3, 3, 1);

	dirX = pxMap + (int16_t)((MCos(PAngle) * 4) >> FP_SHIFT);
	dirY = pyMap + (int16_t)((MSin(PAngle) * 4) >> FP_SHIFT);
	OLED_DrawPixel(dirX, dirY, 1);
}

/* ================= 顶部状态栏 ================= */
static void Maze_RenderHUD(void)
{
	char compass;

	OLED_FillRect(0, 0, 128, 9, 0);
	OLED_DrawHLine(0, 127, 8, 1);

	if (MzBannerTimer > 0 && MzBanner != 0)
	{
		OLED_DrawString5x7(2, 1, MzBanner, 1);
	}
	else
	{
		/* 关卡 */
		OLED_DrawString5x7(2, 1, "L", 1);
		OLED_DrawNum5x7(8, 1, CurLevel + 1, 1, 1);

		/* 钥匙状态 */
		OLED_DrawString5x7(20, 1, HasKey ? "KEY:OK" : "KEY:--", 1);

		/* 指南针方向 */
		if (PAngle < 32 || PAngle >= 224) compass = 'E';
		else if (PAngle < 96) compass = 'S';
		else if (PAngle < 160) compass = 'W';
		else compass = 'N';
		OLED_DrawChar5x7(64, 1, compass, 1);

		/* 用时(秒) + 小地图标识 */
		OLED_DrawString5x7(76, 1, "T:", 1);
		OLED_DrawNum5x7(88, 1, TotalSecs, 3, 1);
		if (ShowMinimap)
		{
			OLED_DrawString5x7(110, 1, "MAP", 1);
		}
	}
}

/* ================= 逻辑更新 ================= */
static void Maze_UpdatePlay(uint8_t key, int32_t encDelta, uint8_t swClick)
{
	int16_t nx, ny;
	int16_t step = 36;
	uint8_t tile;

	/* 更新秒表 (TIM2 为 2000Hz，2000 ticks = 1 秒) */
	if ((uint16_t)(TIM2->CNT - LastSecCnt) >= 2000)
	{
		LastSecCnt += 2000;
		if (TotalSecs < 999) TotalSecs++;
	}

	/* 旋转编码器实时丝滑转视角 (可边前进边拧旋钮转弯! 同时保留左右键兼容) */
	if (encDelta != 0)
	{
		PAngle = (uint8_t)((int32_t)PAngle + encDelta * 6);
	}
	if (key & KEY_LEFT)
	{
		PAngle -= 3;
	}
	if (key & KEY_RIGHT)
	{
		PAngle += 3;
	}

	/* 前进 / 后退 */
	if (key & (KEY_UP | KEY_DOWN))
	{
		if (key & KEY_DOWN) step = -step;
		nx = Px + (int16_t)((MCos(PAngle) * step) >> FP_SHIFT);
		ny = Py + (int16_t)((MSin(PAngle) * step) >> FP_SHIFT);

		/* 检测是否碰到出口大门 (tile == 2) */
		tile = GetTile(nx, ny);
		if (tile == 2)
		{
			if (HasKey)
			{
				if (CurLevel + 1 < MAZE_LEVELS)
				{
					LoadLevel(CurLevel + 1);
				}
				else
				{
					MzState = MZ_WIN;
				}
				return;
			}
			else
			{
				SetBanner("Locked! Need Key!", 25);
			}
		}
		else
		{
			if (GetTile(nx, Py) == 0) Px = nx;
			if (GetTile(Px, ny) == 0) Py = ny;
		}
	}

	/* A 键或编码器中键 SW 短按切换小地图开关 */
	if (((key & KEY_A) && PrevKey5 == 0) || swClick)
	{
		ShowMinimap = !ShowMinimap;
	}
	PrevKey5 = (key & KEY_A) ? 1 : 0;

	/* 自动拾取钥匙 */
	if (!HasKey && MAbs(Px - KeyX) < 160 && MAbs(Py - KeyY) < 160)
	{
		HasKey = 1;
		SetBanner("Got Key! Find Door", 35);
	}

	if (MzBannerTimer > 0) MzBannerTimer--;
	FrameTick++;
}

static void Maze_RenderWin(void)
{
	OLED_ClearBuf();
	OLED_DrawRect(0, 0, 128, 64, 1);
	OLED_DrawString5x7(16, 10, "MAZE ESCAPED!", 1);
	OLED_DrawString5x7(18, 24, "ALL 3 LVLS CLEAR", 1);
	OLED_DrawString5x7(24, 36, "TIME: ", 1);
	OLED_DrawNum5x7(60, 36, TotalSecs, 3, 1);
	OLED_DrawChar5x7(80, 36, 's', 1);
	OLED_DrawString5x7(14, 50, "A/SW:Re  1s:Menu", 1);
	ExitHold_DrawBar();
	OLED_Update();
}

/* ================= 对外主循环 (返回 1 退出到主页) ================= */
uint8_t Maze3D_Loop(void)
{
	uint8_t key;
	uint8_t swClick;
	int32_t encNow, encDelta;

	key = Key_GetMask();

	if (ExitHold_Update(key))
	{
		return 1;
	}

	swClick = Encoder_CheckButtonClick();
	encNow = Encoder_GetCount();
	encDelta = encNow - MzLastEnc;
	MzLastEnc = encNow;

	if (MzState == MZ_PLAY)
	{
		Maze_UpdatePlay(key, encDelta, swClick);

		OLED_ClearBuf();
		Maze_Render3D();
		Maze_RenderKeySprite();
		if (ShowMinimap)
		{
			Maze_RenderMinimap();
		}
		Maze_RenderHUD();
		ExitHold_DrawBar();
		OLED_Update();
	}
	else
	{
		Maze_RenderWin();
		if (((key & KEY_A) && PrevKey5 == 0) || swClick)
		{
			Delay_ms(200);
			Maze3D_Init();
		}
		PrevKey5 = (key & KEY_A) ? 1 : 0;
		Delay_ms(40);
	}

	return 0;
}
