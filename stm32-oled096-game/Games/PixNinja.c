#include "PixNinja.h"
#include "OLED.h"
#include "ADKey.h"
#include "Encoder.h"
#include "Delay.h"
#include "GameMenu.h"

/* ================= 常量配置 (像素忍者地牢射击) ================= */
#define SK_PLAY			0
#define SK_FLOOR_NEXT	1
#define SK_WIN			2
#define SK_OVER			3

/* 中央地牢战场边界 (左右两侧 x=0..22 / x=105..127 显示血/盾/蓝/小地图/武器/技能) */
#define RM_L			26
#define RM_R			101
#define RM_T			3
#define RM_B			60
#define RM_CX			64
#define RM_CY			32

/* 房间类型 */
#define RTYPE_NONE		0
#define RTYPE_START		1
#define RTYPE_COMBAT	2
#define RTYPE_CHEST		3
#define RTYPE_PORTAL	4
#define RTYPE_BOSS		5

/* 6 种地牢武器 */
#define WPN_PISTOL		0		/* 破旧的手枪 (0蓝) */
#define WPN_SMG			1		/* 连发冲锋枪 (1蓝, 高射速) */
#define WPN_SHOTGUN		2		/* 扇形散弹枪 (2蓝, 5发扇形) */
#define WPN_LASER		3		/* 离子激光 (2蓝, 贯穿光束) */
#define WPN_SWORD		4		/* 忍者光刃 (0蓝, 近战斩弹!) */
#define WPN_ROCKET		5		/* 火箭炮 (4蓝, 范围爆破!) */

/* 敌人类型 */
#define EN_GOBLIN		0		/* 哥布林小兵 */
#define EN_BOAR			1		/* 野猪冲锋怪 */
#define EN_SHAMAN		2		/* 哥布林祭司 (三向弹幕) */
#define EN_BOSS			3		/* 1-5 关底大领主 Boss */

/* 掉落物类型 */
#define DROP_ENERGY		1		/* 蓝球 (+12蓝) */
#define DROP_HEAL		2		/* 红药水 (+2血) */
#define DROP_WEAPON		3		/* 宝箱武器 */

#define MAX_PB			56
#define MAX_EB			24
#define MAX_EN			6
#define MAX_DROPS		6
#define MAX_CRATES		4
#define MAX_FX			6

typedef struct {
	int16_t x, y;		/* x4 定点 */
	int8_t  vx, vy;
	uint8_t type;		/* 0=普通 1=激光 2=火箭 */
	uint8_t dmg;
	uint8_t life;
	uint8_t active;
} SkPB_t;

typedef struct {
	int16_t x, y;		/* x4 定点 */
	int8_t  vx, vy;
	uint8_t active;
} SkEB_t;

typedef struct {
	int16_t x, y;		/* x4 定点 */
	int8_t  vx, vy;
	int16_t hp, maxHp;
	uint8_t type;
	uint8_t cd;
	uint8_t aiT;
	uint8_t active;
} SkEn_t;

typedef struct {
	int16_t x, y;
	uint8_t type;
	uint8_t wpn;
	uint8_t active;
} SkDrop_t;

typedef struct {
	int16_t x, y;
	uint8_t hp;			/* 0=已摧毁, 255=不可破坏石柱 */
} SkCrate_t;

typedef struct {
	int16_t x, y;
	uint8_t timer;
	uint8_t big;
} SkFx_t;

/* ================= 状态变量 ================= */
static uint8_t  SkState;
static uint8_t  FloorNum;		/* 1..5 对应 1-1 ~ 1-5 */
static uint8_t  RoomMap[3][3];
static uint8_t  RoomCleared[3][3];
static uint8_t  CurRX, CurRY;
static uint8_t  DoorsLocked;
static uint8_t  WaveLeft;		/* 当前房间剩余波次 */
static uint8_t  ChestOpen;
static uint8_t  PortalOpen;

static int16_t  Px, Py;			/* 玩家坐标 x4 定点 */
static int8_t   FaceX, FaceY;	/* 朝向 */
static int8_t   AimDx, AimDy;	/* 自动锁定方向 (x16) */
static int8_t   LockIdx;		/* 锁定的敌怪索引, -1 无 */
static int8_t   Hp, MaxHp;
static int8_t   Armor, MaxArmor;
static uint8_t  ArmorRegenT;
static int16_t  Energy, MaxEnergy;

static uint8_t  CurWpn;
static uint8_t  FireCd;
static uint8_t  SlashT;			/* 圣剑挥砍弧光计时 */
static uint8_t  SkillT;			/* 骑士一技能: 双持火力全开计时 */
static uint8_t  SkillCd;		/* 技能冷却 */
static uint8_t  InvT;
static uint8_t  PickupCd;
static uint16_t SkScore;
static uint16_t SkRng;
static uint8_t  PrevKey;
static uint8_t  Tick;
static uint8_t  FloorTimer;
static char     Toast[13];
static uint8_t  ToastT;

static SkPB_t    PB[MAX_PB];
static SkEB_t    EB[MAX_EB];
static SkEn_t    En[MAX_EN];
static SkDrop_t  Drops[MAX_DROPS];
static SkCrate_t Crates[MAX_CRATES];
static SkFx_t    Fx[MAX_FX];

/* ================= 辅助工具 ================= */
static uint16_t SkRand(void)
{
	SkRng = (uint16_t)(SkRng * 25173U + 13849U);
	return SkRng;
}

static void SetToast(const char *s)
{
	uint8_t i;
	for (i = 0; i < 12 && s[i] != '\0'; i++) Toast[i] = s[i];
	Toast[i] = '\0';
	ToastT = 36;
}

static void AddFx(int16_t x, int16_t y, uint8_t big)
{
	uint8_t i;
	for (i = 0; i < MAX_FX; i++)
	{
		if (Fx[i].timer == 0)
		{
			Fx[i].x = x; Fx[i].y = y;
			Fx[i].timer = big ? 8 : 5;
			Fx[i].big = big;
			return;
		}
	}
}

static void SpawnDrop(int16_t x, int16_t y, uint8_t type, uint8_t wpn)
{
	uint8_t i;
	for (i = 0; i < MAX_DROPS; i++)
	{
		if (!Drops[i].active)
		{
			Drops[i].active = 1;
			Drops[i].x = x; Drops[i].y = y;
			Drops[i].type = type;
			Drops[i].wpn = wpn;
			return;
		}
	}
}

static void SpawnPB(int16_t x, int16_t y, int8_t vx, int8_t vy, uint8_t type, uint8_t dmg)
{
	uint8_t i, oldest = 0;
	uint8_t minLife = 255;
	for (i = 0; i < MAX_PB; i++)
	{
		if (!PB[i].active)
		{
			PB[i].active = 1;
			PB[i].x = x; PB[i].y = y;
			PB[i].vx = vx; PB[i].vy = vy;
			PB[i].type = type;
			PB[i].dmg = dmg;
			PB[i].life = 28;
			return;
		}
		if (PB[i].life < minLife)
		{
			minLife = PB[i].life;
			oldest = i;
		}
	}
	/* 极端密集弹幕下自动回收最旧子弹，绝不卡弹! */
	PB[oldest].active = 1;
	PB[oldest].x = x; PB[oldest].y = y;
	PB[oldest].vx = vx; PB[oldest].vy = vy;
	PB[oldest].type = type;
	PB[oldest].dmg = dmg;
	PB[oldest].life = 28;
}

static void SpawnEB(int16_t x, int16_t y, int8_t vx, int8_t vy)
{
	uint8_t i;
	for (i = 0; i < MAX_EB; i++)
	{
		if (!EB[i].active)
		{
			EB[i].active = 1;
			EB[i].x = x; EB[i].y = y;
			EB[i].vx = vx; EB[i].vy = vy;
			return;
		}
	}
}

/* 整数归一化向量 (输出长度约 16) */
static void NormDir(int16_t dx, int16_t dy, int8_t *ox, int8_t *oy)
{
	int16_t ax = (dx < 0) ? (int16_t)(-dx) : dx;
	int16_t ay = (dy < 0) ? (int16_t)(-dy) : dy;
	int16_t len = (ax > ay) ? (int16_t)(ax + (ay >> 1)) : (int16_t)(ay + (ax >> 1));
	if (len < 1) { *ox = 16; *oy = 0; return; }
	*ox = (int8_t)((dx * 16) / len);
	*oy = (int8_t)((dy * 16) / len);
}

/* ================= 房间与波次生成 ================= */
static void SpawnWave(uint8_t isBoss)
{
	uint8_t i, cnt;
	if (isBoss)
	{
		En[0].active = 1;
		En[0].type = EN_BOSS;
		En[0].x = (int16_t)(86 << 2);
		En[0].y = (int16_t)(RM_CY << 2);
		En[0].vx = 0; En[0].vy = 0;
		En[0].hp = 60; En[0].maxHp = 60;
		En[0].cd = 24; En[0].aiT = 0;
		return;
	}

	cnt = (uint8_t)(2 + (FloorNum >> 1) + (SkRand() & 1));
	if (cnt > 5) cnt = 5;
	for (i = 0; i < cnt; i++)
	{
		int16_t ex, ey;
		uint8_t r = (uint8_t)(SkRand() % 10);
		ex = (int16_t)((34 + (SkRand() % 60)) << 2);
		ey = (int16_t)((11 + (SkRand() % 42)) << 2);
		/* 避免刷在玩家脸上 */
		if (ex > Px - 48 && ex < Px + 48 && ey > Py - 48 && ey < Py + 48)
		{
			ex = (Px < (RM_CX << 2)) ? (int16_t)(90 << 2) : (int16_t)(36 << 2);
		}
		En[i].active = 1;
		En[i].x = ex; En[i].y = ey;
		En[i].vx = 0; En[i].vy = 0;
		if (r < 4)
		{
			En[i].type = EN_GOBLIN;
			En[i].hp = (int16_t)(3 + FloorNum);
		}
		else if (r < 7)
		{
			En[i].type = EN_BOAR;
			En[i].hp = (int16_t)(4 + FloorNum);
		}
		else
		{
			En[i].type = EN_SHAMAN;
			En[i].hp = (int16_t)(3 + FloorNum);
		}
		En[i].maxHp = En[i].hp;
		En[i].cd = (uint8_t)(18 + (SkRand() % 20));
		En[i].aiT = (uint8_t)(SkRand() % 20);
	}
}

static void EnterRoom(uint8_t rx, uint8_t ry)
{
	uint8_t i, rt;
	CurRX = rx;
	CurRY = ry;
	rt = RoomMap[ry][rx];

	for (i = 0; i < MAX_PB; i++) PB[i].active = 0;
	for (i = 0; i < MAX_EB; i++) EB[i].active = 0;
	for (i = 0; i < MAX_EN; i++) En[i].active = 0;
	for (i = 0; i < MAX_DROPS; i++) Drops[i].active = 0;
	for (i = 0; i < MAX_FX; i++) Fx[i].timer = 0;
	for (i = 0; i < MAX_CRATES; i++) Crates[i].hp = 0;

	ChestOpen = 0;
	PortalOpen = 0;
	DoorsLocked = 0;
	WaveLeft = 0;

	/* 房间内掩体木箱/石柱布置 (围绕中央战场对称摆放) */
	if (rt == RTYPE_COMBAT || rt == RTYPE_PORTAL)
	{
		Crates[0].x = 42; Crates[0].y = 18; Crates[0].hp = 3;
		Crates[1].x = 86; Crates[1].y = 18; Crates[1].hp = 3;
		Crates[2].x = 42; Crates[2].y = 46; Crates[2].hp = 3;
		Crates[3].x = 86; Crates[3].y = 46; Crates[3].hp = 3;
	}
	else if (rt == RTYPE_BOSS)
	{
		Crates[0].x = 42; Crates[0].y = 18; Crates[0].hp = 255;	/* 石柱挡 Boss 弹幕! */
		Crates[1].x = 42; Crates[1].y = 46; Crates[1].hp = 255;
	}

	if (!RoomCleared[ry][rx])
	{
		if (rt == RTYPE_COMBAT)
		{
			DoorsLocked = 1;
			WaveLeft = 1;		/* 清完第1波再刷第2波 */
			SpawnWave(0);
		}
		else if (rt == RTYPE_PORTAL)
		{
			DoorsLocked = 1;
			WaveLeft = 0;
			SpawnWave(0);
		}
		else if (rt == RTYPE_BOSS)
		{
			DoorsLocked = 1;
			WaveLeft = 0;
			SpawnWave(1);
			SetToast("BOSS FIGHT!");
		}
		else if (rt == RTYPE_CHEST)
		{
			RoomCleared[ry][rx] = 1;
		}
	}
	else
	{
		if (rt == RTYPE_PORTAL || rt == RTYPE_BOSS) PortalOpen = 1;
		if (rt == RTYPE_CHEST) ChestOpen = 1;
	}
}

static void InitFloor(uint8_t fl)
{
	uint8_t r, c;
	FloorNum = fl;
	for (r = 0; r < 3; r++)
	{
		for (c = 0; c < 3; c++)
		{
			RoomMap[r][c] = RTYPE_NONE;
			RoomCleared[r][c] = 0;
		}
	}

	/* 经典 5~6 房间连通地牢布局 */
	RoomMap[1][1] = RTYPE_START;  RoomCleared[1][1] = 1;
	RoomMap[1][0] = RTYPE_CHEST;						/* 左: 宝箱房 */
	RoomMap[1][2] = RTYPE_COMBAT;						/* 右: 战斗房 */
	RoomMap[0][1] = RTYPE_COMBAT;						/* 上: 战斗房 */
	RoomMap[2][1] = RTYPE_COMBAT;						/* 下: 战斗房 */
	if (fl >= 5)
	{
		RoomMap[0][2] = RTYPE_BOSS;						/* 1-5 右上: Boss 房! */
	}
	else
	{
		RoomMap[0][2] = RTYPE_PORTAL;					/* 右上: 传送门房 */
	}

	Px = (int16_t)(RM_CX << 2);
	Py = (int16_t)(RM_CY << 2);
	EnterRoom(1, 1);
	if (fl == 1) SetToast("FLOOR 1-1");
	else if (fl == 2) SetToast("FLOOR 1-2");
	else if (fl == 3) SetToast("FLOOR 1-3");
	else if (fl == 4) SetToast("FLOOR 1-4");
	else SetToast("1-5 BOSS!");
}

void PixNinja_Init(void)
{
	SkRng = (uint16_t)(TIM2->CNT ^ 0xA573);
	SkState = SK_PLAY;
	Hp = 5; MaxHp = 5;
	Armor = 5; MaxArmor = 5;
	ArmorRegenT = 0;
	Energy = 120; MaxEnergy = 120;
	CurWpn = WPN_PISTOL;
	FaceX = 1; FaceY = 0;
	AimDx = 16; AimDy = 0;
	LockIdx = -1;
	FireCd = 0;
	SlashT = 0;
	SkillT = 0;
	SkillCd = 0;
	InvT = 20;
	PickupCd = 0;
	SkScore = 0;
	PrevKey = 0;
	Tick = 0;
	ToastT = 0;
	(void)Encoder_CheckButtonClick();
	InitFloor(1);
}

/* ================= 玩家受击 (先扣护盾, 护盾归零再扣血!) ================= */
static void HurtNinja(void)
{
	if (InvT > 0) return;
	InvT = 24;
	ArmorRegenT = 95;			/* 受击后 3 秒无伤自动回盾! */
	AddFx((int16_t)(Px >> 2), (int16_t)(Py >> 2), 0);
	if (Armor > 0)
	{
		Armor--;
	}
	else
	{
		Hp--;
		if (Hp <= 0)
		{
			Hp = 0;
			SkState = SK_OVER;
		}
	}
}

/* ================= 武器开火 (支持骑士双持技能!) ================= */
static void FireOneHand(int16_t ox, int16_t oy, uint8_t wpn)
{
	/* 高速飞行弹道 (约 4.5~6 px/帧，爽快利落!) */
	int8_t vx = (int8_t)((AimDx * 9) >> 3);
	int8_t vy = (int8_t)((AimDy * 9) >> 3);

	if (wpn == WPN_PISTOL)
	{
		SpawnPB(ox, oy, vx, vy, 0, 2);
	}
	else if (wpn == WPN_SMG)
	{
		int8_t jx = (int8_t)((SkRand() % 3) - 1);
		int8_t jy = (int8_t)((SkRand() % 3) - 1);
		SpawnPB(ox, oy, (int8_t)(vx + jx), (int8_t)(vy + jy), 0, 1);
	}
	else if (wpn == WPN_SHOTGUN)
	{
		/* 5发高速扇形散弹 */
		int8_t px = (int8_t)(-AimDy >> 2);
		int8_t py = (int8_t)(AimDx >> 2);
		SpawnPB(ox, oy, vx, vy, 0, 2);
		SpawnPB(ox, oy, (int8_t)(vx + (px >> 1)), (int8_t)(vy + (py >> 1)), 0, 2);
		SpawnPB(ox, oy, (int8_t)(vx - (px >> 1)), (int8_t)(vy - (py >> 1)), 0, 2);
		SpawnPB(ox, oy, (int8_t)(vx + px), (int8_t)(vy + py), 0, 1);
		SpawnPB(ox, oy, (int8_t)(vx - px), (int8_t)(vy - py), 0, 1);
	}
	else if (wpn == WPN_LASER)
	{
		SpawnPB(ox, oy, (int8_t)((AimDx * 3) >> 1), (int8_t)((AimDy * 3) >> 1), 1, 4);
	}
	else if (wpn == WPN_ROCKET)
	{
		SpawnPB(ox, oy, (int8_t)((AimDx * 3) >> 2), (int8_t)((AimDy * 3) >> 2), 2, 6);
	}
	else if (wpn == WPN_SWORD)
	{
		/* 近战圣剑斩击: 劈碎前方所有敌弹 + 重创近身敌怪! */
		uint8_t i;
		int16_t sx = (int16_t)((Px >> 2) + (AimDx >> 1));
		int16_t sy = (int16_t)((Py >> 2) + (AimDy >> 1));
		SlashT = 6;
		for (i = 0; i < MAX_EB; i++)
		{
			int16_t dx, dy;
			if (!EB[i].active) continue;
			dx = (int16_t)((EB[i].x >> 2) - sx); if (dx < 0) dx = -dx;
			dy = (int16_t)((EB[i].y >> 2) - sy); if (dy < 0) dy = -dy;
			if (dx <= 11 && dy <= 11)
			{
				EB[i].active = 0;
				AddFx((int16_t)(EB[i].x >> 2), (int16_t)(EB[i].y >> 2), 0);
			}
		}
		for (i = 0; i < MAX_EN; i++)
		{
			int16_t dx, dy;
			if (!En[i].active) continue;
			dx = (int16_t)((En[i].x >> 2) - sx); if (dx < 0) dx = -dx;
			dy = (int16_t)((En[i].y >> 2) - sy); if (dy < 0) dy = -dy;
			if (dx <= 12 && dy <= 12)
			{
				En[i].hp -= 4;
				AddFx((int16_t)(En[i].x >> 2), (int16_t)(En[i].y >> 2), 0);
			}
		}
	}
}

static void NinjaFire(void)
{
	static const uint8_t WpnCost[6] = { 0, 1, 2, 2, 0, 4 };
	static const uint8_t WpnCd[6]   = { 3, 1, 5, 5, 4, 8 };
	uint8_t w = CurWpn;
	uint8_t cost = WpnCost[w];

	/* 蓝量不足时自动切回 0 蓝手枪保底 */
	if (Energy < (int16_t)cost)
	{
		w = WPN_PISTOL;
		cost = 0;
	}
	Energy -= (int16_t)cost;
	FireCd = WpnCd[w];

	FireOneHand(Px, Py, w);
	/* 骑士双持技能激活: 第二只手同步开火! */
	if (SkillT > 0)
	{
		FireOneHand((int16_t)(Px - (AimDy >> 1)), (int16_t)(Py + (AimDx >> 1)), w);
	}
}

/* ================= 火箭范围爆炸 ================= */
static void RocketSplash(int16_t cx, int16_t cy)
{
	uint8_t i;
	AddFx(cx, cy, 1);
	for (i = 0; i < MAX_EN; i++)
	{
		int16_t dx, dy;
		if (!En[i].active) continue;
		dx = (int16_t)((En[i].x >> 2) - cx); if (dx < 0) dx = -dx;
		dy = (int16_t)((En[i].y >> 2) - cy); if (dy < 0) dy = -dy;
		if (dx <= 16 && dy <= 16) En[i].hp -= 4;
	}
}

/* ================= 击杀敌怪 & 房间解锁检测 ================= */
static void CheckEnemyDeaths(void)
{
	uint8_t i, aliveCnt = 0;
	for (i = 0; i < MAX_EN; i++)
	{
		if (!En[i].active) continue;
		if (En[i].hp <= 0)
		{
			int16_t ex = (int16_t)(En[i].x >> 2);
			int16_t ey = (int16_t)(En[i].y >> 2);
			En[i].active = 0;
			AddFx(ex, ey, (uint8_t)(En[i].type == EN_BOSS));
			SkScore += (En[i].type == EN_BOSS) ? 1000 : 100;
			/* 掉落蓝球或红药水 */
			if ((SkRand() % 4) == 0)
			{
				SpawnDrop(ex, ey, DROP_HEAL, 0);
			}
			else
			{
				SpawnDrop(ex, ey, DROP_ENERGY, 0);
			}
		}
		else
		{
			aliveCnt++;
		}
	}

	if (DoorsLocked && aliveCnt == 0)
	{
		if (WaveLeft > 0)
		{
			WaveLeft--;
			SpawnWave(0);
		}
		else
		{
			uint8_t rt = RoomMap[CurRY][CurRX];
			DoorsLocked = 0;
			RoomCleared[CurRY][CurRX] = 1;
			if (rt == RTYPE_PORTAL || rt == RTYPE_BOSS)
			{
				PortalOpen = 1;
				SetToast((rt == RTYPE_BOSS) ? "BOSS CLEAR!" : "PORTAL OPEN!");
			}
			else
			{
				/* 清房奖励掉落 */
				SpawnDrop(RM_CX, RM_CY, DROP_ENERGY, 0);
				SetToast("ROOM CLEAR!");
			}
		}
	}
}

/* ================= 主逻辑更新 ================= */
static void StepPixNinja(uint8_t key, uint8_t swClick)
{
	uint8_t i, j;
	int16_t nx, ny, px, py;

	if (InvT > 0) InvT--;
	if (FireCd > 0) FireCd--;
	if (SlashT > 0) SlashT--;
	if (PickupCd > 0) PickupCd--;
	if (ToastT > 0) ToastT--;
	if (SkillT > 0) SkillT--;
	if (SkillCd > 0) SkillCd--;

	/* 护盾自动回复 */
	if (Armor < MaxArmor)
	{
		if (ArmorRegenT > 0) ArmorRegenT--;
		else
		{
			Armor++;
			ArmorRegenT = 40;
		}
	}

	/* 1. 八方向自由移动 + 掩体碰撞 */
	nx = Px; ny = Py;
	if (key & KEY_LEFT)  { nx -= 7; FaceX = -1; }
	if (key & KEY_RIGHT) { nx += 7; FaceX =  1; }
	if (key & KEY_UP)    { ny -= 7; FaceY = -1; }
	if (key & KEY_DOWN)  { ny += 7; FaceY =  1; }
	if ((key & (KEY_LEFT | KEY_RIGHT)) && !(key & (KEY_UP | KEY_DOWN))) FaceY = 0;
	if ((key & (KEY_UP | KEY_DOWN)) && !(key & (KEY_LEFT | KEY_RIGHT))) FaceX = 0;

	/* 检测房间门切换 (仅未锁门时可穿过) */
	px = (int16_t)(nx >> 2);
	py = (int16_t)(ny >> 2);
	if (!DoorsLocked)
	{
		if (px <= RM_L + 2 && py >= 25 && py <= 39 && CurRX > 0 && RoomMap[CurRY][CurRX - 1])
		{
			Px = (int16_t)((RM_R - 6) << 2); Py = (int16_t)(RM_CY << 2);
			EnterRoom((uint8_t)(CurRX - 1), CurRY);
			return;
		}
		if (px >= RM_R - 2 && py >= 25 && py <= 39 && CurRX < 2 && RoomMap[CurRY][CurRX + 1])
		{
			Px = (int16_t)((RM_L + 6) << 2); Py = (int16_t)(RM_CY << 2);
			EnterRoom((uint8_t)(CurRX + 1), CurRY);
			return;
		}
		if (py <= RM_T + 2 && px >= 55 && px <= 73 && CurRY > 0 && RoomMap[CurRY - 1][CurRX])
		{
			Px = (int16_t)(RM_CX << 2); Py = (int16_t)((RM_B - 6) << 2);
			EnterRoom(CurRX, (uint8_t)(CurRY - 1));
			return;
		}
		if (py >= RM_B - 2 && px >= 55 && px <= 73 && CurRY < 2 && RoomMap[CurRY + 1][CurRX])
		{
			Px = (int16_t)(RM_CX << 2); Py = (int16_t)((RM_T + 6) << 2);
			EnterRoom(CurRX, (uint8_t)(CurRY + 1));
			return;
		}
	}

	if (px < RM_L + 3) nx = (int16_t)((RM_L + 3) << 2);
	if (px > RM_R - 3) nx = (int16_t)((RM_R - 3) << 2);
	if (py < RM_T + 3) ny = (int16_t)((RM_T + 3) << 2);
	if (py > RM_B - 3) ny = (int16_t)((RM_B - 3) << 2);

	/* 掩体阻挡 */
	px = (int16_t)(nx >> 2); py = (int16_t)(ny >> 2);
	for (i = 0; i < MAX_CRATES; i++)
	{
		if (Crates[i].hp == 0) continue;
		if (px + 3 > Crates[i].x - 4 && px - 3 < Crates[i].x + 4 &&
		    py + 3 > Crates[i].y - 4 && py - 3 < Crates[i].y + 4)
		{
			nx = Px; ny = Py;
			break;
		}
	}
	Px = nx; Py = ny;
	px = (int16_t)(Px >> 2); py = (int16_t)(Py >> 2);

	/* 2. 自动锁定最近敌怪 */
	{
		int32_t bestD2 = 99999;
		LockIdx = -1;
		for (i = 0; i < MAX_EN; i++)
		{
			int16_t dx, dy;
			int32_t d2;
			if (!En[i].active) continue;
			dx = (int16_t)((En[i].x >> 2) - px);
			dy = (int16_t)((En[i].y >> 2) - py);
			d2 = (int32_t)dx * dx + (int32_t)dy * dy;
			if (d2 < bestD2)
			{
				bestD2 = d2;
				LockIdx = (int8_t)i;
			}
		}
		if (LockIdx >= 0)
		{
			NormDir((int16_t)((En[LockIdx].x >> 2) - px),
			        (int16_t)((En[LockIdx].y >> 2) - py), &AimDx, &AimDy);
		}
		else
		{
			NormDir(FaceX, FaceY, &AimDx, &AimDy);
		}
	}

	/* 3. 开火 (A 键) & 骑士双持技能 (B 短按或编码器中键 SW!) */
	if ((key & KEY_A) && FireCd == 0)
	{
		NinjaFire();
	}
	if ((((key & KEY_B) && !(PrevKey & KEY_B)) || swClick) && SkillCd == 0)
	{
		SkillT = 130;		/* 约 3.5 秒双持火力全开! */
		SkillCd = 240;
		SetToast("DUAL WIELD!");
	}

	/* 4. 宝箱开启 & 传送门进入 */
	if (RoomMap[CurRY][CurRX] == RTYPE_CHEST && !ChestOpen)
	{
		if (px >= 54 && px <= 74 && py >= 24 && py <= 40)
		{
			uint8_t newWpn = (uint8_t)(1 + (SkRand() % 5));
			if (newWpn == CurWpn) newWpn = (uint8_t)(1 + ((newWpn) % 5));
			ChestOpen = 1;
			SpawnDrop(RM_CX, (int16_t)(RM_CY + 6), DROP_WEAPON, newWpn);
			AddFx(RM_CX, RM_CY, 0);
		}
	}
	if (PortalOpen && px >= 56 && px <= 72 && py >= 24 && py <= 40)
	{
		if (FloorNum >= 5)
		{
			SkState = SK_WIN;
		}
		else
		{
			SkState = SK_FLOOR_NEXT;
			FloorTimer = 28;
		}
		return;
	}

	/* 5. 更新玩家子弹 */
	for (i = 0; i < MAX_PB; i++)
	{
		int16_t bx, by;
		if (!PB[i].active) continue;
		PB[i].x += PB[i].vx;
		PB[i].y += PB[i].vy;
		bx = (int16_t)(PB[i].x >> 2);
		by = (int16_t)(PB[i].y >> 2);
		if (PB[i].life > 0) PB[i].life--;
		if (PB[i].life == 0 || bx <= RM_L || bx >= RM_R || by <= RM_T || by >= RM_B)
		{
			if (PB[i].type == 2) RocketSplash(bx, by);
			PB[i].active = 0;
			continue;
		}
		/* 击中掩体木箱 */
		for (j = 0; j < MAX_CRATES; j++)
		{
			if (Crates[j].hp == 0) continue;
			if (bx >= Crates[j].x - 4 && bx <= Crates[j].x + 4 &&
			    by >= Crates[j].y - 4 && by <= Crates[j].y + 4)
			{
				if (PB[i].type == 2) RocketSplash(bx, by);
				if (PB[i].type != 1) PB[i].active = 0;
				if (Crates[j].hp != 255)
				{
					Crates[j].hp--;
					if (Crates[j].hp == 0)
					{
						AddFx(Crates[j].x, Crates[j].y, 0);
						SpawnDrop(Crates[j].x, Crates[j].y, DROP_ENERGY, 0);
					}
				}
				break;
			}
		}
		if (!PB[i].active) continue;
		/* 击中敌怪 */
		for (j = 0; j < MAX_EN; j++)
		{
			int16_t ex, ey, er;
			if (!En[j].active) continue;
			ex = (int16_t)(En[j].x >> 2);
			ey = (int16_t)(En[j].y >> 2);
			er = (En[j].type == EN_BOSS) ? 8 : 4;
			if (bx >= ex - er && bx <= ex + er && by >= ey - er && by <= ey + er)
			{
				En[j].hp -= (int16_t)PB[i].dmg;
				if (PB[i].type == 2) RocketSplash(bx, by);
				if (PB[i].type != 1) PB[i].active = 0;
				AddFx(bx, by, 0);
				break;
			}
		}
	}

	/* 6. 更新敌怪 AI */
	for (i = 0; i < MAX_EN; i++)
	{
		int16_t ex, ey;
		int8_t dx, dy;
		if (!En[i].active) continue;
		ex = (int16_t)(En[i].x >> 2);
		ey = (int16_t)(En[i].y >> 2);
		En[i].aiT++;

		if (En[i].type == EN_GOBLIN)
		{
			NormDir((int16_t)(px - ex), (int16_t)(py - ey), &dx, &dy);
			if ((Tick & 1) == 0)
			{
				En[i].x += (int8_t)(dx >> 3);
				En[i].y += (int8_t)(dy >> 3);
			}
			if (En[i].cd > 0) En[i].cd--;
			else
			{
				SpawnEB(En[i].x, En[i].y, (int8_t)(dx >> 2), (int8_t)(dy >> 2));
				En[i].cd = 42;
			}
		}
		else if (En[i].type == EN_BOAR)
		{
			if ((En[i].aiT % 45) == 0)
			{
				NormDir((int16_t)(px - ex), (int16_t)(py - ey), &dx, &dy);
				En[i].vx = (int8_t)(dx >> 2);
				En[i].vy = (int8_t)(dy >> 2);
			}
			En[i].x += En[i].vx;
			En[i].y += En[i].vy;
		}
		else if (En[i].type == EN_SHAMAN)
		{
			if (En[i].cd > 0) En[i].cd--;
			else
			{
				NormDir((int16_t)(px - ex), (int16_t)(py - ey), &dx, &dy);
				SpawnEB(En[i].x, En[i].y, (int8_t)(dx >> 2), (int8_t)(dy >> 2));
				SpawnEB(En[i].x, En[i].y, (int8_t)((dx - dy) >> 3), (int8_t)((dy + dx) >> 3));
				SpawnEB(En[i].x, En[i].y, (int8_t)((dx + dy) >> 3), (int8_t)((dy - dx) >> 3));
				En[i].cd = 48;
			}
		}
		else if (En[i].type == EN_BOSS)
		{
			/* 1-5 关底 Boss: 移动 + 8方向环形弹幕 + 瞄准扇形弹! */
			NormDir((int16_t)(px - ex), (int16_t)(py - ey), &dx, &dy);
			if ((Tick % 3) == 0)
			{
				En[i].x += (int8_t)(dx >> 3);
				En[i].y += (int8_t)(dy >> 3);
			}
			if (En[i].cd > 0) En[i].cd--;
			else
			{
				if ((En[i].aiT & 32) == 0)
				{
					/* 经典 8 向环形弹幕! */
					SpawnEB(En[i].x, En[i].y,  4,  0); SpawnEB(En[i].x, En[i].y, -4,  0);
					SpawnEB(En[i].x, En[i].y,  0,  4); SpawnEB(En[i].x, En[i].y,  0, -4);
					SpawnEB(En[i].x, En[i].y,  3,  3); SpawnEB(En[i].x, En[i].y, -3,  3);
					SpawnEB(En[i].x, En[i].y,  3, -3); SpawnEB(En[i].x, En[i].y, -3, -3);
				}
				else
				{
					SpawnEB(En[i].x, En[i].y, (int8_t)(dx >> 2), (int8_t)(dy >> 2));
					SpawnEB(En[i].x, En[i].y, (int8_t)((dx - dy) >> 2), (int8_t)((dy + dx) >> 2));
					SpawnEB(En[i].x, En[i].y, (int8_t)((dx + dy) >> 2), (int8_t)((dy - dx) >> 2));
				}
				En[i].cd = 32;
			}
		}

		/* 限制敌怪在房间内 */
		if ((En[i].x >> 2) < RM_L + 5) En[i].x = (int16_t)((RM_L + 5) << 2);
		if ((En[i].x >> 2) > RM_R - 5) En[i].x = (int16_t)((RM_R - 5) << 2);
		if ((En[i].y >> 2) < RM_T + 5) En[i].y = (int16_t)((RM_T + 5) << 2);
		if ((En[i].y >> 2) > RM_B - 5) En[i].y = (int16_t)((RM_B - 5) << 2);

		/* 接触伤害 */
		ex = (int16_t)(En[i].x >> 2); ey = (int16_t)(En[i].y >> 2);
		if (px + 4 > ex - 4 && px - 4 < ex + 4 && py + 4 > ey - 4 && py - 4 < ey + 4)
		{
			HurtNinja();
		}
	}

	CheckEnemyDeaths();

	/* 7. 更新敌方弹幕 */
	for (i = 0; i < MAX_EB; i++)
	{
		int16_t bx, by;
		if (!EB[i].active) continue;
		EB[i].x += EB[i].vx;
		EB[i].y += EB[i].vy;
		bx = (int16_t)(EB[i].x >> 2);
		by = (int16_t)(EB[i].y >> 2);
		if (bx <= RM_L || bx >= RM_R || by <= RM_T || by >= RM_B)
		{
			EB[i].active = 0;
			continue;
		}
		for (j = 0; j < MAX_CRATES; j++)
		{
			if (Crates[j].hp == 0) continue;
			if (bx >= Crates[j].x - 4 && bx <= Crates[j].x + 4 &&
			    by >= Crates[j].y - 4 && by <= Crates[j].y + 4)
			{
				EB[i].active = 0;
				break;
			}
		}
		if (!EB[i].active) continue;
		if (bx >= px - 3 && bx <= px + 3 && by >= py - 3 && by <= py + 3)
		{
			EB[i].active = 0;
			HurtNinja();
		}
	}

	/* 8. 掉落物吸附与拾取 */
	for (i = 0; i < MAX_DROPS; i++)
	{
		int16_t dx, dy;
		if (!Drops[i].active) continue;
		dx = px - Drops[i].x;
		dy = py - Drops[i].y;
		if (Drops[i].type == DROP_ENERGY && dx > -20 && dx < 20 && dy > -20 && dy < 20)
		{
			if (dx > 0) Drops[i].x += 2; else if (dx < 0) Drops[i].x -= 2;
			if (dy > 0) Drops[i].y += 2; else if (dy < 0) Drops[i].y -= 2;
		}
		if (dx >= -6 && dx <= 6 && dy >= -6 && dy <= 6)
		{
			if (Drops[i].type == DROP_ENERGY)
			{
				Energy += 12;
				if (Energy > MaxEnergy) Energy = MaxEnergy;
				Drops[i].active = 0;
			}
			else if (Drops[i].type == DROP_HEAL)
			{
				if (Hp < MaxHp) Hp += 2;
				if (Hp > MaxHp) Hp = MaxHp;
				SetToast("HP +2!");
				Drops[i].active = 0;
			}
			else if (Drops[i].type == DROP_WEAPON && PickupCd == 0)
			{
				uint8_t oldW = CurWpn;
				CurWpn = Drops[i].wpn;
				Drops[i].wpn = oldW;
				PickupCd = 35;
				if (CurWpn == WPN_SMG) SetToast("SMG!");
				else if (CurWpn == WPN_SHOTGUN) SetToast("SHOTGUN!");
				else if (CurWpn == WPN_LASER) SetToast("LASER GUN!");
				else if (CurWpn == WPN_SWORD) SetToast("HOLY SWORD!");
				else if (CurWpn == WPN_ROCKET) SetToast("ROCKET!");
				else SetToast("PISTOL!");
			}
		}
	}

	for (i = 0; i < MAX_FX; i++)
	{
		if (Fx[i].timer > 0) Fx[i].timer--;
	}
}

/* ================= 渲染画面 ================= */
static void Render_PixNinja(void)
{
	uint8_t i, r, c;
	int16_t px = (int16_t)(Px >> 2);
	int16_t py = (int16_t)(Py >> 2);

	OLED_ClearBuf();

	/* 1. 中央地牢房间石墙与四向门洞 (战斗时栅栏锁门!) */
	OLED_DrawRect(RM_L - 2, RM_T - 2, RM_R - RM_L + 5, RM_B - RM_T + 5, 1);
	if (CurRX > 0 && RoomMap[CurRY][CurRX - 1])
	{
		OLED_DrawVLine(RM_L - 2, 26, 38, DoorsLocked ? (Tick & 1) : 0);
	}
	if (CurRX < 2 && RoomMap[CurRY][CurRX + 1])
	{
		OLED_DrawVLine(RM_R + 2, 26, 38, DoorsLocked ? (Tick & 1) : 0);
	}
	if (CurRY > 0 && RoomMap[CurRY - 1][CurRX])
	{
		OLED_DrawHLine(56, 72, RM_T - 2, DoorsLocked ? (Tick & 1) : 0);
	}
	if (CurRY < 2 && RoomMap[CurRY + 1][CurRX])
	{
		OLED_DrawHLine(56, 72, RM_B + 2, DoorsLocked ? (Tick & 1) : 0);
	}

	/* 2. 宝箱房宝箱 / 漩涡传送门 */
	if (RoomMap[CurRY][CurRX] == RTYPE_CHEST)
	{
		OLED_DrawRect(RM_CX - 5, RM_CY - 4, 10, 7, 1);
		if (!ChestOpen)
		{
			OLED_DrawHLine(RM_CX - 5, RM_CX + 4, RM_CY - 1, 1);
			OLED_DrawPixel(RM_CX, RM_CY - 1, 0);
		}
	}
	if (PortalOpen)
	{
		int16_t pr = (int16_t)(4 + ((Tick >> 2) & 2));
		OLED_DrawRect(RM_CX - pr, RM_CY - pr, (int16_t)(pr * 2), (int16_t)(pr * 2), 1);
		OLED_DrawRect(RM_CX - 2, RM_CY - 2, 4, 4, (Tick & 2) ? 1 : 0);
	}

	/* 3. 掩体木箱/石柱 */
	for (i = 0; i < MAX_CRATES; i++)
	{
		if (Crates[i].hp == 0) continue;
		if (Crates[i].hp == 255)
		{
			OLED_FillRect(Crates[i].x - 4, Crates[i].y - 4, 9, 9, 1);
			OLED_DrawRect(Crates[i].x - 2, Crates[i].y - 2, 5, 5, 0);
		}
		else
		{
			OLED_DrawRect(Crates[i].x - 4, Crates[i].y - 4, 9, 9, 1);
			OLED_DrawHLine(Crates[i].x - 3, Crates[i].x + 3, Crates[i].y, 1);
		}
	}

	/* 4. 掉落物 (蓝球 / 红药水 / 武器箱) */
	for (i = 0; i < MAX_DROPS; i++)
	{
		if (!Drops[i].active) continue;
		if (Drops[i].type == DROP_ENERGY)
		{
			OLED_DrawPixel(Drops[i].x, Drops[i].y, 1);
			OLED_DrawPixel(Drops[i].x + 1, Drops[i].y, 1);
			OLED_DrawPixel(Drops[i].x, Drops[i].y + 1, 1);
		}
		else if (Drops[i].type == DROP_HEAL)
		{
			OLED_DrawHLine(Drops[i].x - 2, Drops[i].x + 2, Drops[i].y, 1);
			OLED_DrawVLine(Drops[i].x, Drops[i].y - 2, Drops[i].y + 2, 1);
		}
		else
		{
			char wc = (Drops[i].wpn == WPN_SMG) ? 'M' :
			          ((Drops[i].wpn == WPN_SHOTGUN) ? 'S' :
			          ((Drops[i].wpn == WPN_LASER) ? 'L' :
			          ((Drops[i].wpn == WPN_SWORD) ? 'K' :
			          ((Drops[i].wpn == WPN_ROCKET) ? 'R' : 'P'))));
			OLED_FillRect(Drops[i].x - 3, Drops[i].y - 4, 7, 9, 1);
			OLED_DrawChar5x7(Drops[i].x - 2, Drops[i].y - 3, wc, 0);
		}
	}

	/* 5. 敌怪 & 自动锁定准星 */
	for (i = 0; i < MAX_EN; i++)
	{
		int16_t ex, ey;
		if (!En[i].active) continue;
		ex = (int16_t)(En[i].x >> 2);
		ey = (int16_t)(En[i].y >> 2);
		if (En[i].type == EN_BOSS)
		{
			OLED_FillRect(ex - 7, ey - 7, 15, 15, 1);
			OLED_FillRect(ex - 4, ey - 4, 3, 3, 0);
			OLED_FillRect(ex + 2, ey - 4, 3, 3, 0);
			OLED_DrawHLine(ex - 4, ex + 4, ey + 3, 0);
			/* Boss 顶部血条 (中央战场内) */
			OLED_DrawRect(32, 4, 64, 4, 1);
			OLED_FillRect(33, 5, (int16_t)((En[i].hp * 62) / En[i].maxHp), 2, 1);
		}
		else if (En[i].type == EN_BOAR)
		{
			OLED_FillRect(ex - 4, ey - 2, 9, 5, 1);
			OLED_DrawPixel(ex - 2, ey - 1, 0);
			OLED_DrawPixel(ex + 2, ey - 1, 0);
		}
		else if (En[i].type == EN_SHAMAN)
		{
			OLED_DrawRect(ex - 3, ey - 4, 7, 8, 1);
			OLED_DrawHLine(ex - 4, ex + 4, ey - 4, 1);
			OLED_DrawPixel(ex, ey - 1, 1);
		}
		else
		{
			OLED_FillRect(ex - 3, ey - 3, 7, 6, 1);
			OLED_DrawPixel(ex - 1, ey - 1, 0);
			OLED_DrawPixel(ex + 1, ey - 1, 0);
		}

		/* 当前自动锁定的目标画出四角准星! */
		if ((int8_t)i == LockIdx)
		{
			int16_t r0 = (En[i].type == EN_BOSS) ? 9 : 6;
			OLED_DrawPixel(ex - r0, ey - r0, 1);
			OLED_DrawPixel(ex + r0, ey - r0, 1);
			OLED_DrawPixel(ex - r0, ey + r0, 1);
			OLED_DrawPixel(ex + r0, ey + r0, 1);
		}
	}

	/* 6. 玩家与敌方弹幕 */
	for (i = 0; i < MAX_PB; i++)
	{
		int16_t bx, by;
		if (!PB[i].active) continue;
		bx = (int16_t)(PB[i].x >> 2);
		by = (int16_t)(PB[i].y >> 2);
		if (PB[i].type == 1)
		{
			OLED_DrawHLine(bx - 3, bx + 3, by, 1);
			OLED_DrawVLine(bx, by - 1, by + 1, 1);
		}
		else if (PB[i].type == 2)
		{
			OLED_FillRect(bx - 1, by - 1, 3, 3, 1);
		}
		else
		{
			OLED_FillRect(bx, by, 2, 2, 1);
		}
	}
	for (i = 0; i < MAX_EB; i++)
	{
		int16_t bx, by;
		if (!EB[i].active) continue;
		bx = (int16_t)(EB[i].x >> 2);
		by = (int16_t)(EB[i].y >> 2);
		OLED_DrawRect(bx - 1, by - 1, 3, 3, 1);
	}

	/* 7. 圣剑斩击弧光 */
	if (SlashT > 0)
	{
		int16_t sx = (int16_t)(px + (AimDx >> 1));
		int16_t sy = (int16_t)(py + (AimDy >> 1));
		OLED_DrawRect(sx - 5, sy - 5, 11, 11, 1);
	}

	/* 8. 像素忍者主角 (带头带 + 双持光环 + 瞄准枪口!) */
	if (InvT == 0 || (Tick & 2))
	{
		OLED_FillRect(px - 3, py - 4, 7, 4, 1);		/* 骑士头盔 */
		OLED_DrawHLine(px - 2, px + 2, py - 2, 0);	/* 面罩眼缝 */
		OLED_DrawRect(px - 2, py, 5, 4, 1);			/* 铠甲身体 */
		/* 手持武器指向锁定目标 */
		OLED_DrawPixel((int16_t)(px + (AimDx >> 2)), (int16_t)(py + (AimDy >> 2)), 1);
		OLED_DrawPixel((int16_t)(px + (AimDx >> 1)), (int16_t)(py + (AimDy >> 1)), 1);
		if (SkillT > 0)
		{
			/* 双持技能闪烁斗气外框! */
			if (Tick & 1) OLED_DrawRect(px - 5, py - 6, 11, 12, 1);
		}
	}

	/* 9. 爆炸特效 */
	for (i = 0; i < MAX_FX; i++)
	{
		int16_t rad;
		if (Fx[i].timer == 0) continue;
		rad = (int16_t)((Fx[i].big ? 9 : 6) - Fx[i].timer);
		OLED_DrawPixel(Fx[i].x - rad, Fx[i].y - rad, 1);
		OLED_DrawPixel(Fx[i].x + rad, Fx[i].y - rad, 1);
		OLED_DrawPixel(Fx[i].x - rad, Fx[i].y + rad, 1);
		OLED_DrawPixel(Fx[i].x + rad, Fx[i].y + rad, 1);
	}

	/* 提示浮窗 (居中于中央战场顶部) */
	if (ToastT > 0)
	{
		OLED_FillRect(30, 5, 68, 9, 0);
		OLED_DrawRect(30, 5, 68, 9, 1);
		OLED_DrawString5x7(33, 6, Toast, 1);
	}

	/* 10. 左侧状态栏 (x=0..22): 生命值 HP / 护盾 AR / 蓝量 MP + 实时进度条 */
	{
		int16_t hpW = (MaxHp > 0) ? (int16_t)((Hp * 18) / MaxHp) : 0;
		int16_t arW = (MaxArmor > 0) ? (int16_t)((Armor * 18) / MaxArmor) : 0;
		int16_t enW = (MaxEnergy > 0) ? (int16_t)((Energy * 18) / MaxEnergy) : 0;
		const char *wpnTag;

		OLED_FillRect(0, 0, 23, 64, 0);
		/* 生命值 */
		OLED_DrawString5x7(1, 2, "HP", 1);
		OLED_DrawNum5x7(15, 2, (uint32_t)Hp, 1, 1);
		OLED_DrawRect(1, 11, 20, 4, 1);
		if (hpW > 0) OLED_FillRect(2, 12, hpW, 2, 1);

		/* 护盾值 */
		OLED_DrawString5x7(1, 20, "AR", 1);
		OLED_DrawNum5x7(15, 20, (uint32_t)Armor, 1, 1);
		OLED_DrawRect(1, 29, 20, 4, 1);
		if (arW > 0) OLED_FillRect(2, 30, arW, 2, 1);

		/* 蓝量/能量 */
		OLED_DrawString5x7(1, 38, "MP", 1);
		OLED_DrawNum5x7(1, 47, (uint32_t)Energy, 3, 1);
		OLED_DrawRect(1, 56, 20, 4, 1);
		if (enW > 0) OLED_FillRect(2, 57, enW, 2, 1);

		/* 11. 右侧信息栏 (x=105..127): 关卡 / 3x3 实时小地图 / 当前武器 / 技能状态 */
		OLED_FillRect(105, 0, 23, 64, 0);
		OLED_DrawString5x7(107, 2, "1-", 1);
		OLED_DrawNum5x7(119, 2, FloorNum, 1, 1);

		/* 3x3 地牢小地图 */
		OLED_DrawRect(107, 12, 19, 15, 1);
		for (r = 0; r < 3; r++)
		{
			for (c = 0; c < 3; c++)
			{
				int16_t mx = (int16_t)(109 + c * 5);
				int16_t my = (int16_t)(14 + r * 4);
				if (RoomMap[r][c] == RTYPE_NONE) continue;
				if (r == CurRY && c == CurRX)
				{
					OLED_FillRect(mx, my, 4, 3, (Tick & 2) ? 1 : 0);
				}
				else if (RoomCleared[r][c])
				{
					OLED_FillRect(mx, my, 4, 3, 1);
				}
				else
				{
					OLED_DrawRect(mx, my, 4, 3, 1);
				}
			}
		}

		/* 当前武器缩写 */
		if (CurWpn == WPN_SMG) wpnTag = "SMG";
		else if (CurWpn == WPN_SHOTGUN) wpnTag = "SHG";
		else if (CurWpn == WPN_LASER) wpnTag = "LSR";
		else if (CurWpn == WPN_SWORD) wpnTag = "SWD";
		else if (CurWpn == WPN_ROCKET) wpnTag = "RKT";
		else wpnTag = "PST";
		OLED_DrawString5x7(107, 32, wpnTag, 1);

		/* 骑士双持技能状态 */
		if (SkillT > 0)
		{
			if (Tick & 2)
			{
				OLED_FillRect(106, 43, 21, 9, 1);
				OLED_DrawString5x7(108, 44, "2X!", 0);
			}
			else
			{
				OLED_DrawString5x7(108, 44, "2X!", 1);
			}
		}
		else if (SkillCd == 0)
		{
			OLED_DrawRect(106, 43, 21, 9, 1);
			OLED_DrawString5x7(108, 44, "SK!", 1);
		}
		else
		{
			int16_t cdW = (int16_t)(((240 - SkillCd) * 18) / 240);
			if (cdW < 0) cdW = 0;
			if (cdW > 18) cdW = 18;
			OLED_DrawString5x7(108, 43, "CD", 1);
			OLED_DrawRect(107, 52, 20, 4, 1);
			if (cdW > 0) OLED_FillRect(108, 53, cdW, 2, 1);
		}

		/* 房间清空/战斗指示 */
		if (SkillT > 0 || SkillCd == 0)
		{
			OLED_DrawString5x7(107, 55, DoorsLocked ? "FGT" : "CLR", 1);
		}
	}

	if (SkState == SK_WIN || SkState == SK_OVER)
	{
		OLED_FillRect(14, 16, 100, 36, 0);
		OLED_DrawRect(14, 16, 100, 36, 1);
		OLED_DrawString5x7(22, 21, (SkState == SK_WIN) ? "DUNGEON CLEAR" : " GAME  OVER! ", 1);
		OLED_DrawString5x7(24, 31, "SCORE:", 1);
		OLED_DrawNum5x7(62, 31, SkScore, 5, 1);
		OLED_DrawString5x7(18, 41, "A:Retry 1s:Menu", 1);
	}

	ExitHold_DrawBar();
	OLED_Update();
}

/* ================= 主循环 ================= */
uint8_t PixNinja_Loop(void)
{
	uint8_t key, swClick;

	key = Key_GetMask();
	if (ExitHold_Update(key))
	{
		return 1;
	}
	swClick = Encoder_CheckButtonClick();

	Tick++;
	if (SkState == SK_PLAY)
	{
		StepPixNinja(key, swClick);
		Render_PixNinja();
	}
	else if (SkState == SK_FLOOR_NEXT)
	{
		OLED_ClearBuf();
		OLED_DrawRect(0, 0, 128, 64, 1);
		OLED_DrawString5x7(28, 22, "ENTERING 1-", 1);
		OLED_DrawNum5x7(94, 22, (uint32_t)(FloorNum + 1), 1, 1);
		OLED_DrawString5x7(25, 38, "PIXEL NINJA", 1);
		ExitHold_DrawBar();
		OLED_Update();
		if (FloorTimer > 0) FloorTimer--;
		else
		{
			InitFloor((uint8_t)(FloorNum + 1));
			SkState = SK_PLAY;
		}
	}
	else
	{
		Render_PixNinja();
		if (((key & KEY_A) && !(PrevKey & KEY_A)) || swClick)
		{
			Delay_ms(150);
			PixNinja_Init();
		}
	}

	PrevKey = key;
	Delay_ms(26);
	return 0;
}
