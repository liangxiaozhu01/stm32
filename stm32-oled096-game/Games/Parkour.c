#include "Parkour.h"
#include "OLED.h"
#include "ADKey.h"
#include "Delay.h"
#include "GameMenu.h"

/* ================= 常量配置 ================= */
#define PK_GROUND		56
#define PK_PLAYER_X		24
#define PK_PLAY			0
#define PK_OVER			1

#define MAX_PLATS		6
#define MAX_COINS		20
#define MAX_HAZS		8

/* 障碍与道具类型 */
#define HAZ_SPIKE		1	/* 地面尖刺 (跳) */
#define HAZ_BARRIER		2	/* 低空横梁 (滑铲穿过!) */
#define HAZ_MISSILE		3	/* 预警高速导弹 (先右侧 ! 预警再飞出) */
#define HAZ_SPRING		4	/* 弹跳弹簧 (高弹冲上浮空台) */
#define HAZ_MAGNET		5	/* 'M' 吸铁石道具 */
#define HAZ_SPRINT		6	/* 'S' 极速冲刺无敌道具 */
#define HAZ_SHIELD		7	/* 'O' 护盾道具 (抵挡1次伤害) */

typedef struct {
	int16_t x;
	int16_t y;
	int16_t w;
	uint8_t isGround;	/* 1=底层实心地面, 0=空中浮空台 */
	uint8_t active;
} PkPlat_t;

typedef struct {
	int16_t x;
	int16_t y;
	uint8_t active;
} PkCoin_t;

typedef struct {
	int16_t x;
	int16_t y;
	uint8_t type;
	uint8_t warn;		/* 导弹右侧预警倒计时 */
	uint8_t active;
} PkHaz_t;

/* ================= 状态变量 ================= */
static PkPlat_t Plats[MAX_PLATS];
static PkCoin_t Coins[MAX_COINS];
static PkHaz_t  Hazs[MAX_HAZS];

static uint8_t  PkState;
static int16_t  PkPy;			/* 玩家脚底 Y (x4 定点) */
static int16_t  PkVy;
static uint8_t  PkOnGround;
static uint8_t  PkJumps;		/* 0..2 二段跳 */
static uint8_t  PkSlideT;
static uint8_t  PkHasShield;
static uint16_t PkMagnetT;
static uint16_t PkSprintT;
static uint16_t PkBonusT;		/* 超级奖励 BONUS TIME 倒计时 */
static uint8_t  PkFever;		/* 0..20 满20进超级奖励 */
static uint8_t  PkInvT;			/* 破盾短暂无敌 */

static uint16_t PkDist;
static uint16_t PkScore;
static uint16_t PkBest;
static uint16_t PkRng;
static uint8_t  PkPrevKey;
static uint8_t  PkTick;
static uint8_t  PkMissileCd;
static uint8_t  PkBonusCoinCd;
static int16_t  LastGroundEnd;	/* 当前最右侧底层地面右端 X */
static char     PkToast[12];
static uint8_t  PkToastT;

/* ================= 辅助函数 ================= */
static uint16_t PkRand(void)
{
	PkRng = (uint16_t)(PkRng * 25173U + 13849U);
	return PkRng;
}

static void SetPkToast(const char *s)
{
	uint8_t i;
	for (i = 0; i < 11 && s[i] != '\0'; i++) PkToast[i] = s[i];
	PkToast[i] = '\0';
	PkToastT = 32;
}

static void AddPlat(int16_t x, int16_t y, int16_t w, uint8_t isGround)
{
	uint8_t i;
	for (i = 0; i < MAX_PLATS; i++)
	{
		if (!Plats[i].active)
		{
			Plats[i].active = 1;
			Plats[i].x = x;
			Plats[i].y = y;
			Plats[i].w = w;
			Plats[i].isGround = isGround;
			return;
		}
	}
}

static void AddCoin(int16_t x, int16_t y)
{
	uint8_t i;
	for (i = 0; i < MAX_COINS; i++)
	{
		if (!Coins[i].active)
		{
			Coins[i].active = 1;
			Coins[i].x = x;
			Coins[i].y = y;
			return;
		}
	}
}

static void AddHaz(int16_t x, int16_t y, uint8_t type, uint8_t warn)
{
	uint8_t i;
	for (i = 0; i < MAX_HAZS; i++)
	{
		if (!Hazs[i].active)
		{
			Hazs[i].active = 1;
			Hazs[i].x = x;
			Hazs[i].y = y;
			Hazs[i].type = type;
			Hazs[i].warn = warn;
			return;
		}
	}
}

/* 生成下一段跑酷地形 (地面 + 缺口 + 浮空台 + 成串金币 + 障碍/道具) */
static void SpawnTerrainSegment(void)
{
	int16_t startX, segW, gap;
	uint8_t pat, k;

	/* 开局前 60 米或冲刺/奖励期间不刷坑，保证畅快 */
	if (PkDist > 60 && PkBonusT == 0 && (PkRand() % 3) == 0)
	{
		gap = (int16_t)(18 + (PkRand() % 14));		/* 可轻松一/二段跳越过的断崖 */
		/* 缺口上方放一道弧形引导金币 */
		AddCoin((int16_t)(LastGroundEnd + (gap >> 1) - 6), PK_GROUND - 14);
		AddCoin((int16_t)(LastGroundEnd + (gap >> 1)),     PK_GROUND - 18);
		AddCoin((int16_t)(LastGroundEnd + (gap >> 1) + 6), PK_GROUND - 14);
	}
	else
	{
		gap = 0;
	}

	startX = (int16_t)(LastGroundEnd + gap);
	segW = (int16_t)(52 + (PkRand() % 44));
	AddPlat(startX, PK_GROUND, segW, 1);
	LastGroundEnd = (int16_t)(startX + segW);

	/* 奖励模式不刷地面障碍 */
	if (PkBonusT > 0) return;

	pat = (uint8_t)(PkRand() % 6);
	if (pat == 0)
	{
		/* 经典: 地面尖刺 + 上方跳金币弧 */
		int16_t sx = (int16_t)(startX + (segW >> 1));
		AddHaz(sx, PK_GROUND, HAZ_SPIKE, 0);
		AddCoin((int16_t)(sx - 8), PK_GROUND - 14);
		AddCoin(sx,                PK_GROUND - 19);
		AddCoin((int16_t)(sx + 8), PK_GROUND - 14);
	}
	else if (pat == 1)
	{
		/* 经典: 低空挡板 (需滑铲穿过) + 贴地金币 */
		int16_t bx = (int16_t)(startX + (segW >> 1));
		AddHaz(bx, (int16_t)(PK_GROUND - 7), HAZ_BARRIER, 0);
		for (k = 0; k < 3; k++)
		{
			AddCoin((int16_t)(bx - 8 + (int16_t)k * 8), PK_GROUND - 3);
		}
	}
	else if (pat == 2 || pat == 3)
	{
		/* 经典: 空中浮空高台 + 弹簧跳板 + 满排高台金币! */
		int16_t ay = (pat == 2) ? 38 : 28;
		int16_t aw = 38;
		int16_t ax = (int16_t)(startX + 16);
		AddPlat(ax, ay, aw, 0);
		if (pat == 3)
		{
			AddHaz((int16_t)(startX + 6), PK_GROUND, HAZ_SPRING, 0);
		}
		for (k = 0; k < 4; k++)
		{
			AddCoin((int16_t)(ax + 5 + (int16_t)k * 9), (int16_t)(ay - 6));
		}
		/* 地面下方放个尖刺增加上下路线选择 */
		if (segW > 64)
		{
			AddHaz((int16_t)(ax + 18), PK_GROUND, HAZ_SPIKE, 0);
		}
	}
	else if (pat == 4)
	{
		/* 经典: 空中道具 (吸铁石/冲刺/护盾) + 浮空台 */
		uint8_t item = (uint8_t)(HAZ_MAGNET + (PkRand() % 3));
		int16_t ix = (int16_t)(startX + (segW >> 1));
		AddPlat((int16_t)(ix - 14), 38, 30, 0);
		AddHaz(ix, 31, item, 0);
	}
	else
	{
		/* 经典: 地面冲刺金币排 */
		for (k = 0; k < 5; k++)
		{
			AddCoin((int16_t)(startX + 10 + (int16_t)k * 9), PK_GROUND - 6);
		}
	}
}

void Parkour_Init(void)
{
	uint8_t i;
	PkRng = (uint16_t)(TIM2->CNT ^ 0x9C41);
	PkState = PK_PLAY;
	PkPy = (int16_t)(PK_GROUND << 2);
	PkVy = 0;
	PkOnGround = 1;
	PkJumps = 0;
	PkSlideT = 0;
	PkHasShield = 0;
	PkMagnetT = 0;
	PkSprintT = 0;
	PkBonusT = 0;
	PkFever = 0;
	PkInvT = 0;

	PkDist = 0;
	PkScore = 0;
	PkPrevKey = 0;
	PkTick = 0;
	PkMissileCd = 70;
	PkBonusCoinCd = 0;
	PkToastT = 0;

	for (i = 0; i < MAX_PLATS; i++) Plats[i].active = 0;
	for (i = 0; i < MAX_COINS; i++) Coins[i].active = 0;
	for (i = 0; i < MAX_HAZS; i++)  Hazs[i].active = 0;

	/* 初始安全地面 */
	AddPlat(0, PK_GROUND, 136, 1);
	LastGroundEnd = 136;
}

/* 撞击障碍统一处理 (冲刺撞碎 / 护盾抵挡 / 死亡) */
static void OnHitObstacle(PkHaz_t *h)
{
	if (PkSprintT > 0 || PkBonusT > 0)
	{
		h->active = 0;
		PkScore += 20;
		return;
	}
	if (PkInvT > 0) return;

	if (PkHasShield)
	{
		PkHasShield = 0;
		PkInvT = 30;
		h->active = 0;
		SetPkToast("SHIELD!");
		return;
	}
	PkState = PK_OVER;
	if (PkScore > PkBest) PkBest = PkScore;
}

/* ================= 渲染画面 ================= */
static void Render_Parkour(void)
{
	uint8_t i;
	int16_t py = (int16_t)(PkPy >> 2);
	int16_t px = PK_PLAYER_X;

	OLED_ClearBuf();

	/* 1. 远景视差背景 (超级奖励模式变星光飞掠!) */
	if (PkBonusT > 0)
	{
		for (i = 0; i < 8; i++)
		{
			int16_t sx = (int16_t)((127 - ((PkTick * 5 + i * 19) & 127)));
			int16_t sy = (int16_t)(14 + (i * 5));
			OLED_DrawHLine(sx, sx + 4, sy, 1);
		}
	}
	else
	{
		/* 城市/远山天际线剪影 */
		for (i = 0; i < 6; i++)
		{
			int16_t bx = (int16_t)((140 - ((PkTick + i * 24) % 144)) - 10);
			int16_t bh = (int16_t)(6 + ((i * 7) % 10));
			OLED_DrawVLine(bx, (int16_t)(PK_GROUND - bh), PK_GROUND - 1, 1);
			OLED_DrawHLine(bx, (int16_t)(bx + 10), (int16_t)(PK_GROUND - bh), 1);
			OLED_DrawVLine((int16_t)(bx + 10), (int16_t)(PK_GROUND - bh), PK_GROUND - 1, 1);
		}
	}

	/* 2. 多层跑道与浮空平台 */
	for (i = 0; i < MAX_PLATS; i++)
	{
		int16_t x0, x1, y;
		if (!Plats[i].active) continue;
		x0 = Plats[i].x;
		x1 = (int16_t)(Plats[i].x + Plats[i].w - 1);
		y = Plats[i].y;
		if (x1 < 0 || x0 > 127) continue;
		if (x0 < 0) x0 = 0;
		if (x1 > 127) x1 = 127;

		if (Plats[i].isGround)
		{
			OLED_DrawHLine(x0, x1, y, 1);
			OLED_DrawHLine(x0, x1, (int16_t)(y + 1), 1);
			/* 地面速度斑马线 */
			if (x1 - x0 > 6)
			{
				int16_t gx;
				for (gx = x0 + 2; gx < x1 - 3; gx += 12)
				{
					OLED_DrawHLine(gx, (int16_t)(gx + 3), (int16_t)(y + 4), 1);
				}
			}
		}
		else
		{
			/* 空中浮空台: 双线精致边框 */
			OLED_FillRect(x0, y, (int16_t)(x1 - x0 + 1), 3, 1);
			OLED_DrawHLine(x0 + 2, x1 - 2, (int16_t)(y + 3), 1);
		}
	}

	/* 3. 金币 (旋转闪烁感) */
	for (i = 0; i < MAX_COINS; i++)
	{
		int16_t cx, cy;
		if (!Coins[i].active) continue;
		cx = Coins[i].x;
		cy = Coins[i].y;
		if (cx < -3 || cx > 130) continue;
		if ((PkTick >> 2) & 1)
		{
			OLED_DrawRect(cx - 2, cy - 2, 5, 5, 1);
			OLED_DrawPixel(cx, cy, 1);
		}
		else
		{
			OLED_DrawRect(cx - 1, cy - 2, 3, 5, 1);
		}
	}

	/* 4. 障碍物与道具 */
	for (i = 0; i < MAX_HAZS; i++)
	{
		int16_t ox, oy;
		if (!Hazs[i].active) continue;
		ox = Hazs[i].x;
		oy = Hazs[i].y;

		if (Hazs[i].type == HAZ_SPIKE)
		{
			/* 三角尖刺路障 */
			OLED_DrawHLine(ox - 3, ox + 3, oy - 1, 1);
			OLED_DrawHLine(ox - 2, ox + 2, oy - 3, 1);
			OLED_DrawHLine(ox - 1, ox + 1, oy - 5, 1);
			OLED_DrawPixel(ox, oy - 7, 1);
			OLED_DrawHLine(ox - 3, ox + 3, oy - 2, 1);
			OLED_DrawHLine(ox - 2, ox + 2, oy - 4, 1);
			OLED_DrawHLine(ox - 1, ox + 1, oy - 6, 1);
		}
		else if (Hazs[i].type == HAZ_BARRIER)
		{
			/* 低空悬浮横梁 (下方留 7px 给玩家滑铲穿过!) */
			OLED_FillRect(ox - 6, oy - 6, 12, 6, 1);
			OLED_DrawHLine(ox - 4, ox + 4, oy - 3, 0);
			OLED_DrawVLine(ox - 5, 11, oy - 6, 1);
			OLED_DrawVLine(ox + 5, 11, oy - 6, 1);
		}
		else if (Hazs[i].type == HAZ_MISSILE)
		{
			if (Hazs[i].warn > 0)
			{
				/* 右侧经典闪烁 '!' 导弹预警! */
				if ((PkTick >> 1) & 1)
				{
					OLED_FillRect(117, oy - 4, 9, 9, 1);
					OLED_DrawChar5x7(119, oy - 3, '!', 0);
				}
			}
			else
			{
				/* 呼啸飞行的红头导弹 + 尾焰 */
				OLED_FillRect(ox - 5, oy - 2, 9, 5, 1);
				OLED_DrawPixel(ox - 6, oy, 1);
				OLED_DrawPixel(ox + 4, oy - 3, 1);
				OLED_DrawPixel(ox + 4, oy + 3, 1);
				if (PkTick & 1)
				{
					OLED_DrawHLine(ox + 5, ox + 8, oy, 1);
				}
			}
		}
		else if (Hazs[i].type == HAZ_SPRING)
		{
			/* 地面弹簧跳板 */
			OLED_DrawHLine(ox - 4, ox + 4, oy - 4, 1);
			OLED_DrawHLine(ox - 4, ox + 4, oy - 3, 1);
			OLED_DrawPixel(ox - 2, oy - 2, 1);
			OLED_DrawPixel(ox + 2, oy - 2, 1);
			OLED_DrawHLine(ox - 3, ox + 3, oy - 1, 1);
		}
		else
		{
			/* 道具泡泡 ('M' 吸铁石 / 'S' 冲刺 / 'O' 护盾) */
			char ch = (Hazs[i].type == HAZ_MAGNET) ? 'M' :
			          ((Hazs[i].type == HAZ_SPRINT) ? 'S' : 'O');
			if ((PkTick >> 2) & 1)
			{
				OLED_FillRect(ox - 3, oy - 4, 7, 9, 1);
				OLED_DrawChar5x7(ox - 2, oy - 3, ch, 0);
			}
			else
			{
				OLED_DrawRect(ox - 3, oy - 4, 7, 9, 1);
				OLED_DrawChar5x7(ox - 2, oy - 3, ch, 1);
			}
		}
	}

	/* 5. 主角酷跑小人 (奔跑 / 滑铲 / 二段空翻 / 冲刺残影 / 护盾圈) */
	if (PkInvT == 0 || (PkInvT & 2))
	{
		if (PkSprintT > 0 || PkBonusT > 0)
		{
			/* 极速冲刺流光尾迹 */
			OLED_DrawHLine(px - 14, px - 5, py - 9, 1);
			OLED_DrawHLine(px - 18, px - 6, py - 6, 1);
			OLED_DrawHLine(px - 12, px - 5, py - 3, 1);
		}

		if (PkSlideT > 0 && PkOnGround)
		{
			/* 下蹲贴地滑铲 (高度仅 5px!) */
			OLED_FillRect(px - 5, py - 5, 11, 5, 1);
			OLED_DrawPixel(px + 3, py - 3, 0);
			OLED_DrawPixel(px - 7, py - 1, 1);		/* 滑铲火花 */
		}
		else if (!PkOnGround && PkJumps >= 2)
		{
			/* 二段跳空中团身翻滚造型! */
			OLED_FillRect(px - 3, py - 10, 7, 7, 1);
			OLED_DrawPixel(px - 3, py - 10, 0);
			OLED_DrawPixel(px + 3, py - 10, 0);
			OLED_DrawPixel(px - 3, py - 4, 0);
			OLED_DrawPixel(px + 3, py - 4, 0);
			if (PkTick & 2) OLED_DrawPixel(px, py - 8, 0);
			else            OLED_DrawPixel(px, py - 6, 0);
		}
		else
		{
			/* 动感奔跑/一段跳小人 (带酷跑飘逸围巾!) */
			OLED_FillRect(px - 2, py - 13, 5, 4, 1);
			OLED_DrawPixel(px + 1, py - 12, 0);		/* 眼睛 */
			OLED_FillRect(px - 2, py - 9, 5, 5, 1);
			/* 飘动围巾 */
			OLED_DrawHLine(px - 6, px - 3, (int16_t)(py - 9 + ((PkTick >> 1) & 1)), 1);
			if (!PkOnGround)
			{
				OLED_DrawHLine(px - 4, px + 4, py - 7, 1);
				OLED_DrawVLine(px - 2, py - 4, py - 1, 1);
				OLED_DrawVLine(px + 2, py - 4, py - 2, 1);
			}
			else if (PkTick & 2)
			{
				OLED_DrawVLine(px - 2, py - 4, py - 1, 1);
				OLED_DrawVLine(px + 2, py - 4, py - 2, 1);
			}
			else
			{
				OLED_DrawVLine(px - 2, py - 4, py - 2, 1);
				OLED_DrawVLine(px + 2, py - 4, py - 1, 1);
			}
		}

		/* 保护罩光环 */
		if (PkHasShield)
		{
			OLED_DrawRect(px - 6, py - 15, 13, 16, 1);
		}
	}

	/* 6. 道具/奖励提示弹窗 */
	if (PkToastT > 0)
	{
		OLED_FillRect(42, 12, 56, 9, 0);
		OLED_DrawRect(42, 12, 56, 9, 1);
		OLED_DrawString5x7(45, 13, PkToast, 1);
	}

	/* 7. 顶部 HUD: 分数 + 距离 + FEVER 超级奖励能量条 */
	OLED_FillRect(0, 0, 128, 10, 0);
	OLED_DrawHLine(0, 127, 9, 1);
	OLED_DrawString5x7(2, 1, "SC:", 1);
	OLED_DrawNum5x7(20, 1, PkScore, 4, 1);
	OLED_DrawNum5x7(48, 1, PkDist, 3, 1);
	OLED_DrawChar5x7(66, 1, 'm', 1);

	/* 右侧 FEVER 能量槽 / 道具图标 */
	if (PkBonusT > 0)
	{
		OLED_DrawString5x7(76, 1, "BONUS!!", 1);
	}
	else if (PkSprintT > 0)
	{
		OLED_DrawString5x7(76, 1, "SPRINT!", 1);
	}
	else
	{
		OLED_DrawChar5x7(76, 1, PkMagnetT > 0 ? 'M' : 'F', 1);
		OLED_DrawRect(84, 2, 42, 6, 1);
		OLED_FillRect(86, 4, (int16_t)(PkFever * 2), 2, 1);
	}

	/* 8. GAME OVER 弹窗 */
	if (PkState == PK_OVER)
	{
		OLED_FillRect(14, 14, 100, 40, 0);
		OLED_DrawRect(14, 14, 100, 40, 1);
		OLED_DrawString5x7(34, 18, "GAME  OVER", 1);
		OLED_DrawString5x7(18, 29, "SC:", 1);
		OLED_DrawNum5x7(36, 29, PkScore, 4, 1);
		OLED_DrawString5x7(64, 29, "HI:", 1);
		OLED_DrawNum5x7(82, 29, PkBest, 4, 1);
		OLED_DrawString5x7(18, 42, "A:Retry 1s:Menu", 1);
	}

	ExitHold_DrawBar();
	OLED_Update();
}

/* ================= 主循环逻辑 ================= */
uint8_t Parkour_Loop(void)
{
	uint8_t key, i;
	int16_t spd, prevPy, py, pTop;

	key = Key_GetMask();
	if (ExitHold_Update(key))
	{
		return 1;
	}

	PkTick++;
	if (PkState == PK_PLAY)
	{
		/* 1. 跳跃 (UP 或 A 短按 -> 二段跳!) 与 滑铲 (DOWN 长按滑铲/空中速降) */
		if ((key & (KEY_UP | KEY_A)) && !(PkPrevKey & (KEY_UP | KEY_A)) && PkJumps < 2)
		{
			PkVy = (PkJumps == 0) ? -25 : -23;
			PkJumps++;
			PkOnGround = 0;
			PkSlideT = 0;
		}
		if (key & KEY_DOWN)
		{
			PkSlideT = 6;
			if (!PkOnGround && PkVy < 22) PkVy = 22;
		}
		else if (PkSlideT > 0)
		{
			PkSlideT--;
		}

		/* 2. 速度与道具计时 */
		if (PkMagnetT > 0) PkMagnetT--;
		if (PkSprintT > 0) PkSprintT--;
		if (PkBonusT > 0)  PkBonusT--;
		if (PkInvT > 0)    PkInvT--;
		if (PkToastT > 0)  PkToastT--;

		spd = (int16_t)(3 + (PkDist / 350));
		if (spd > 5) spd = 5;
		if (PkSprintT > 0 || PkBonusT > 0) spd = 7;

		if (PkDist < 9999 && (PkTick & 1)) PkDist++;
		if (PkScore < 9999 && (PkTick % 3) == 0)
		{
			PkScore += (PkBonusT > 0) ? 2 : 1;
		}

		/* 3. 玩家物理 (冲刺/奖励期间浮空防掉坑!) */
		prevPy = (int16_t)(PkPy >> 2);
		if (PkSprintT > 0 || PkBonusT > 0)
		{
			int16_t targetY = (PkBonusT > 0) ? 42 : 46;
			int16_t curY = (int16_t)(PkPy >> 2);
			if (curY > targetY) PkPy -= 8;
			else if (curY < targetY) PkPy += 8;
			PkVy = 0;
			PkOnGround = 1;
			PkJumps = 0;
		}
		else
		{
			PkPy += PkVy;
			PkVy += 4;
			if (PkVy > 28) PkVy = 28;
		}

		py = (int16_t)(PkPy >> 2);
		PkOnGround = 0;

		/* 4. 平台滚动 & 单向踩踏检测 (从上往下踩住任意平台!) */
		LastGroundEnd -= spd;
		for (i = 0; i < MAX_PLATS; i++)
		{
			if (!Plats[i].active) continue;
			Plats[i].x -= spd;
			if (Plats[i].x + Plats[i].w < -10)
			{
				Plats[i].active = 0;
				continue;
			}
			if (PkSprintT == 0 && PkBonusT == 0 && PkVy >= 0)
			{
				if (PK_PLAYER_X + 3 >= Plats[i].x && PK_PLAYER_X - 3 <= Plats[i].x + Plats[i].w)
				{
					if (prevPy <= Plats[i].y + 2 && py >= Plats[i].y)
					{
						py = Plats[i].y;
						PkPy = (int16_t)(py << 2);
						PkVy = 0;
						PkOnGround = 1;
						PkJumps = 0;
					}
				}
			}
		}

		/* 掉入断崖深坑 */
		if (py > 68 && PkSprintT == 0 && PkBonusT == 0)
		{
			PkState = PK_OVER;
			if (PkScore > PkBest) PkBest = PkScore;
			PkPrevKey = key;
			Render_Parkour();
			return 0;
		}

		/* 持续拼接前方地形 */
		while (LastGroundEnd < 150)
		{
			SpawnTerrainSegment();
		}

		/* 超级奖励模式: 漫天波浪金币雨! */
		if (PkBonusT > 0)
		{
			if (PkBonusCoinCd > 0) PkBonusCoinCd--;
			else
			{
				int16_t wy = (int16_t)(28 + ((PkTick & 8) ? 8 : -8));
				AddCoin(130, wy);
				AddCoin(130, (int16_t)(wy + 10));
				PkBonusCoinCd = 3;
			}
		}
		else
		{
			/* 预警高速导弹刷新 */
			if (PkMissileCd > 0) PkMissileCd--;
			else if (PkDist > 40)
			{
				int16_t my = (PkRand() & 1) ? (int16_t)(PK_GROUND - 11) : 34;
				AddHaz(128, my, HAZ_MISSILE, 18);
				PkMissileCd = (uint8_t)(65 + (PkRand() % 45));
			}
		}

		/* 5. 金币更新 & 吸铁石吸附 & 拾取蓄满 FEVER */
		pTop = (PkSlideT > 0 && PkOnGround) ? (int16_t)(py - 5) : (int16_t)(py - 13);
		for (i = 0; i < MAX_COINS; i++)
		{
			if (!Coins[i].active) continue;
			Coins[i].x -= spd;

			/* 吸铁石自动吸附前方金币! */
			if ((PkMagnetT > 0 || PkBonusT > 0) && Coins[i].x < 96 && Coins[i].x > 10)
			{
				if (Coins[i].x > PK_PLAYER_X) Coins[i].x -= 4;
				if (Coins[i].y > py - 6)      Coins[i].y -= 3;
				else if (Coins[i].y < py - 6) Coins[i].y += 3;
			}

			if (Coins[i].x >= PK_PLAYER_X - 6 && Coins[i].x <= PK_PLAYER_X + 6 &&
			    Coins[i].y >= pTop - 2 && Coins[i].y <= py + 2)
			{
				Coins[i].active = 0;
				PkScore += (PkBonusT > 0) ? 10 : 5;
				if (PkBonusT == 0)
				{
					PkFever++;
					if (PkFever >= 20)
					{
						PkFever = 0;
						PkBonusT = 150;		/* 约 4 秒超级奖励模式! */
						SetPkToast("BONUS TIME!");
					}
				}
			}
			else if (Coins[i].x < -6)
			{
				Coins[i].active = 0;
			}
		}

		/* 6. 障碍物与道具碰撞判定 */
		for (i = 0; i < MAX_HAZS; i++)
		{
			int16_t ox, oy;
			if (!Hazs[i].active) continue;

			if (Hazs[i].type == HAZ_MISSILE)
			{
				if (Hazs[i].warn > 0)
				{
					Hazs[i].warn--;
					continue;
				}
				Hazs[i].x -= (int16_t)(spd + 3);
			}
			else
			{
				Hazs[i].x -= spd;
			}

			ox = Hazs[i].x;
			oy = Hazs[i].y;

			if (ox < -12)
			{
				Hazs[i].active = 0;
				continue;
			}

			if (ox >= PK_PLAYER_X - 6 && ox <= PK_PLAYER_X + 6)
			{
				if (Hazs[i].type == HAZ_SPIKE)
				{
					if (py > oy - 6 && pTop < oy)
					{
						OnHitObstacle(&Hazs[i]);
					}
				}
				else if (Hazs[i].type == HAZ_BARRIER)
				{
					if (pTop < oy && py > oy - 6)
					{
						OnHitObstacle(&Hazs[i]);
					}
				}
				else if (Hazs[i].type == HAZ_MISSILE)
				{
					if (pTop < oy + 2 && py > oy - 3)
					{
						OnHitObstacle(&Hazs[i]);
					}
				}
				else if (Hazs[i].type == HAZ_SPRING)
				{
					if (py >= oy - 6 && py <= oy + 2 && PkVy >= 0)
					{
						PkVy = -34;
						PkJumps = 1;
						PkOnGround = 0;
						SetPkToast("BOUNCE!");
					}
				}
				else if (Hazs[i].type >= HAZ_MAGNET)
				{
					if (oy >= pTop - 3 && oy <= py + 3)
					{
						if (Hazs[i].type == HAZ_MAGNET)
						{
							PkMagnetT = 220;
							SetPkToast("MAGNET!");
						}
						else if (Hazs[i].type == HAZ_SPRINT)
						{
							PkSprintT = 130;
							SetPkToast("SPRINT!");
						}
						else
						{
							PkHasShield = 1;
							SetPkToast("SHIELD ON!");
						}
						Hazs[i].active = 0;
					}
				}
			}
		}
	}
	else
	{
		if ((key & KEY_A) && !(PkPrevKey & KEY_A))
		{
			Delay_ms(150);
			Parkour_Init();
		}
	}

	PkPrevKey = key;
	Render_Parkour();
	Delay_ms(24);
	return 0;
}
