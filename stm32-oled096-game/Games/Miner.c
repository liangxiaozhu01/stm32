#include "Miner.h"
#include "OLED.h"
#include "ADKey.h"
#include "Delay.h"
#include "GameMenu.h"

/* ================= 常量配置 ================= */
#define GM_PLAY			0
#define GM_CLEAR		1
#define GM_OVER			2

#define HOOK_SWING		0
#define HOOK_EXTEND		1
#define HOOK_RETRACT	2

#define OBJ_GOLD_BIG	1
#define OBJ_GOLD_SML	2
#define OBJ_DIAMOND		3
#define OBJ_ROCK		4
#define OBJ_BAG			5

#define MAX_OBJS		12
#define ANCHOR_X		64
#define ANCHOR_Y		14

/* 角度查找表: idx 0..28 对应 -70° .. +70° (步进 5°), sin/cos 放大 256 倍 */
static const int16_t GmSin[29] = {
	-241,-232,-222,-210,-196,-181,-165,-147,-128,-108, -88, -66, -44, -22,
	   0,
	  22,  44,  66,  88, 108, 128, 147, 165, 181, 196, 210, 222, 232, 241
};

static const int16_t GmCos[29] = {
	  88, 108, 128, 147, 165, 181, 196, 210, 222, 232, 241, 247, 252, 255,
	 256,
	 255, 252, 247, 241, 232, 222, 210, 196, 181, 165, 147, 128, 108,  88
};

typedef struct {
	int16_t x;
	int16_t y;
	uint8_t r;
	uint8_t type;
	uint8_t weight;		/* 回收速度分母: 越小越快 */
	uint16_t value;
	uint8_t active;
} MineObj_t;

/* ================= 游戏状态 ================= */
static uint8_t GmState;
static uint8_t GmLevel;
static uint16_t Money;
static uint16_t GoalMoney;
static uint8_t TimeLeft;
static uint8_t Dynamite;
static uint16_t LastSecCnt;

static uint8_t HookState;
static int8_t  AngleIdx;	/* 0..28, 14为垂直向下 */
static int8_t  AngleDir;
static int16_t HookLen;
static int8_t  CaughtIdx;
static uint8_t SwingTick;
static uint8_t RetractTick;
static uint8_t ClearTimer;
static uint8_t BombFxTimer;
static uint8_t PrevKey;
static uint16_t GmRng;

static MineObj_t Objs[MAX_OBJS];

static uint16_t GmRand(void)
{
	GmRng = (uint16_t)(GmRng * 25173U + 13849U);
	return GmRng;
}

static int16_t GmAbs(int16_t v)
{
	return (v < 0) ? -v : v;
}

/* Bresenham 直线绘制 (用于绳索) */
static void GmDrawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1)
{
	int16_t dx = GmAbs(x1 - x0);
	int16_t dy = -GmAbs(y1 - y0);
	int16_t sx = (x0 < x1) ? 1 : -1;
	int16_t sy = (y0 < y1) ? 1 : -1;
	int16_t err = dx + dy;
	int16_t e2;

	while (1)
	{
		OLED_DrawPixel(x0, y0, 1);
		if (x0 == x1 && y0 == y1) break;
		e2 = err * 2;
		if (e2 >= dy) { err += dy; x0 += sx; }
		if (e2 <= dx) { err += dx; y0 += sy; }
	}
}

static void GenerateLevel(uint8_t lv)
{
	uint8_t i, j, tries, ok;
	uint8_t r;

	GmLevel = lv;
	GoalMoney = (uint16_t)(Money + 450 + lv * 200);
	TimeLeft = 45;
	Dynamite = 2;
	LastSecCnt = TIM2->CNT;

	HookState = HOOK_SWING;
	AngleIdx = 14;
	AngleDir = 1;
	HookLen = 8;
	CaughtIdx = -1;
	SwingTick = 0;
	RetractTick = 0;
	BombFxTimer = 0;
	GmState = GM_PLAY;

	for (i = 0; i < MAX_OBJS; i++)
	{
		Objs[i].active = 0;
		/* 分配宝物类型 */
		if (i < 2)
		{
			Objs[i].type = OBJ_GOLD_BIG;
			Objs[i].r = 5;
			Objs[i].weight = 3;
			Objs[i].value = 250;
		}
		else if (i < 5)
		{
			Objs[i].type = OBJ_GOLD_SML;
			Objs[i].r = 3;
			Objs[i].weight = 2;
			Objs[i].value = 100;
		}
		else if (i < 7)
		{
			Objs[i].type = OBJ_DIAMOND;
			Objs[i].r = 3;
			Objs[i].weight = 1;
			Objs[i].value = 350;
		}
		else if (i < 10)
		{
			Objs[i].type = OBJ_ROCK;
			Objs[i].r = 5;
			Objs[i].weight = 4;
			Objs[i].value = 20;
		}
		else
		{
			Objs[i].type = OBJ_BAG;
			Objs[i].r = 3;
			Objs[i].weight = 2;
			r = (uint8_t)(GmRand() % 4);
			Objs[i].value = (uint16_t)(80 + r * 80);
		}

		/* 随机摆放且尽量避免互相重叠 */
		for (tries = 0; tries < 20; tries++)
		{
			int16_t cx = (int16_t)(10 + (GmRand() % 108));
			int16_t cy = (int16_t)(26 + (GmRand() % 31));
			ok = 1;
			for (j = 0; j < i; j++)
			{
				if (!Objs[j].active) continue;
				if (GmAbs(cx - Objs[j].x) < (Objs[i].r + Objs[j].r + 4) &&
				    GmAbs(cy - Objs[j].y) < (Objs[i].r + Objs[j].r + 4))
				{
					ok = 0;
					break;
				}
			}
			if (ok)
			{
				Objs[i].x = cx;
				Objs[i].y = cy;
				Objs[i].active = 1;
				break;
			}
		}
	}
}

void Miner_Init(void)
{
	Money = 0;
	PrevKey = 0;
	GmRng = (uint16_t)(TIM2->CNT ^ 0x91E7);
	GenerateLevel(0);
}

/* ================= 逻辑更新 ================= */
static void GoldMiner_UpdatePlay(uint8_t key)
{
	int16_t hx, hy;
	uint8_t i;

	/* 1. 秒表倒计时 (TIM2 2000Hz) */
	if ((uint16_t)(TIM2->CNT - LastSecCnt) >= 2000)
	{
		LastSecCnt += 2000;
		if (TimeLeft > 0)
		{
			TimeLeft--;
		}
		else
		{
			if (Money >= GoalMoney)
			{
				GmState = GM_CLEAR;
				ClearTimer = 35;
			}
			else
			{
				GmState = GM_OVER;
			}
			return;
		}
	}

	/* 2. 抓钩状态机 */
	if (HookState == HOOK_SWING)
	{
		SwingTick++;
		if (SwingTick >= 2)
		{
			SwingTick = 0;
			AngleIdx += AngleDir;
			if (AngleIdx >= 28) { AngleIdx = 28; AngleDir = -1; }
			if (AngleIdx <= 0)  { AngleIdx = 0;  AngleDir = 1;  }
		}

		/* 按 SW3(下) 或 短按 SW5 发射抓钩 */
		if ((key == 3 || key == 5) && PrevKey != key)
		{
			HookState = HOOK_EXTEND;
			CaughtIdx = -1;
		}
	}
	else if (HookState == HOOK_EXTEND)
	{
		HookLen += 3;
		hx = ANCHOR_X + (int16_t)((HookLen * GmSin[AngleIdx]) >> 8);
		hy = ANCHOR_Y + (int16_t)((HookLen * GmCos[AngleIdx]) >> 8);

		/* 碰到边界则收回 */
		if (hx <= 2 || hx >= 125 || hy >= 61)
		{
			HookState = HOOK_RETRACT;
		}
		else
		{
			/* 检测抓到宝物 */
			for (i = 0; i < MAX_OBJS; i++)
			{
				if (!Objs[i].active) continue;
				if (GmAbs(hx - Objs[i].x) <= (Objs[i].r + 2) &&
				    GmAbs(hy - Objs[i].y) <= (Objs[i].r + 2))
				{
					CaughtIdx = (int8_t)i;
					HookState = HOOK_RETRACT;
					break;
				}
			}
		}
	}
	else if (HookState == HOOK_RETRACT)
	{
		/* 抓到重物时按 SW2(上) 扔炸药炸毁，快速收钩 */
		if (CaughtIdx >= 0 && key == 2 && PrevKey != 2 && Dynamite > 0)
		{
			Dynamite--;
			Objs[CaughtIdx].active = 0;
			CaughtIdx = -1;
			BombFxTimer = 5;
		}

		if (CaughtIdx < 0)
		{
			HookLen -= 4;
		}
		else
		{
			RetractTick++;
			if (RetractTick >= Objs[CaughtIdx].weight)
			{
				RetractTick = 0;
				HookLen -= 2;
			}
			/* 让被抓到的宝物跟随抓钩移动 */
			Objs[CaughtIdx].x = ANCHOR_X + (int16_t)((HookLen * GmSin[AngleIdx]) >> 8);
			Objs[CaughtIdx].y = ANCHOR_Y + (int16_t)((HookLen * GmCos[AngleIdx]) >> 8);
		}

		if (HookLen <= 8)
		{
			HookLen = 8;
			if (CaughtIdx >= 0)
			{
				Money += Objs[CaughtIdx].value;
				Objs[CaughtIdx].active = 0;
				CaughtIdx = -1;
			}
			HookState = HOOK_SWING;

			/* 提前达标且场上金块钻石已抓光时直接过关 */
			if (Money >= GoalMoney)
			{
				uint8_t leftGood = 0;
				for (i = 0; i < MAX_OBJS; i++)
				{
					if (Objs[i].active && Objs[i].type != OBJ_ROCK) leftGood++;
				}
				if (leftGood == 0)
				{
					GmState = GM_CLEAR;
					ClearTimer = 35;
				}
			}
		}
	}

	if (BombFxTimer > 0) BombFxTimer--;
	PrevKey = key;
}

/* ================= 图形绘制 ================= */
static void DrawMineObj(MineObj_t *o)
{
	int16_t x = o->x;
	int16_t y = o->y;

	if (o->type == OBJ_GOLD_BIG)
	{
		OLED_FillRect(x - 5, y - 4, 11, 9, 1);
		OLED_DrawPixel(x - 5, y - 4, 0);
		OLED_DrawPixel(x + 5, y - 4, 0);
		OLED_DrawPixel(x - 2, y - 1, 0);
		OLED_DrawPixel(x - 1, y - 1, 0);
	}
	else if (o->type == OBJ_GOLD_SML)
	{
		OLED_FillRect(x - 3, y - 2, 7, 5, 1);
		OLED_DrawPixel(x - 1, y - 1, 0);
	}
	else if (o->type == OBJ_DIAMOND)
	{
		/* 菱形钻石 */
		OLED_DrawPixel(x, y - 3, 1);
		OLED_DrawHLine(x - 1, x + 1, y - 2, 1);
		OLED_DrawHLine(x - 2, x + 2, y - 1, 1);
		OLED_DrawHLine(x - 1, x + 1, y, 1);
		OLED_DrawPixel(x, y + 1, 1);
	}
	else if (o->type == OBJ_ROCK)
	{
		/* 空心粗线大石头 */
		OLED_DrawRect(x - 4, y - 4, 9, 8, 1);
		OLED_DrawHLine(x - 2, x + 2, y - 1, 1);
		OLED_DrawVLine(x, y - 2, y + 2, 1);
	}
	else
	{
		/* 幸运袋 '?' */
		OLED_DrawRect(x - 3, y - 3, 7, 7, 1);
		OLED_DrawPixel(x, y - 1, 1);
		OLED_DrawPixel(x + 1, y - 1, 1);
		OLED_DrawPixel(x, y + 1, 1);
	}
}

static void GoldMiner_RenderPlay(void)
{
	uint8_t i;
	int16_t hx, hy;

	OLED_ClearBuf();

	/* 顶部状态栏 */
	OLED_DrawString5x7(1, 1, "$", 1);
	OLED_DrawNum5x7(7, 1, Money, 4, 1);
	OLED_DrawChar5x7(31, 1, '/', 1);
	OLED_DrawNum5x7(37, 1, GoalMoney, 4, 1);

	OLED_DrawString5x7(66, 1, "T:", 1);
	OLED_DrawNum5x7(78, 1, TimeLeft, 2, 1);

	OLED_DrawString5x7(94, 1, "B:", 1);
	OLED_DrawNum5x7(106, 1, Dynamite, 1, 1);
	OLED_DrawString5x7(115, 1, "L", 1);
	OLED_DrawNum5x7(121, 1, GmLevel + 1, 1, 1);

	/* 地面线与矿工绞盘 */
	OLED_DrawHLine(0, 127, 14, 1);
	OLED_FillRect(ANCHOR_X - 4, 10, 9, 4, 1);
	OLED_DrawRect(ANCHOR_X - 2, 9, 5, 2, 1);

	/* 地下宝物 */
	for (i = 0; i < MAX_OBJS; i++)
	{
		if (!Objs[i].active) continue;
		DrawMineObj(&Objs[i]);
	}

	/* 绳索与抓钩 */
	hx = ANCHOR_X + (int16_t)((HookLen * GmSin[AngleIdx]) >> 8);
	hy = ANCHOR_Y + (int16_t)((HookLen * GmCos[AngleIdx]) >> 8);
	GmDrawLine(ANCHOR_X, ANCHOR_Y, hx, hy);

	/* 钩爪 */
	OLED_DrawPixel(hx - 2, hy, 1);
	OLED_DrawPixel(hx + 2, hy, 1);
	OLED_DrawPixel(hx - 2, hy + 1, 1);
	OLED_DrawPixel(hx + 2, hy + 1, 1);
	OLED_DrawHLine(hx - 1, hx + 1, hy - 1, 1);

	/* 炸药爆炸特效 */
	if (BombFxTimer > 0)
	{
		OLED_DrawRect(hx - 5, hy - 5, 11, 11, 1);
		OLED_DrawRect(hx - 3, hy - 3, 7, 7, 1);
	}

	ExitHold_DrawBar();
	OLED_Update();
}

uint8_t Miner_Loop(void)
{
	uint8_t key;

	key = ADKey_ParseKey(ADKey_GetADC());
	if (ExitHold_Update(key))
	{
		return 1;
	}

	if (GmState == GM_PLAY)
	{
		GoldMiner_UpdatePlay(key);
		GoldMiner_RenderPlay();
		Delay_ms(22);
	}
	else if (GmState == GM_CLEAR)
	{
		OLED_ClearBuf();
		OLED_DrawRect(0, 0, 128, 64, 1);
		OLED_DrawString5x7(26, 16, "STAGE CLEAR!", 1);
		OLED_DrawString5x7(22, 32, "MONEY: $", 1);
		OLED_DrawNum5x7(70, 32, Money, 4, 1);
		OLED_DrawString5x7(26, 46, "NEXT LEVEL...", 1);
		ExitHold_DrawBar();
		OLED_Update();
		if (ClearTimer > 0) ClearTimer--;
		else GenerateLevel(GmLevel + 1);
		Delay_ms(30);
	}
	else
	{
		OLED_ClearBuf();
		OLED_DrawRect(0, 0, 128, 64, 1);
		OLED_DrawString5x7(34, 12, "TIME UP!", 1);
		OLED_DrawString5x7(20, 26, "MONEY: $", 1);
		OLED_DrawNum5x7(68, 26, Money, 4, 1);
		OLED_DrawString5x7(20, 37, "GOAL : $", 1);
		OLED_DrawNum5x7(68, 37, GoalMoney, 4, 1);
		OLED_DrawString5x7(10, 51, "A:Again 1s:Menu", 1);
		ExitHold_DrawBar();
		OLED_Update();

		if (key == 5 && PrevKey == 0)
		{
			Delay_ms(200);
			Miner_Init();
		}
		PrevKey = key;
		Delay_ms(40);
	}

	return 0;
}
