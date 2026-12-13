#include "Billiards.h"
#include "OLED.h"
#include "ADKey.h"
#include "Encoder.h"
#include "Delay.h"
#include "GameMenu.h"

#define BL_COUNT	7	/* 0=白球(母球), 1~6=目标球 */
#define BL_AIM		0
#define BL_CHARGE	1	/* 按住编码器 SW 蓄力拉杆 */
#define BL_MOVE		2
#define BL_WIN		3

#define TBL_L		4
#define TBL_R		123
#define TBL_T		14
#define TBL_B		61

/* 64 步高精度正弦表 (放大 64 倍, 5.625度/步, 适配旋转编码器精细瞄准!) */
static const int8_t BlSin64[64] = {
	  0,   6,  12,  19,  24,  30,  36,  41,
	 45,  49,  53,  56,  59,  61,  63,  64,
	 64,  64,  63,  61,  59,  56,  53,  49,
	 45,  41,  36,  30,  24,  19,  12,   6,
	  0,  -6, -12, -19, -24, -30, -36, -41,
	-45, -49, -53, -56, -59, -61, -63, -64,
	-64, -64, -63, -61, -59, -56, -53, -49,
	-45, -41, -36, -30, -24, -19, -12,  -6
};

typedef struct {
	int16_t x, y;	/* 坐标 x16 定点 */
	int16_t vx, vy;	/* 速度 x16 定点 */
	uint8_t alive;
} PoolBall_t;

static PoolBall_t BlBalls[BL_COUNT];
static uint8_t BlState;
static uint8_t BlAngle;		/* 0..63 高精度瞄准角 */
static uint8_t BlPower;		/* 1..5 */
static uint8_t BlChargeRaw;	/* 0..25 蓄力拉杆细粒度 */
static int8_t  BlChargeDir;	/* +1 / -1 来回蓄力 */
static uint8_t BlSwHoldTicks;
static uint8_t BlShots;
static uint8_t BlLeft;
static uint8_t BlPrevKey;
static uint8_t BlPrevSw;
static int32_t BlLastEnc;

static int8_t BlSin(uint8_t a) { return BlSin64[a & 63]; }
static int8_t BlCos(uint8_t a) { return BlSin64[(a + 16) & 63]; }

static void DrawLineClip(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint8_t col)
{
	int16_t dx = x1 - x0;
	int16_t dy = y1 - y0;
	int16_t sx = (dx >= 0) ? 1 : -1;
	int16_t sy = (dy >= 0) ? 1 : -1;
	int16_t err, e2;

	if (dx < 0) dx = -dx;
	if (dy < 0) dy = -dy;
	err = dx - dy;

	while (1)
	{
		if (x0 >= 0 && x0 < 128 && y0 >= 11 && y0 < 64)
		{
			OLED_DrawPixel(x0, y0, col);
		}
		if (x0 == x1 && y0 == y1) break;
		e2 = (int16_t)(err << 1);
		if (e2 > -dy) { err -= dy; x0 += sx; }
		if (e2 < dx)  { err += dx; y0 += sy; }
	}
}

static void ShootCueBall(uint8_t power)
{
	int16_t spd;
	if (power < 1) power = 1;
	if (power > 5) power = 5;
	spd = (int16_t)(power * 18 + 16);
	BlBalls[0].vx = (int16_t)((BlCos(BlAngle) * spd) / 64);
	BlBalls[0].vy = (int16_t)((BlSin(BlAngle) * spd) / 64);
	if (BlShots < 99) BlShots++;
	BlState = BL_MOVE;
}

void Billiards_Init(void)
{
	/* 0=母球, 1~6=三角形排列目标球 */
	static const int16_t initPos[BL_COUNT][2] = {
		{32, 37},
		{84, 37},
		{91, 33}, {91, 41},
		{98, 29}, {98, 37}, {98, 45}
	};
	uint8_t i;

	for (i = 0; i < BL_COUNT; i++)
	{
		BlBalls[i].x = (int16_t)(initPos[i][0] << 4);
		BlBalls[i].y = (int16_t)(initPos[i][1] << 4);
		BlBalls[i].vx = 0;
		BlBalls[i].vy = 0;
		BlBalls[i].alive = 1;
	}
	BlState = BL_AIM;
	BlAngle = 0;
	BlPower = 3;
	BlChargeRaw = 0;
	BlChargeDir = 1;
	BlSwHoldTicks = 0;
	BlShots = 0;
	BlLeft = 6;
	BlPrevKey = 0;
	BlPrevSw = Encoder_IsButtonPressed();
	BlLastEnc = Encoder_GetCount();
	(void)Encoder_CheckButtonClick();
}

static uint8_t InPocket(int16_t px, int16_t py)
{
	/* 6 个球袋: 四角 + 上下中袋 */
	if ((px <= TBL_L + 4 || px >= TBL_R - 4) && (py <= TBL_T + 4 || py >= TBL_B - 4))
	{
		return 1;
	}
	if (px >= 60 && px <= 67 && (py <= TBL_T + 3 || py >= TBL_B - 3))
	{
		return 1;
	}
	return 0;
}

static void StepPhysics(void)
{
	uint8_t i, j, moving = 0;
	int16_t px, py;

	for (i = 0; i < BL_COUNT; i++)
	{
		if (!BlBalls[i].alive) continue;
		BlBalls[i].x += BlBalls[i].vx;
		BlBalls[i].y += BlBalls[i].vy;

		/* 桌面摩擦衰减 */
		BlBalls[i].vx = (int16_t)((BlBalls[i].vx * 15) / 16);
		BlBalls[i].vy = (int16_t)((BlBalls[i].vy * 15) / 16);
		if (BlBalls[i].vx > -2 && BlBalls[i].vx < 2) BlBalls[i].vx = 0;
		if (BlBalls[i].vy > -2 && BlBalls[i].vy < 2) BlBalls[i].vy = 0;

		px = (int16_t)(BlBalls[i].x >> 4);
		py = (int16_t)(BlBalls[i].y >> 4);

		/* 进袋检测 */
		if (InPocket(px, py))
		{
			if (i == 0)
			{
				/* 母球落袋复位 */
				BlBalls[0].x = (int16_t)(32 << 4);
				BlBalls[0].y = (int16_t)(37 << 4);
				BlBalls[0].vx = 0;
				BlBalls[0].vy = 0;
			}
			else
			{
				BlBalls[i].alive = 0;
				BlBalls[i].vx = 0;
				BlBalls[i].vy = 0;
				if (BlLeft > 0) BlLeft--;
			}
			continue;
		}

		/* 库边反弹 */
		if (px < TBL_L + 2) { BlBalls[i].x = (int16_t)((TBL_L + 2) << 4); BlBalls[i].vx = -BlBalls[i].vx; }
		if (px > TBL_R - 2) { BlBalls[i].x = (int16_t)((TBL_R - 2) << 4); BlBalls[i].vx = -BlBalls[i].vx; }
		if (py < TBL_T + 2) { BlBalls[i].y = (int16_t)((TBL_T + 2) << 4); BlBalls[i].vy = -BlBalls[i].vy; }
		if (py > TBL_B - 2) { BlBalls[i].y = (int16_t)((TBL_B - 2) << 4); BlBalls[i].vy = -BlBalls[i].vy; }

		if (BlBalls[i].vx != 0 || BlBalls[i].vy != 0) moving = 1;
	}

	/* 球体弹性碰撞 */
	for (i = 0; i < BL_COUNT; i++)
	{
		if (!BlBalls[i].alive) continue;
		for (j = (uint8_t)(i + 1); j < BL_COUNT; j++)
		{
			int16_t dx, dy, dist2, rvx, rvy, dot;
			if (!BlBalls[j].alive) continue;
			dx = (int16_t)((BlBalls[j].x - BlBalls[i].x) >> 4);
			dy = (int16_t)((BlBalls[j].y - BlBalls[i].y) >> 4);
			dist2 = (int16_t)(dx * dx + dy * dy);
			if (dist2 > 0 && dist2 <= 25)
			{
				rvx = (int16_t)(BlBalls[i].vx - BlBalls[j].vx);
				rvy = (int16_t)(BlBalls[i].vy - BlBalls[j].vy);
				dot = (int16_t)(rvx * dx + rvy * dy);
				if (dot > 0)
				{
					int16_t impX = (int16_t)((dot * dx) / dist2);
					int16_t impY = (int16_t)((dot * dy) / dist2);
					BlBalls[i].vx -= impX;
					BlBalls[i].vy -= impY;
					BlBalls[j].vx += impX;
					BlBalls[j].vy += impY;
					moving = 1;
				}
			}
		}
	}

	if (!moving)
	{
		BlLastEnc = Encoder_GetCount();
		if (BlLeft == 0) BlState = BL_WIN;
		else BlState = BL_AIM;
	}
}

static void Render_Billiards(void)
{
	uint8_t i, k;
	int16_t px, py;

	OLED_ClearBuf();

	/* 顶部信息栏 */
	OLED_DrawString5x7(2, 2, "POOL", 1);
	OLED_DrawString5x7(30, 2, "LF:", 1);
	OLED_DrawNum5x7(48, 2, BlLeft, 1, 1);
	OLED_DrawString5x7(60, 2, "P:", 1);
	OLED_DrawRect(72, 2, 24, 7, 1);
	if (BlState == BL_CHARGE)
	{
		int16_t pw = (int16_t)((BlChargeRaw * 20) / 25);
		if (pw < 2) pw = 2;
		OLED_FillRect(74, 4, pw, 3, 1);
	}
	else
	{
		OLED_FillRect(74, 4, (int16_t)BlPower * 4, 3, 1);
	}
	OLED_DrawString5x7(100, 2, "S:", 1);
	OLED_DrawNum5x7(112, 2, BlShots, 2, 1);

	/* 球桌边框与 6 个袋口 */
	OLED_DrawRect(TBL_L - 2, TBL_T - 2, TBL_R - TBL_L + 5, TBL_B - TBL_T + 5, 1);
	OLED_FillRect(TBL_L - 2, TBL_T - 2, 4, 4, 0);
	OLED_FillRect(TBL_R - 1, TBL_T - 2, 4, 4, 0);
	OLED_FillRect(TBL_L - 2, TBL_B - 1, 4, 4, 0);
	OLED_FillRect(TBL_R - 1, TBL_B - 1, 4, 4, 0);
	OLED_FillRect(62, TBL_T - 2, 4, 3, 0);
	OLED_FillRect(62, TBL_B, 4, 3, 0);

	/* 球杆 + 延长瞄准虚线 */
	if (BlState == BL_AIM || BlState == BL_CHARGE)
	{
		int16_t cx = (int16_t)(BlBalls[0].x >> 4);
		int16_t cy = (int16_t)(BlBalls[0].y >> 4);
		int16_t cosA = (int16_t)BlCos(BlAngle);
		int16_t sinA = (int16_t)BlSin(BlAngle);
		int16_t pull = (BlState == BL_CHARGE) ? (int16_t)(4 + (BlChargeRaw >> 2)) : (int16_t)(3 + BlPower);
		int16_t tipX = (int16_t)(cx - (cosA * pull) / 64);
		int16_t tipY = (int16_t)(cy - (sinA * pull) / 64);
		int16_t endX = (int16_t)(cx - (cosA * (pull + 18)) / 64);
		int16_t endY = (int16_t)(cy - (sinA * (pull + 18)) / 64);
		int16_t midX = (int16_t)(cx - (cosA * (pull + 9)) / 64);
		int16_t midY = (int16_t)(cy - (sinA * (pull + 9)) / 64);

		/* 绘制实体球杆 (杆头细、杆尾加粗，随旋钮平滑旋转 + 蓄力后拉!) */
		DrawLineClip(tipX, tipY, endX, endY, 1);
		DrawLineClip(midX, (int16_t)(midY + 1), endX, (int16_t)(endY + 1), 1);

		/* 前方延长瞄准虚线 (遇库边或目标球自动停止) */
		for (k = 1; k <= 10; k++)
		{
			int16_t dist = (int16_t)(k * 4 + 2);
			int16_t ax = (int16_t)(cx + (cosA * dist) / 64);
			int16_t ay = (int16_t)(cy + (sinA * dist) / 64);
			uint8_t hitBall = 0;

			if (ax <= TBL_L || ax >= TBL_R || ay <= TBL_T || ay >= TBL_B) break;
			for (i = 1; i < BL_COUNT; i++)
			{
				int16_t bx, by, dx, dy;
				if (!BlBalls[i].alive) continue;
				bx = (int16_t)(BlBalls[i].x >> 4);
				by = (int16_t)(BlBalls[i].y >> 4);
				dx = ax - bx; if (dx < 0) dx = -dx;
				dy = ay - by; if (dy < 0) dy = -dy;
				if (dx <= 3 && dy <= 3) { hitBall = 1; break; }
			}
			OLED_DrawPixel(ax, ay, 1);
			if (hitBall) break;
		}
	}

	/* 绘制球 (母球空心, 目标球实心) */
	for (i = 0; i < BL_COUNT; i++)
	{
		if (!BlBalls[i].alive) continue;
		px = (int16_t)(BlBalls[i].x >> 4);
		py = (int16_t)(BlBalls[i].y >> 4);
		if (i == 0)
		{
			OLED_DrawRect(px - 2, py - 2, 5, 5, 1);
		}
		else
		{
			OLED_FillRect(px - 2, py - 2, 5, 5, 1);
			OLED_DrawPixel(px - 2, py - 2, 0);
			OLED_DrawPixel(px + 2, py + 2, 0);
		}
	}

	if (BlState == BL_WIN)
	{
		OLED_FillRect(20, 18, 88, 30, 0);
		OLED_DrawRect(20, 18, 88, 30, 1);
		OLED_DrawString5x7(34, 23, "ALL CLEAR!", 1);
		OLED_DrawString5x7(22, 35, "A/SW:Re 1s:Ex", 1);
	}

	ExitHold_DrawBar();
	OLED_Update();
}

uint8_t Billiards_Loop(void)
{
	uint8_t key;
	uint8_t swNow;
	int32_t encNow, encDelta;

	key = ADKey_ParseKey(ADKey_GetADC());
	if (ExitHold_Update(key))
	{
		return 1;
	}

	swNow = Encoder_IsButtonPressed();
	encNow = Encoder_GetCount();
	encDelta = encNow - BlLastEnc;
	BlLastEnc = encNow;

	if (BlState == BL_AIM)
	{
		/* 旋转编码器实时微调球杆角度 (64 步/圈 顺滑精确!) */
		if (encDelta != 0)
		{
			int32_t a = (int32_t)BlAngle + encDelta;
			BlAngle = (uint8_t)(a & 63);
		}

		/* 兼容原方向键微调 */
		if (key == 1)      BlAngle = (uint8_t)((BlAngle + 63) & 63);
		else if (key == 4) BlAngle = (uint8_t)((BlAngle + 1) & 63);
		else if (key != BlPrevKey)
		{
			if (key == 2 && BlPower < 5) BlPower++;
			else if (key == 3 && BlPower > 1) BlPower--;
			else if (key == 5)
			{
				ShootCueBall(BlPower);
			}
		}

		/* 按下编码器 SW 按键进入拉杆蓄力 (短按直接按当前力度击球, 长按拉杆蓄力松手击球!) */
		if (swNow && !BlPrevSw)
		{
			BlState = BL_CHARGE;
			BlChargeRaw = (uint8_t)(BlPower * 5);
			BlChargeDir = 1;
			BlSwHoldTicks = 0;
		}
	}
	else if (BlState == BL_CHARGE)
	{
		/* 蓄力时仍可用旋钮微调角度! */
		if (encDelta != 0)
		{
			int32_t a = (int32_t)BlAngle + encDelta;
			BlAngle = (uint8_t)(a & 63);
		}

		if (swNow)
		{
			BlSwHoldTicks++;
			if (BlSwHoldTicks >= 5)
			{
				int16_t nextRaw = (int16_t)BlChargeRaw + (int16_t)BlChargeDir;
				if (nextRaw >= 25) { nextRaw = 25; BlChargeDir = -1; }
				if (nextRaw <= 3)  { nextRaw = 3;  BlChargeDir = 1; }
				BlChargeRaw = (uint8_t)nextRaw;
			}
		}
		else
		{
			/* 松开 SW 瞬间击球! */
			if (BlSwHoldTicks < 5)
			{
				ShootCueBall(BlPower);
			}
			else
			{
				uint8_t p = (uint8_t)((BlChargeRaw + 4) / 5);
				if (p < 1) p = 1;
				if (p > 5) p = 5;
				BlPower = p;
				ShootCueBall(p);
			}
		}
	}
	else if (BlState == BL_MOVE)
	{
		StepPhysics();
	}
	else if (BlState == BL_WIN)
	{
		if ((key == 5 && BlPrevKey == 0) || (swNow && !BlPrevSw))
		{
			Delay_ms(150);
			Billiards_Init();
		}
	}

	BlPrevKey = key;
	BlPrevSw = swNow;
	Render_Billiards();
	Delay_ms(26);
	return 0;
}
