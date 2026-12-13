#include "Commando.h"
#include "OLED.h"
#include "ADKey.h"
#include "Delay.h"
#include "GameMenu.h"

/* ================= 常量配置 (原创横版丛林突击关卡) ================= */
#define CT_WATER_Y		58		/* 河面高度 (x < 670 为涉水区) */
#define CT_GROUND_Y		56		/* 陆地地面高度 (x >= 670 为陆地区) */
#define CT_WATER_END_X	670		/* 河流终点 (河段结束转入要塞陆地) */
#define CT_WORLD_W		1040	/* 完整 13 屏等比例丛林关卡 */

#define CT_MAX_PB		28
#define CT_MAX_EB		14
#define CT_MAX_EN		14
#define CT_MAX_CAPS		4
#define CT_MAX_EXPL		8

#define CT_PLAY			0
#define CT_BOSS_DIE		1
#define CT_WIN			2
#define CT_OVER			3

/* 丛林突击武器 */
#define WPN_RIFLE		0		/* 默认步枪 */
#define WPN_MACHINE		1		/* M: 高速机枪 */
#define WPN_SPREAD		2		/* S: 经典 5 向扇形散弹! */
#define WPN_LASER		3		/* L: 高伤贯穿激光 */
#define WPN_FIRE		4		/* F: 旋转大火球 */

/* 敌人类型 */
#define EN_RUNNER		0		/* 冲锋杂兵 */
#define EN_SNIPER		1		/* 丛林狙击兵 */
#define EN_TURRET		2		/* 旋转地堡炮台 */
#define EN_PILLBOX		3		/* 闪烁道具红地堡 (打爆掉武器!) */

#define CAP_FLYING		1
#define CAP_MEDAL		2

typedef struct {
	int16_t x, y;		/* x2 定点 */
	int8_t  vx, vy;
	uint8_t type;		/* 0=普通 1=激光 2=火球 */
	uint8_t dmg;
	uint8_t active;
} CtPB_t;

typedef struct {
	int16_t x, y;		/* x2 定点 */
	int8_t  vx, vy;
	uint8_t active;
} CtEB_t;

typedef struct {
	int16_t x, y;
	int8_t  vx;
	uint8_t type;
	uint8_t hp;
	uint8_t cd;
	uint8_t dropWpn;
	uint8_t active;
} CtEn_t;

typedef struct {
	int16_t x, y;
	int8_t  vx, vy;
	uint8_t state;
	uint8_t wpn;
	uint8_t phase;
} CtCap_t;

typedef struct {
	int16_t x, y;
	uint8_t timer;
} CtExpl_t;

typedef struct {
	int16_t x0, x1, y;
	uint8_t isBridge;	/* 1=经典炸裂木桥 */
} CtPlat_t;

/*
 * 原创横版丛林突击关卡 (Jungle Assault, 1040px):
 *   0..192:    起始双层丛林高台 + 树冠瞭望台
 *   192..256:  第一座 4 段炸裂吊桥
 *   256..448:  中段多级丛林岛屿与交叉火力台
 *   448..512:  第二座 4 段炸裂吊桥
 *   512..670:  河谷高地掩体 + 武器地堡阵地
 *   670..960:  登陆陆地 + 阶梯高台推进
 *   960..1040: 关底要塞核心 Boss
 */
#define CT_NUM_PLATS	26
static const CtPlat_t CtPlats[CT_NUM_PLATS] = {
	/* 起始段: 丛林主台 + 上层树冠台 + 下层涉水台 */
	{   0, 192, 38, 0 },
	{  56, 108, 26, 0 },
	{ 112, 168, 49, 0 },
	{  28,  72, 49, 0 },
	/* 第一座炸裂吊桥 (4段) */
	{ 192, 208, 38, 1 },
	{ 208, 224, 38, 1 },
	{ 224, 240, 38, 1 },
	{ 240, 256, 38, 1 },
	/* 中段多级丛林岛屿 */
	{ 256, 344, 38, 0 },
	{ 284, 360, 49, 0 },
	{ 332, 396, 28, 0 },
	{ 368, 448, 38, 0 },
	/* 第二座炸裂吊桥 (4段) */
	{ 448, 464, 38, 1 },
	{ 464, 480, 38, 1 },
	{ 480, 496, 38, 1 },
	{ 496, 512, 38, 1 },
	/* 河谷高地阵地 */
	{ 512, 656, 38, 0 },
	{ 540, 608, 26, 0 },
	{ 576, 668, 49, 0 },
	/* 陆地阶梯推进 (x>=670 下方为实心陆地 y=56) */
	{ 684, 748, 47, 0 },
	{ 712, 772, 36, 0 },
	{ 760, 824, 26, 0 },
	{ 796, 864, 46, 0 },
	{ 848, 912, 36, 0 },
	{ 904, 964, 47, 0 },
	/* 陆地实心底层 (x=670..1040, y=56) */
	{ 670, 1040, CT_GROUND_Y, 0 }
};

/* ================= 游戏状态 ================= */
static CtPB_t   CtPB[CT_MAX_PB];
static CtEB_t   CtEB[CT_MAX_EB];
static CtEn_t   CtEn[CT_MAX_EN];
static CtCap_t  CtCaps[CT_MAX_CAPS];
static CtExpl_t CtExpls[CT_MAX_EXPL];
static uint8_t  BridgeAlive[CT_NUM_PLATS];
static uint8_t  BridgeFuse[CT_NUM_PLATS];

static int16_t  CtX, CtY, CtVy, CtCamX;
static int8_t   CtDir;
static int8_t   CtAimX, CtAimY;
static uint8_t  CtOnGnd, CtInWater, CtProne;
static uint8_t  CtDropThru;
static uint8_t  CtWeapon;
static uint8_t  CtFireCd;
static uint8_t  CtInvT, CtLives;

/* 关底防御墙 Boss (顶部狙击手 + 双门炮 + 跳动心脏核心) */
static uint8_t  BossGun1Hp, BossGun2Hp, BossCoreHp;
static uint8_t  BossCd, BossSniperCd, BossDieTimer;

static uint16_t CtScore, CtRng;
static uint8_t  CtState, CtPrevKey, CtTick;
static uint8_t  RunnerSpawnCd;
static uint8_t  CapTriggerMask;
static char     CtToast[12];
static uint8_t  CtToastT;

/* ================= 辅助工具 ================= */
static uint16_t CtRand(void)
{
	CtRng = (uint16_t)(CtRng * 25173U + 13849U);
	return CtRng;
}

static void SetCtToast(const char *s)
{
	uint8_t i;
	for (i = 0; i < 11 && s[i] != '\0'; i++) CtToast[i] = s[i];
	CtToast[i] = '\0';
	CtToastT = 34;
}

static void AddCtExpl(int16_t x, int16_t y)
{
	uint8_t i;
	for (i = 0; i < CT_MAX_EXPL; i++)
	{
		if (CtExpls[i].timer == 0)
		{
			CtExpls[i].x = x;
			CtExpls[i].y = y;
			CtExpls[i].timer = 8;
			return;
		}
	}
}

static void SpawnPB(int16_t x, int16_t y, int8_t vx, int8_t vy, uint8_t type, uint8_t dmg)
{
	uint8_t i;
	for (i = 0; i < CT_MAX_PB; i++)
	{
		if (!CtPB[i].active)
		{
			CtPB[i].active = 1;
			CtPB[i].x = (int16_t)(x << 1);
			CtPB[i].y = (int16_t)(y << 1);
			CtPB[i].vx = vx;
			CtPB[i].vy = vy;
			CtPB[i].type = type;
			CtPB[i].dmg = dmg;
			return;
		}
	}
}

static void SpawnEB(int16_t x, int16_t y, int8_t vx, int8_t vy)
{
	uint8_t i;
	for (i = 0; i < CT_MAX_EB; i++)
	{
		if (!CtEB[i].active)
		{
			CtEB[i].active = 1;
			CtEB[i].x = (int16_t)(x << 1);
			CtEB[i].y = (int16_t)(y << 1);
			CtEB[i].vx = vx;
			CtEB[i].vy = vy;
			return;
		}
	}
}

static void SpawnCapsule(int16_t x, int16_t y, uint8_t wpn, uint8_t state)
{
	uint8_t i;
	for (i = 0; i < CT_MAX_CAPS; i++)
	{
		if (CtCaps[i].state == 0)
		{
			CtCaps[i].state = state;
			CtCaps[i].x = x;
			CtCaps[i].y = y;
			CtCaps[i].wpn = wpn;
			CtCaps[i].phase = 0;
			if (state == CAP_FLYING)
			{
				CtCaps[i].vx = 2;
				CtCaps[i].vy = 0;
			}
			else
			{
				CtCaps[i].vx = 1;
				CtCaps[i].vy = -5;
			}
			return;
		}
	}
}

static void FireAimedEB(int16_t sx, int16_t sy)
{
	int16_t dx = CtX - sx;
	int16_t dy = (int16_t)((CtY >> 2) - 6) - sy;
	int8_t vx = 0, vy = 0;
	if (dx > 8) vx = 4;
	else if (dx < -8) vx = -4;
	if (dy > 8) vy = 3;
	else if (dy < -8) vy = -3;
	if (vx == 0 && vy == 0) vx = -4;
	SpawnEB(sx, sy, vx, vy);
}

void Commando_Init(void)
{
	/* 原创丛林突击关卡固定敌军/炮台/武器地堡分布 */
	static const int16_t EnSetup[12][4] = {
		{  82, 26, EN_SNIPER,  0 },
		{ 140, 49, EN_PILLBOX, WPN_MACHINE },	/* 第1个地堡: M 机枪 */
		{ 306, 49, EN_TURRET,  0 },
		{ 364, 28, EN_SNIPER,  0 },
		{ 408, 38, EN_PILLBOX, WPN_FIRE },		/* 第2个地堡: F 火球 */
		{ 572, 26, EN_SNIPER,  0 },
		{ 596, 49, EN_PILLBOX, WPN_SPREAD },	/* 第3个地堡: S 散弹 */
		{ 636, 38, EN_TURRET,  0 },
		{ 716, 47, EN_TURRET,  0 },
		{ 748, 56, EN_PILLBOX, WPN_LASER },		/* 第4个地堡: L 激光 */
		{ 832, 46, EN_TURRET,  0 },
		{ 884, 36, EN_SNIPER,  0 }
	};
	uint8_t i;

	CtRng = (uint16_t)(TIM2->CNT ^ 0x6D19);
	CtX = 18;
	CtY = (int16_t)(38 << 2);
	CtVy = 0;
	CtCamX = 0;
	CtDir = 1;
	CtAimX = 1;
	CtAimY = 0;
	CtOnGnd = 1;
	CtInWater = 0;
	CtProne = 0;
	CtDropThru = 0;
	CtWeapon = WPN_RIFLE;
	CtFireCd = 0;
	CtInvT = 30;
	CtLives = 3;

	BossGun1Hp = 8;
	BossGun2Hp = 8;
	BossCoreHp = 26;
	BossCd = 20;
	BossSniperCd = 34;
	BossDieTimer = 0;

	CtScore = 0;
	CtState = CT_PLAY;
	CtPrevKey = 0;
	CtTick = 0;
	RunnerSpawnCd = 30;
	CapTriggerMask = 0;
	CtToastT = 0;

	for (i = 0; i < CT_MAX_PB; i++) CtPB[i].active = 0;
	for (i = 0; i < CT_MAX_EB; i++) CtEB[i].active = 0;
	for (i = 0; i < CT_MAX_CAPS; i++) CtCaps[i].state = 0;
	for (i = 0; i < CT_MAX_EXPL; i++) CtExpls[i].timer = 0;
	for (i = 0; i < CT_NUM_PLATS; i++) { BridgeAlive[i] = 1; BridgeFuse[i] = 0; }

	for (i = 0; i < CT_MAX_EN; i++) CtEn[i].active = 0;
	for (i = 0; i < 12; i++)
	{
		CtEn[i].active = 1;
		CtEn[i].x = EnSetup[i][0];
		CtEn[i].y = EnSetup[i][1];
		CtEn[i].vx = 0;
		CtEn[i].type = (uint8_t)EnSetup[i][2];
		CtEn[i].dropWpn = (uint8_t)EnSetup[i][3];
		CtEn[i].hp = (CtEn[i].type == EN_TURRET || CtEn[i].type == EN_PILLBOX) ? 4 : 1;
		CtEn[i].cd = (uint8_t)(16 + (i * 5) % 24);
	}
}

static void HurtPlayer(void)
{
	if (CtInvT > 0) return;
	AddCtExpl(CtX, (int16_t)((CtY >> 2) - 5));
	if (CtLives > 1)
	{
		CtLives--;
		CtInvT = 50;
		CtWeapon = WPN_RIFLE;
		CtY = (int16_t)(16 << 2);
		CtVy = 0;
	}
	else
	{
		CtLives = 0;
		CtState = CT_OVER;
	}
}

/* ================= 按当前武器 + 八方向开火 ================= */
static void PlayerFire(void)
{
	int16_t py = (int16_t)(CtY >> 2);
	int16_t bx = (int16_t)(CtX + CtAimX * 4);
	int16_t by = (int16_t)(py - (CtProne ? 3 : (CtInWater ? 4 : 7)) + CtAimY * 3);
	int8_t vx = (int8_t)(CtAimX * 10);
	int8_t vy = (int8_t)(CtAimY * 10);

	if (CtWeapon == WPN_SPREAD)
	{
		CtFireCd = 6;
		SpawnPB(bx, by, vx, vy, 0, 1);
		if (CtAimY == 0)
		{
			SpawnPB(bx, by, vx, -3, 0, 1);
			SpawnPB(bx, by, vx,  3, 0, 1);
			SpawnPB(bx, by, (int8_t)(CtAimX * 9), -6, 0, 1);
			SpawnPB(bx, by, (int8_t)(CtAimX * 9),  6, 0, 1);
		}
		else if (CtAimX == 0)
		{
			SpawnPB(bx, by, -3, vy, 0, 1);
			SpawnPB(bx, by,  3, vy, 0, 1);
			SpawnPB(bx, by, -6, (int8_t)(CtAimY * 9), 0, 1);
			SpawnPB(bx, by,  6, (int8_t)(CtAimY * 9), 0, 1);
		}
		else
		{
			SpawnPB(bx, by, (int8_t)(CtAimX * 10), (int8_t)(CtAimY * 4), 0, 1);
			SpawnPB(bx, by, (int8_t)(CtAimX * 4),  (int8_t)(CtAimY * 10), 0, 1);
			SpawnPB(bx, by, (int8_t)(CtAimX * 10), 0, 0, 1);
			SpawnPB(bx, by, 0, (int8_t)(CtAimY * 10), 0, 1);
		}
	}
	else if (CtWeapon == WPN_LASER)
	{
		CtFireCd = 7;
		SpawnPB(bx, by, (int8_t)(CtAimX * 12), (int8_t)(CtAimY * 12), 1, 3);
	}
	else if (CtWeapon == WPN_FIRE)
	{
		CtFireCd = 6;
		SpawnPB(bx, by, (int8_t)(CtAimX * 9), (int8_t)(CtAimY * 9), 2, 2);
	}
	else if (CtWeapon == WPN_MACHINE)
	{
		CtFireCd = 3;
		SpawnPB(bx, by, (int8_t)(CtAimX * 11), (int8_t)(CtAimY * 11), 0, 1);
	}
	else
	{
		CtFireCd = 5;
		SpawnPB(bx, by, vx, vy, 0, 1);
	}
}

/* ================= 主逻辑更新 ================= */
static void StepCommando(uint8_t key)
{
	uint8_t i, j;
	int16_t py, prevPy, pTop;
	int8_t moveX = 0;

	if (CtInvT > 0) CtInvT--;
	if (CtFireCd > 0) CtFireCd--;
	if (CtDropThru > 0) CtDropThru--;
	if (CtToastT > 0) CtToastT--;

	/* 1. 左右移动 + 趴下 + 八方向精准瞄准 */
	if (key & KEY_LEFT)  { moveX = -1; CtDir = -1; }
	if (key & KEY_RIGHT) { moveX =  1; CtDir =  1; }

	CtProne = ((key & KEY_DOWN) && moveX == 0 && CtOnGnd && !CtInWater) ? 1 : 0;

	if (moveX != 0 && !CtProne)
	{
		int16_t nx = (int16_t)(CtX + moveX * 2);
		if (nx > CtCamX + 4 && nx < CT_WORLD_W - 32) CtX = nx;
	}

	if ((key & KEY_UP) && moveX == 0)
	{
		CtAimX = 0; CtAimY = -1;
	}
	else if ((key & KEY_DOWN) && moveX == 0 && !CtOnGnd)
	{
		CtAimX = 0; CtAimY = 1;
	}
	else
	{
		CtAimX = CtDir;
		if (key & KEY_UP)        CtAimY = -1;
		else if ((key & KEY_DOWN) && moveX != 0) CtAimY = 1;
		else                     CtAimY = 0;
	}

	/* B 键跳跃 (下+B 跳穿高台!) */
	if ((key & KEY_B) && !(CtPrevKey & KEY_B) && CtOnGnd)
	{
		if ((key & KEY_DOWN) && !CtInWater && (CtY >> 2) < CT_GROUND_Y)
		{
			CtDropThru = 8;
			CtOnGnd = 0;
			CtY += 8;
		}
		else
		{
			CtVy = -25;
			CtOnGnd = 0;
			CtInWater = 0;
		}
	}

	/* A 键开火 */
	if ((key & KEY_A) && CtFireCd == 0)
	{
		if (CtWeapon == WPN_MACHINE || !(CtPrevKey & KEY_A))
		{
			PlayerFire();
		}
	}

	/* 2. 重力 + 平台/炸裂木桥/涉水落地 */
	prevPy = (int16_t)(CtY >> 2);
	CtY += CtVy;
	CtVy += 3;
	if (CtVy > 22) CtVy = 22;
	py = (int16_t)(CtY >> 2);
	CtOnGnd = 0;
	CtInWater = 0;

	if (CtVy >= 0 && CtDropThru == 0)
	{
		for (i = 0; i < CT_NUM_PLATS; i++)
		{
			if (!BridgeAlive[i]) continue;
			if (CtX >= CtPlats[i].x0 - 2 && CtX <= CtPlats[i].x1 + 2 &&
			    prevPy <= CtPlats[i].y + 2 && py >= CtPlats[i].y)
			{
				CtY = (int16_t)(CtPlats[i].y << 2);
				CtVy = 0;
				CtOnGnd = 1;
				if (CtPlats[i].isBridge && BridgeFuse[i] == 0)
				{
					BridgeFuse[i] = 10;
				}
				break;
			}
		}
	}

	/* x < CT_WATER_END_X 落水涉水; x >= CT_WATER_END_X 为陆地地面 */
	if (!CtOnGnd)
	{
		if (CtX < CT_WATER_END_X && (CtY >> 2) >= CT_WATER_Y)
		{
			CtY = (int16_t)(CT_WATER_Y << 2);
			CtVy = 0;
			CtOnGnd = 1;
			CtInWater = 1;
		}
		else if (CtX >= CT_WATER_END_X && (CtY >> 2) >= CT_GROUND_Y)
		{
			CtY = (int16_t)(CT_GROUND_Y << 2);
			CtVy = 0;
			CtOnGnd = 1;
		}
	}

	/* 炸裂木桥引信倒计时 */
	for (i = 0; i < CT_NUM_PLATS; i++)
	{
		if (BridgeFuse[i] > 0)
		{
			BridgeFuse[i]--;
			if (BridgeFuse[i] == 0 && BridgeAlive[i])
			{
				BridgeAlive[i] = 0;
				AddCtExpl((int16_t)((CtPlats[i].x0 + CtPlats[i].x1) >> 1), CtPlats[i].y);
			}
		}
	}

	if (CtX - CtCamX > 52) CtCamX = (int16_t)(CtX - 52);
	if (CtCamX > CT_WORLD_W - 128) CtCamX = CT_WORLD_W - 128;

	/* 1:1 复刻第一关 3 次经典飞鹰胶囊飞过 (M -> S -> F) */
	if (!(CapTriggerMask & 1) && CtCamX >= 36)
	{
		CapTriggerMask |= 1;
		SpawnCapsule((int16_t)(CtCamX + 4), 20, WPN_MACHINE, CAP_FLYING);
	}
	if (!(CapTriggerMask & 2) && CtCamX >= 450)
	{
		CapTriggerMask |= 2;
		SpawnCapsule((int16_t)(CtCamX + 4), 18, WPN_SPREAD, CAP_FLYING);
	}
	if (!(CapTriggerMask & 4) && CtCamX >= 740)
	{
		CapTriggerMask |= 4;
		SpawnCapsule((int16_t)(CtCamX + 4), 18, WPN_FIRE, CAP_FLYING);
	}

	/* 3. 动态刷新冲锋杂兵 */
	if (CtCamX < CT_WORLD_W - 160)
	{
		if (RunnerSpawnCd > 0) RunnerSpawnCd--;
		else
		{
			RunnerSpawnCd = (uint8_t)(30 + (CtRand() % 26));
			for (i = 12; i < CT_MAX_EN; i++)
			{
				if (!CtEn[i].active)
				{
					CtEn[i].active = 1;
					CtEn[i].x = (int16_t)(CtCamX + 126);
					CtEn[i].y = (CtEn[i].x >= CT_WATER_END_X) ? CT_GROUND_Y : 38;
					CtEn[i].vx = -2;
					CtEn[i].type = EN_RUNNER;
					CtEn[i].hp = 1;
					CtEn[i].cd = 99;
					break;
				}
			}
		}
	}

	/* 4. 更新飞鹰胶囊与武器奖章 */
	py = (int16_t)(CtY >> 2);
	pTop = (int16_t)(py - (CtProne ? 5 : (CtInWater ? 6 : 11)));
	for (i = 0; i < CT_MAX_CAPS; i++)
	{
		if (CtCaps[i].state == 0) continue;
		if (CtCaps[i].state == CAP_FLYING)
		{
			CtCaps[i].x += CtCaps[i].vx;
			CtCaps[i].phase++;
			CtCaps[i].y = (int16_t)(20 + (((CtCaps[i].phase >> 2) & 1) ? 3 : -3));
			if (CtCaps[i].x > CtCamX + 132) CtCaps[i].state = 0;
		}
		else
		{
			CtCaps[i].x += CtCaps[i].vx;
			CtCaps[i].vy += 1;
			if (CtCaps[i].vy > 4) CtCaps[i].vy = 4;
			CtCaps[i].y += CtCaps[i].vy;
			for (j = 0; j < CT_NUM_PLATS; j++)
			{
				if (BridgeAlive[j] && CtCaps[i].vy > 0 &&
				    CtCaps[i].x >= CtPlats[j].x0 && CtCaps[i].x <= CtPlats[j].x1 &&
				    CtCaps[i].y >= CtPlats[j].y - 4 && CtCaps[i].y <= CtPlats[j].y + 2)
				{
					CtCaps[i].y = (int16_t)(CtPlats[j].y - 4);
					CtCaps[i].vx = 0;
					CtCaps[i].vy = 0;
					break;
				}
			}
			if (CtCaps[i].y > CT_WATER_Y) CtCaps[i].y = CT_WATER_Y - 4;

			if (CtX + 6 > CtCaps[i].x - 4 && CtX - 6 < CtCaps[i].x + 4 &&
			    py >= CtCaps[i].y - 5 && pTop <= CtCaps[i].y + 5)
			{
				CtWeapon = CtCaps[i].wpn;
				CtScore += 500;
				if (CtWeapon == WPN_SPREAD) SetCtToast("S: SPREAD!");
				else if (CtWeapon == WPN_MACHINE) SetCtToast("M: MACHINE!");
				else if (CtWeapon == WPN_LASER) SetCtToast("L: LASER!");
				else SetCtToast("F: FIRE!");
				CtCaps[i].state = 0;
			}
		}
	}

	/* 5. 更新玩家子弹 */
	for (i = 0; i < CT_MAX_PB; i++)
	{
		int16_t bx, by;
		if (!CtPB[i].active) continue;
		CtPB[i].x += CtPB[i].vx;
		CtPB[i].y += CtPB[i].vy;
		bx = (int16_t)(CtPB[i].x >> 1);
		by = (int16_t)(CtPB[i].y >> 1);
		if (bx < CtCamX - 2 || bx > CtCamX + 130 || by < 10 || by > 63)
		{
			CtPB[i].active = 0;
			continue;
		}

		for (j = 0; j < CT_MAX_CAPS; j++)
		{
			if (CtCaps[j].state == CAP_FLYING &&
			    bx >= CtCaps[j].x - 5 && bx <= CtCaps[j].x + 5 &&
			    by >= CtCaps[j].y - 4 && by <= CtCaps[j].y + 4)
			{
				CtPB[i].active = 0;
				AddCtExpl(CtCaps[j].x, CtCaps[j].y);
				CtCaps[j].state = CAP_MEDAL;
				CtCaps[j].vx = 1;
				CtCaps[j].vy = -4;
				break;
			}
		}
		if (!CtPB[i].active) continue;

		for (j = 0; j < CT_MAX_EN; j++)
		{
			if (!CtEn[j].active) continue;
			if (bx >= CtEn[j].x - 5 && bx <= CtEn[j].x + 5 &&
			    by >= CtEn[j].y - 10 && by <= CtEn[j].y + 1)
			{
				if (CtPB[i].type != 1) CtPB[i].active = 0;
				if (CtEn[j].hp > CtPB[i].dmg) CtEn[j].hp -= CtPB[i].dmg;
				else
				{
					CtEn[j].active = 0;
					AddCtExpl(CtEn[j].x, (int16_t)(CtEn[j].y - 4));
					CtScore += (CtEn[j].type == EN_RUNNER) ? 100 : 300;
					if (CtEn[j].type == EN_PILLBOX)
					{
						SpawnCapsule(CtEn[j].x, (int16_t)(CtEn[j].y - 4), CtEn[j].dropWpn, CAP_MEDAL);
					}
				}
				break;
			}
		}
		if (!CtPB[i].active) continue;

		/* 命中关底防御墙 Boss */
		if (bx >= CT_WORLD_W - 28)
		{
			if (BossGun1Hp > 0 && by >= 22 && by <= 31)
			{
				CtPB[i].active = 0;
				if (BossGun1Hp > CtPB[i].dmg) BossGun1Hp -= CtPB[i].dmg;
				else { BossGun1Hp = 0; AddCtExpl(CT_WORLD_W - 22, 26); CtScore += 500; }
			}
			else if (BossGun2Hp > 0 && by >= 32 && by <= 41)
			{
				CtPB[i].active = 0;
				if (BossGun2Hp > CtPB[i].dmg) BossGun2Hp -= CtPB[i].dmg;
				else { BossGun2Hp = 0; AddCtExpl(CT_WORLD_W - 22, 36); CtScore += 500; }
			}
			else if (BossCoreHp > 0 && by >= 42 && by <= 55)
			{
				CtPB[i].active = 0;
				if (BossCoreHp > CtPB[i].dmg)
				{
					BossCoreHp -= CtPB[i].dmg;
					CtScore += 20;
				}
				else
				{
					BossCoreHp = 0;
					CtScore += 2000;
					BossDieTimer = 36;
					CtState = CT_BOSS_DIE;
					return;
				}
			}
		}
	}

	/* 6. 更新敌军 AI */
	for (i = 0; i < CT_MAX_EN; i++)
	{
		if (!CtEn[i].active) continue;
		if (CtEn[i].x < CtCamX - 10) { CtEn[i].active = 0; continue; }
		if (CtEn[i].x > CtCamX + 132) continue;

		if (CtEn[i].type == EN_RUNNER)
		{
			CtEn[i].x += CtEn[i].vx;
		}
		else if (CtEn[i].type == EN_SNIPER || CtEn[i].type == EN_TURRET)
		{
			if (CtEn[i].cd > 0) CtEn[i].cd--;
			else
			{
				FireAimedEB(CtEn[i].x, (int16_t)(CtEn[i].y - 5));
				CtEn[i].cd = (uint8_t)(28 + (CtRand() % 20));
			}
		}

		if (CtEn[i].type != EN_PILLBOX &&
		    CtX + 3 > CtEn[i].x - 3 && CtX - 3 < CtEn[i].x + 3 &&
		    py > CtEn[i].y - 9 && pTop < CtEn[i].y)
		{
			HurtPlayer();
		}
	}

	/* 7. 防御墙 Boss 顶部狙击手 + 双炮开火 */
	if (CtCamX >= CT_WORLD_W - 140 && BossCoreHp > 0)
	{
		if (BossCd > 0) BossCd--;
		else
		{
			if (BossGun1Hp > 0) SpawnEB(CT_WORLD_W - 28, 26, -4, (int8_t)((CtRand() % 3) - 1));
			if (BossGun2Hp > 0) SpawnEB(CT_WORLD_W - 28, 36, -4, (int8_t)((CtRand() % 3)));
			BossCd = 22;
		}
		if (BossSniperCd > 0) BossSniperCd--;
		else
		{
			FireAimedEB(CT_WORLD_W - 18, 17);
			BossSniperCd = 42;
		}
	}

	/* 8. 敌弹更新 */
	for (i = 0; i < CT_MAX_EB; i++)
	{
		int16_t bx, by;
		if (!CtEB[i].active) continue;
		CtEB[i].x += CtEB[i].vx;
		CtEB[i].y += CtEB[i].vy;
		bx = (int16_t)(CtEB[i].x >> 1);
		by = (int16_t)(CtEB[i].y >> 1);
		if (bx < CtCamX || bx > CtCamX + 128 || by < 10 || by > 63)
		{
			CtEB[i].active = 0;
			continue;
		}
		if (bx >= CtX - 3 && bx <= CtX + 3 && by >= pTop && by <= py)
		{
			CtEB[i].active = 0;
			HurtPlayer();
		}
	}

	for (i = 0; i < CT_MAX_EXPL; i++)
	{
		if (CtExpls[i].timer > 0) CtExpls[i].timer--;
	}
}

/* ================= 渲染画面 ================= */
static void Render_Commando(void)
{
	uint8_t i;
	int16_t sx, sy, bx;
	char wCh;

	OLED_ClearBuf();

	/* 1. 远景丛林树冠 + 河段动态水波 (仅 x < CT_WATER_END_X) */
	for (i = 0; i < 6; i++)
	{
		int16_t tx = (int16_t)(12 + i * 24 - ((CtCamX >> 2) % 24));
		OLED_DrawHLine(tx, tx + 10, 14, 1);
		OLED_DrawPixel(tx + 2, 13, 1);
		OLED_DrawPixel(tx + 8, 13, 1);
	}
	if (CtCamX < CT_WATER_END_X)
	{
		int16_t wEnd = (int16_t)(CT_WATER_END_X - CtCamX);
		if (wEnd > 128) wEnd = 128;
		for (sx = 0; sx < wEnd; sx += 8)
		{
			int16_t wx = (int16_t)(sx + ((CtTick >> 2) & 3));
			if (wx + 3 < wEnd) OLED_DrawHLine(wx, (int16_t)(wx + 3), CT_WATER_Y + 3, 1);
		}
	}

	/* 2. 丛林高台 & 炸裂木桥 */
	for (i = 0; i < CT_NUM_PLATS; i++)
	{
		int16_t x0, x1;
		if (!BridgeAlive[i]) continue;
		x0 = (int16_t)(CtPlats[i].x0 - CtCamX);
		x1 = (int16_t)(CtPlats[i].x1 - CtCamX);
		if (x1 < 0 || x0 > 127) continue;
		if (x0 < 0) x0 = 0;
		if (x1 > 127) x1 = 127;
		if (CtPlats[i].isBridge)
		{
			if (BridgeFuse[i] == 0 || (CtTick & 1))
			{
				OLED_FillRect(x0, CtPlats[i].y, (int16_t)(x1 - x0 + 1), 3, 1);
				OLED_DrawHLine(x0, x1, (int16_t)(CtPlats[i].y - 2), 1);
			}
		}
		else
		{
			OLED_FillRect(x0, CtPlats[i].y, (int16_t)(x1 - x0 + 1), 3, 1);
			if (x1 - x0 > 8 && CtPlats[i].y < CT_GROUND_Y)
			{
				int16_t gx;
				for (gx = x0 + 3; gx < x1 - 2; gx += 10)
				{
					OLED_DrawVLine(gx, (int16_t)(CtPlats[i].y + 3), (int16_t)(CtPlats[i].y + 7), 1);
				}
			}
		}
	}

	/* 3. 关底防御墙大 Boss (含顶部城垛狙击手 + 双炮口 + 跳动红心) */
	bx = (int16_t)(CT_WORLD_W - 26 - CtCamX);
	if (bx < 128 && CtState != CT_WIN)
	{
		OLED_DrawRect(bx, 18, 26, 38, 1);
		/* 顶部狙击手剪影 */
		OLED_FillRect(bx + 6, 13, 4, 5, 1);
		OLED_DrawHLine(bx + 2, bx + 6, 15, 1);
		if (BossGun1Hp > 0) OLED_FillRect(bx - 3, 24, 6, 4, 1);
		if (BossGun2Hp > 0) OLED_FillRect(bx - 3, 34, 6, 4, 1);
		if (BossCoreHp > 0)
		{
			OLED_FillRect(bx + 2, 43, 8, 10, (CtTick & 2) ? 1 : 0);
			OLED_DrawRect(bx + 2, 43, 8, 10, 1);
			OLED_FillRect(bx, 11, BossCoreHp, 2, 1);
		}
	}

	/* 4. 飞鹰胶囊 & 武器奖章 */
	for (i = 0; i < CT_MAX_CAPS; i++)
	{
		if (CtCaps[i].state == 0) continue;
		sx = (int16_t)(CtCaps[i].x - CtCamX);
		sy = CtCaps[i].y;
		if (sx < -8 || sx > 130) continue;
		if (CtCaps[i].state == CAP_FLYING)
		{
			OLED_DrawRect(sx - 5, sy - 3, 10, 6, 1);
			OLED_DrawHLine(sx - 3, sx + 3, sy, 1);
		}
		else
		{
			char mc = (CtCaps[i].wpn == WPN_SPREAD) ? 'S' :
			          ((CtCaps[i].wpn == WPN_MACHINE) ? 'M' :
			          ((CtCaps[i].wpn == WPN_LASER) ? 'L' : 'F'));
			OLED_FillRect(sx - 4, sy - 4, 8, 9, 1);
			OLED_DrawChar5x7(sx - 2, sy - 3, mc, 0);
		}
	}

	/* 5. 敌军 / 炮台 / 道具红地堡 */
	for (i = 0; i < CT_MAX_EN; i++)
	{
		if (!CtEn[i].active) continue;
		sx = (int16_t)(CtEn[i].x - CtCamX);
		sy = CtEn[i].y;
		if (sx < -6 || sx > 130) continue;
		if (CtEn[i].type == EN_TURRET)
		{
			OLED_FillRect(sx - 4, sy - 7, 8, 7, 1);
			OLED_DrawPixel(sx - 2, sy - 5, 0);
			OLED_DrawHLine(sx - 6, sx - 2, sy - 4, 1);
		}
		else if (CtEn[i].type == EN_PILLBOX)
		{
			if ((CtTick >> 2) & 1) OLED_FillRect(sx - 4, sy - 7, 8, 7, 1);
			else                   OLED_DrawRect(sx - 4, sy - 7, 8, 7, 1);
			OLED_DrawPixel(sx, sy - 4, ((CtTick >> 2) & 1) ? 0 : 1);
		}
		else if (CtEn[i].type == EN_SNIPER)
		{
			OLED_FillRect(sx - 2, sy - 11, 5, 4, 1);
			OLED_DrawRect(sx - 2, sy - 7, 5, 4, 1);
			OLED_DrawHLine(sx - 5, sx, sy - 6, 1);
			OLED_DrawVLine(sx - 1, sy - 3, sy, 1);
			OLED_DrawVLine(sx + 1, sy - 3, sy, 1);
		}
		else
		{
			OLED_FillRect(sx - 2, sy - 10, 4, 3, 1);
			OLED_FillRect(sx - 2, sy - 7, 4, 4, 1);
			if (CtTick & 2) { OLED_DrawVLine(sx - 2, sy - 3, sy, 1); OLED_DrawVLine(sx + 2, sy - 3, sy - 1, 1); }
			else            { OLED_DrawVLine(sx - 2, sy - 3, sy - 1, 1); OLED_DrawVLine(sx + 2, sy - 3, sy, 1); }
		}
	}

	/* 6. 子弹 */
	for (i = 0; i < CT_MAX_PB; i++)
	{
		if (!CtPB[i].active) continue;
		sx = (int16_t)((CtPB[i].x >> 1) - CtCamX);
		sy = (int16_t)(CtPB[i].y >> 1);
		if (CtPB[i].type == 1)      OLED_DrawHLine(sx - 3, sx + 4, sy, 1);
		else if (CtPB[i].type == 2) OLED_FillRect(sx - 1, sy - 1, 3, 3, 1);
		else                        OLED_FillRect(sx, sy, 2, 2, 1);
	}
	for (i = 0; i < CT_MAX_EB; i++)
	{
		if (!CtEB[i].active) continue;
		sx = (int16_t)((CtEB[i].x >> 1) - CtCamX);
		sy = (int16_t)(CtEB[i].y >> 1);
		OLED_DrawRect(sx - 1, sy - 1, 3, 3, 1);
	}

	/* 7. 爆炸火花 */
	for (i = 0; i < CT_MAX_EXPL; i++)
	{
		int16_t rad;
		if (CtExpls[i].timer == 0) continue;
		sx = (int16_t)(CtExpls[i].x - CtCamX);
		sy = CtExpls[i].y;
		rad = (int16_t)(9 - CtExpls[i].timer);
		OLED_DrawPixel(sx - rad, sy - rad, 1);
		OLED_DrawPixel(sx + rad, sy - rad, 1);
		OLED_DrawPixel(sx - rad, sy + rad, 1);
		OLED_DrawPixel(sx + rad, sy + rad, 1);
		OLED_DrawPixel(sx, sy - rad, 1);
		OLED_DrawPixel(sx, sy + rad, 1);
	}

	/* 8. 主角比尔/兰斯 */
	if (CtInvT == 0 || (CtTick & 2))
	{
		sx = (int16_t)(CtX - CtCamX);
		sy = (int16_t)(CtY >> 2);
		if (!CtOnGnd)
		{
			OLED_FillRect(sx - 3, sy - 8, 7, 7, 1);
			OLED_DrawPixel(sx - 3, sy - 8, 0);
			OLED_DrawPixel(sx + 3, sy - 8, 0);
			OLED_DrawPixel(sx - 3, sy - 2, 0);
			OLED_DrawPixel(sx + 3, sy - 2, 0);
			if (CtTick & 2) OLED_DrawPixel(sx, sy - 6, 0);
			else            OLED_DrawPixel(sx, sy - 4, 0);
		}
		else if (CtProne)
		{
			OLED_FillRect(sx - 5, sy - 4, 10, 4, 1);
			OLED_DrawHLine(sx, (int16_t)(sx + CtDir * 7), sy - 3, 1);
		}
		else if (CtInWater)
		{
			OLED_FillRect(sx - 2, sy - 6, 5, 4, 1);
			OLED_DrawHLine(sx, (int16_t)(sx + CtAimX * 6), (int16_t)(sy - 4 + CtAimY * 2), 1);
		}
		else
		{
			OLED_FillRect(sx - 2, sy - 12, 5, 4, 1);
			OLED_FillRect(sx - 2, sy - 8, 5, 5, 1);
			OLED_DrawHLine(sx, (int16_t)(sx + CtAimX * 6), (int16_t)(sy - 7 + CtAimY * 3), 1);
			if (CtAimY != 0)
			{
				OLED_DrawVLine((int16_t)(sx + CtAimX * 3), (int16_t)(sy - 7 + CtAimY * 5), (int16_t)(sy - 7), 1);
			}
			if (CtTick & 2) { OLED_DrawVLine(sx - 2, sy - 3, sy, 1); OLED_DrawVLine(sx + 2, sy - 3, sy - 1, 1); }
			else            { OLED_DrawVLine(sx - 2, sy - 3, sy - 1, 1); OLED_DrawVLine(sx + 2, sy - 3, sy, 1); }
		}
	}

	if (CtToastT > 0)
	{
		OLED_FillRect(32, 12, 66, 9, 0);
		OLED_DrawRect(32, 12, 66, 9, 1);
		OLED_DrawString5x7(35, 13, CtToast, 1);
	}

	/* 9. 顶部 HUD */
	OLED_FillRect(0, 0, 128, 10, 0);
	OLED_DrawHLine(0, 127, 9, 1);
	OLED_DrawString5x7(2, 1, "P1:", 1);
	OLED_DrawNum5x7(20, 1, CtLives, 1, 1);

	wCh = (CtWeapon == WPN_SPREAD) ? 'S' :
	      ((CtWeapon == WPN_MACHINE) ? 'M' :
	      ((CtWeapon == WPN_LASER) ? 'L' :
	      ((CtWeapon == WPN_FIRE) ? 'F' : 'R')));
	OLED_DrawString5x7(34, 1, "W:", 1);
	OLED_DrawChar5x7(46, 1, wCh, 1);

	OLED_DrawString5x7(64, 1, "SC:", 1);
	OLED_DrawNum5x7(82, 1, CtScore, 5, 1);

	if (CtState == CT_WIN || CtState == CT_OVER)
	{
		OLED_FillRect(14, 16, 100, 36, 0);
		OLED_DrawRect(14, 16, 100, 36, 1);
		OLED_DrawString5x7(22, 21, (CtState == CT_WIN) ? "STAGE 1 CLEAR" : " GAME  OVER! ", 1);
		OLED_DrawString5x7(24, 31, "SCORE:", 1);
		OLED_DrawNum5x7(62, 31, CtScore, 5, 1);
		OLED_DrawString5x7(18, 41, "A:Retry 1s:Menu", 1);
	}

	ExitHold_DrawBar();
	OLED_Update();
}

/* ================= 主循环 ================= */
uint8_t Commando_Loop(void)
{
	uint8_t key;

	key = Key_GetMask();
	if (ExitHold_Update(key))
	{
		return 1;
	}

	CtTick++;
	if (CtState == CT_PLAY)
	{
		StepCommando(key);
	}
	else if (CtState == CT_BOSS_DIE)
	{
		uint8_t i;
		if ((BossDieTimer & 3) == 0)
		{
			AddCtExpl((int16_t)(CT_WORLD_W - 24 + (CtRand() % 20)),
			          (int16_t)(18 + (CtRand() % 36)));
		}
		for (i = 0; i < CT_MAX_EXPL; i++)
		{
			if (CtExpls[i].timer > 0) CtExpls[i].timer--;
		}
		if (BossDieTimer > 0) BossDieTimer--;
		else CtState = CT_WIN;
	}
	else if ((key & KEY_A) && !(CtPrevKey & KEY_A))
	{
		Delay_ms(150);
		Commando_Init();
	}

	CtPrevKey = key;
	Render_Commando();
	Delay_ms(24);
	return 0;
}
