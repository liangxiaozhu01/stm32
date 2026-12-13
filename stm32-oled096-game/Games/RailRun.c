#include "RailRun.h"
#include "OLED.h"
#include "ADKey.h"
#include "Delay.h"
#include "GameMenu.h"

#define SW_MAX_OBS	6
#define SW_PLAY		0
#define SW_OVER		1

/* 障碍类型: 1=列车(必须换道) 2=矮栏(可跳) 3=高牌(可滑铲) 4=金币 */
typedef struct {
	uint8_t active;
	uint8_t lane;	/* 0=左 1=中 2=右 */
	uint8_t type;
	int16_t z;		/* 距离: 60(远) -> 0(玩家位置) */
} SubObj_t;

static SubObj_t SwObjs[SW_MAX_OBS];
static uint8_t SwState;
static int8_t  SwLane;
static uint8_t SwJumpT;
static uint8_t SwDuckT;
static uint16_t SwScore;
static uint16_t SwCoins;
static uint16_t SwRng;
static uint8_t SwSpawnCd;
static uint8_t SwPrevKey;
static uint8_t SwTick;

static uint16_t SwRand(void)
{
	SwRng = (uint16_t)(SwRng * 25173U + 13849U);
	return SwRng;
}

void RailRun_Init(void)
{
	uint8_t i;
	SwRng = (uint16_t)(TIM2->CNT ^ 0x71E2);
	SwState = SW_PLAY;
	SwLane = 1;
	SwJumpT = 0;
	SwDuckT = 0;
	SwScore = 0;
	SwCoins = 0;
	SwSpawnCd = 15;
	SwPrevKey = 0;
	SwTick = 0;
	for (i = 0; i < SW_MAX_OBS; i++) SwObjs[i].active = 0;
}

static void SpawnSubObj(void)
{
	uint8_t i, r;
	for (i = 0; i < SW_MAX_OBS; i++)
	{
		if (!SwObjs[i].active)
		{
			SwObjs[i].active = 1;
			SwObjs[i].lane = (uint8_t)(SwRand() % 3);
			r = (uint8_t)(SwRand() % 10);
			if (r < 4)      SwObjs[i].type = 1;	/* 列车 */
			else if (r < 6) SwObjs[i].type = 2;	/* 矮栏 */
			else if (r < 8) SwObjs[i].type = 3;	/* 高牌 */
			else            SwObjs[i].type = 4;	/* 金币 */
			SwObjs[i].z = 60;
			return;
		}
	}
}

/* 3D 透视投影: lane(0..2), z(0..60) -> 屏幕坐标 */
static int16_t ProjX(uint8_t lane, int16_t z)
{
	int16_t spread = (int16_t)(34 - (z * 26) / 60);
	if (lane == 0) return (int16_t)(64 - spread);
	if (lane == 2) return (int16_t)(64 + spread);
	return 64;
}

static int16_t ProjY(int16_t z)
{
	return (int16_t)(58 - (z * 42) / 60);
}

static void Render_Subway(void)
{
	uint8_t i;
	int16_t x, y, w, h, py;

	OLED_ClearBuf();

	/* 顶部 HUD */
	OLED_DrawString5x7(2, 1, "RAILRUN", 1);
	OLED_DrawString5x7(44, 1, "S:", 1);
	OLED_DrawNum5x7(56, 1, SwScore, 4, 1);
	OLED_DrawString5x7(88, 1, "C:", 1);
	OLED_DrawNum5x7(100, 1, SwCoins, 3, 1);
	OLED_DrawHLine(0, 127, 10, 1);

	/* 3D 透视铁轨 (从地平线 y=14 向底边发散) */
	for (y = 14; y < 63; y += 3)
	{
		int16_t dy = (int16_t)(y - 14);
		int16_t outer = (int16_t)(12 + (dy * 46) / 48);
		int16_t inner = (int16_t)(4 + (dy * 15) / 48);
		OLED_DrawPixel(64 - outer, y, 1);
		OLED_DrawPixel(64 + outer, y, 1);
		OLED_DrawPixel(64 - inner, y, 1);
		OLED_DrawPixel(64 + inner, y, 1);
	}

	/* 绘制障碍与金币 (由远及近) */
	for (i = 0; i < SW_MAX_OBS; i++)
	{
		if (!SwObjs[i].active) continue;
		x = ProjX(SwObjs[i].lane, SwObjs[i].z);
		y = ProjY(SwObjs[i].z);
		w = (int16_t)(22 - (SwObjs[i].z * 16) / 60);
		if (w < 4) w = 4;

		if (SwObjs[i].type == 1)
		{
			/* 地铁列车: 高大实心车厢 + 车窗 */
			h = (int16_t)(w + 2);
			OLED_FillRect(x - (w >> 1), y - h, w, h, 1);
			if (w >= 10)
			{
				OLED_FillRect(x - (w >> 1) + 2, y - h + 2, w - 4, 4, 0);
			}
		}
		else if (SwObjs[i].type == 2)
		{
			/* 矮栏杆: 跳跃可过 */
			h = (int16_t)(w / 3 + 2);
			OLED_DrawRect(x - (w >> 1), y - h, w, h, 1);
			OLED_DrawHLine(x - (w >> 1), x + (w >> 1), y - (h >> 1), 1);
		}
		else if (SwObjs[i].type == 3)
		{
			/* 高空限高牌: 滑铲可过 */
			h = (int16_t)(w / 2 + 4);
			OLED_FillRect(x - (w >> 1), y - h - 4, w, 4, 1);
			OLED_DrawVLine(x - (w >> 1), y - h, y, 1);
			OLED_DrawVLine(x + (w >> 1), y - h, y, 1);
		}
		else
		{
			/* 金币 */
			int16_t r = (w > 10) ? 3 : 2;
			OLED_DrawRect(x - r, y - r * 2, r * 2, r * 2, 1);
		}
	}

	/* 玩家角色 */
	x = ProjX((uint8_t)SwLane, 4);
	py = 56;
	if (SwJumpT > 0) py -= 11;

	if (SwDuckT > 0)
	{
		/* 翻滚滑铲姿态 */
		OLED_FillRect(x - 5, py - 4, 10, 5, 1);
		OLED_DrawPixel(x, py - 2, 0);
	}
	else
	{
		/* 奔跑姿态 */
		OLED_FillRect(x - 2, py - 12, 5, 4, 1);
		OLED_FillRect(x - 3, py - 8, 7, 5, 1);
		if (SwTick & 2)
		{
			OLED_DrawVLine(x - 2, py - 3, py, 1);
			OLED_DrawVLine(x + 2, py - 3, py - 1, 1);
		}
		else
		{
			OLED_DrawVLine(x - 2, py - 3, py - 1, 1);
			OLED_DrawVLine(x + 2, py - 3, py, 1);
		}
	}

	if (SwState == SW_OVER)
	{
		OLED_FillRect(18, 16, 92, 32, 0);
		OLED_DrawRect(18, 16, 92, 32, 1);
		OLED_DrawString5x7(36, 20, "CRASHED!", 1);
		OLED_DrawString5x7(24, 30, "SCORE:", 1);
		OLED_DrawNum5x7(64, 30, SwScore, 4, 1);
		OLED_DrawString5x7(22, 39, "A:Re   1s:Ex", 1);
	}

	ExitHold_DrawBar();
	OLED_Update();
}

uint8_t RailRun_Loop(void)
{
	uint8_t key, i;
	int16_t spd;

	key = Key_GetMask();
	if (ExitHold_Update(key))
	{
		return 1;
	}

	SwTick++;
	if (SwState == SW_PLAY)
	{
		uint8_t rising = (uint8_t)(key & ~SwPrevKey);
		if ((rising & KEY_LEFT) && SwLane > 0) SwLane--;
		if ((rising & KEY_RIGHT) && SwLane < 2) SwLane++;
		if ((rising & (KEY_UP | KEY_B)) && SwJumpT == 0) { SwJumpT = 13; SwDuckT = 0; }
		if ((rising & KEY_DOWN) && SwDuckT == 0) { SwDuckT = 13; SwJumpT = 0; }

		if (SwJumpT > 0) SwJumpT--;
		if (SwDuckT > 0) SwDuckT--;

		if (SwScore < 9999) SwScore++;
		spd = (int16_t)(2 + (SwScore / 300));
		if (spd > 5) spd = 5;

		if (SwSpawnCd > 0) SwSpawnCd--;
		else
		{
			SpawnSubObj();
			SwSpawnCd = (uint8_t)(16 - spd * 2);
			if (SwSpawnCd < 7) SwSpawnCd = 7;
		}

		for (i = 0; i < SW_MAX_OBS; i++)
		{
			if (!SwObjs[i].active) continue;
			SwObjs[i].z -= spd;
			if (SwObjs[i].z <= 6 && SwObjs[i].z >= 0 && SwObjs[i].lane == (uint8_t)SwLane)
			{
				if (SwObjs[i].type == 4)
				{
					if (SwCoins < 999) SwCoins++;
					if (SwScore < 9980) SwScore += 10;
					SwObjs[i].active = 0;
				}
				else if (SwObjs[i].type == 1)
				{
					SwState = SW_OVER;
				}
				else if (SwObjs[i].type == 2 && SwJumpT == 0)
				{
					SwState = SW_OVER;
				}
				else if (SwObjs[i].type == 3 && SwDuckT == 0)
				{
					SwState = SW_OVER;
				}
			}
			if (SwObjs[i].z < -4)
			{
				SwObjs[i].active = 0;
			}
		}
	}
	else
	{
		if ((key & KEY_A) && !(SwPrevKey & KEY_A))
		{
			Delay_ms(150);
			RailRun_Init();
		}
	}

	SwPrevKey = key;
	Render_Subway();
	Delay_ms(30);
	return 0;
}
