#include "PixJump.h"
#include "OLED.h"
#include "ADKey.h"
#include "Delay.h"
#include "GameMenu.h"

/* ================= 常量配置 (原创横版平台跳跃关卡 Stage 1-1) ================= */
#define MR_MAP_W		196
#define MR_MAP_H		9		/* 9行 x 6px = 54px (y=10..63), y=0..9 为顶部 HUD */
#define TILE_SZ			6
#define PLAY_TOP		10

#define MR_PLAY			0
#define MR_BOSS_INTRO	1		/* 进入 Boss 关转场提示 */
#define MR_WIN			2
#define MR_OVER			3

/* 玩家形态 */
#define FORM_SMALL		0		/* 普通形态 (6x6) */
#define FORM_BIG		1		/* 强化形态 (6x11, 可顶碎砖块) */
#define FORM_FIRE		2		/* 烈焰形态 (可发弹跳火球!) */

/* 敌方类型 */
#define EN_CAVITY		0		/* 蛀牙怪 */
#define EN_BUG			1		/* 虫子怪 */
#define EN_SHELL		2		/* 蜷缩虫球 (碰一下踢飞!) */
#define EN_SHELL_RUN	3		/* 高速滚动虫球 (撞飞沿途所有怪!) */

/* 道具类型 */
#define IT_RICE			1		/* 香喷喷米饭 (向右滑行, 遇石柱反弹) */
#define IT_CANDY		2		/* 能量糖果 (获得弹跳攻击!) */
#define IT_STAR			3		/* 无敌星 (弹跳前进) */

#define MAX_ENEMIES		14
#define MAX_ITEMS		4
#define MAX_FIREBALLS	2
#define MAX_FX			6

typedef struct {
	int16_t x, y;		/* 坐标 x4 定点 */
	int8_t  vx, vy;
	uint8_t type;
	uint8_t alive;
	uint8_t squishT;	/* 踩扁停留动画 */
	uint8_t woken;		/* 进入屏幕视野后激活 */
} MrEnemy_t;

typedef struct {
	int16_t x, y;		/* x4 定点 */
	int8_t  vx, vy;
	uint8_t type;
	uint8_t active;
} MrItem_t;

typedef struct {
	int16_t x, y;		/* x4 定点 */
	int8_t  vx, vy;
	uint8_t active;
} MrFire_t;

typedef struct {
	int16_t x, y;		/* 屏幕/世界像素坐标 */
	int8_t  vx, vy;
	uint8_t type;		/* 1=顶出金币动画, 2=碎砖渣 */
	uint8_t timer;
} MrFx_t;

/*
 * 原创横版平台跳跃关卡 Stage 1-1 (196列 x 9行，完全原创地形与节奏设计)
 * 符号说明:
 *   '#' 地面  'S' 实心台阶块  'B' 砖块  '?' 金币+号箱
 *   'M' 米饭/糖果+号箱  '*' 隐藏无敌星砖块
 *   '[' ']' 石柱左/右顶盖  '{' '}' 石柱左/右柱身
 *   'F' 终点旗杆  'C' 终点城堡
 */
static const char * const Stage1_1[MR_MAP_H] = {
	"                                                                                                                                                                                                    ",
	"                                                                                                                                                                                                    ",
	"              ?                                                             BBBB?B                        ???                                                                    S                  ",
	"                                           BB?BB                                                                                                                                SS                  ",
	"                                                                                                                                                                               SSS                  ",
	"            B?M?B                                             ??      B?MB                      B * B    B?B?B                              S  S        B??B                  SSSS       CCCCC      ",
	"                                       []           []                               BB                                             S      SS  SS                 []         SSSSS       CCCCC      ",
	"                            []         {}           {}                                                                []            S     SSS  SSS                {}        SSSSSS       CC CC      ",
	"##############################################################   ####################   #####################################################  #####################################################"
};

/* ================= 游戏状态 ================= */
static uint8_t   MrMap[MR_MAP_H][MR_MAP_W];
static MrEnemy_t MrEn[MAX_ENEMIES];
static MrItem_t  MrItems[MAX_ITEMS];
static MrFire_t  MrFires[MAX_FIREBALLS];
static MrFx_t    MrFx[MAX_FX];

static int16_t  MrX, MrY;			/* 脚底位置基准 (左上角 x4 定点) */
static int16_t  MrVx, MrVy;
static uint8_t  MrDir;				/* 0=右, 1=左 */
static uint8_t  MrForm;				/* FORM_SMALL / BIG / FIRE */
static uint8_t  MrOnGnd;
static uint8_t  MrJumpHold;			/* 可变跳跃高度计数 */
static uint8_t  MrJumpCount;		/* 已跳次数 (支持二连跳: 0/1/2) */
static uint8_t  MrDive;				/* 空中按 A 加速下滑踩爆状态 */
static int16_t  MrBlastX, MrBlastY;	/* 落地爆炸冲击波中心 (世界像素) */
static uint8_t  MrBlastT;			/* 落地爆炸冲击波计时 */
static uint8_t  MrInvT;				/* 受伤闪烁无敌 */
static uint16_t MrStarT;			/* 无敌星倒计时 */
static int16_t  MrCamX;
static uint16_t MrScore;
static uint8_t  MrCoins;
static uint16_t MrTime;
static uint8_t  MrTimeDiv;
static uint8_t  MrLives;
static uint8_t  MrState;
static uint8_t  MrStage;			/* 0=主关卡 1-1, 1=Boss 决战关 */
static uint8_t  MrIntroT;			/* Boss 关转场计时 */
static uint8_t  MrPrevKey;
static uint8_t  MrTick;
static uint8_t  MrBumpC, MrBumpR, MrBumpT;

/* Boss 关大怪状态 (16x16, 会跳跃并不断抛掷小怪物!) */
static int16_t  BossX, BossY;		/* x4 定点 */
static int8_t   BossVx, BossVy;
static int8_t   BossHp, BossMaxHp;
static uint8_t  BossThrowCd;
static uint8_t  BossThrowAnim;
static uint8_t  BossJumpCd;
static uint8_t  BossHitT;
static uint8_t  BossActive;

/* ================= 地图与碰撞辅助 ================= */
static uint8_t IsSolid(uint8_t t)
{
	return (t == '#' || t == 'S' || t == 'B' || t == '?' || t == 'M' ||
	        t == '*' || t == 'U' || t == '[' || t == ']' || t == '{' || t == '}') ? 1 : 0;
}

static uint8_t GetTile(int16_t px, int16_t py)
{
	int16_t c, r;
	if (px < 0) return '#';
	c = (int16_t)(px / TILE_SZ);
	if (c >= MR_MAP_W) return '#';
	if (py < PLAY_TOP) return ' ';
	r = (int16_t)((py - PLAY_TOP) / TILE_SZ);
	if (r < 0 || r >= MR_MAP_H) return ' ';
	return MrMap[r][c];
}

static int16_t PlayerH(void)
{
	return (MrForm == FORM_SMALL) ? 6 : 11;
}

static void AddFx(int16_t x, int16_t y, int8_t vx, int8_t vy, uint8_t type, uint8_t t)
{
	uint8_t i;
	for (i = 0; i < MAX_FX; i++)
	{
		if (MrFx[i].timer == 0)
		{
			MrFx[i].x = x;
			MrFx[i].y = y;
			MrFx[i].vx = vx;
			MrFx[i].vy = vy;
			MrFx[i].type = type;
			MrFx[i].timer = t;
			return;
		}
	}
}

static void SpawnItem(int16_t col, int16_t row, uint8_t type)
{
	uint8_t i;
	for (i = 0; i < MAX_ITEMS; i++)
	{
		if (!MrItems[i].active)
		{
			MrItems[i].active = 1;
			MrItems[i].type = type;
			MrItems[i].x = (int16_t)((col * TILE_SZ) << 2);
			MrItems[i].y = (int16_t)((PLAY_TOP + (row - 1) * TILE_SZ) << 2);
			MrItems[i].vx = (type == IT_CANDY) ? 0 : 4;
			MrItems[i].vy = (type == IT_STAR) ? -14 : 0;
			return;
		}
	}
}

static void ResetLevel(void)
{
	/* 原创关卡敌军分布 (列号, 类型) */
	static const uint8_t EnInit[MAX_ENEMIES][2] = {
		{18, EN_CAVITY}, {34, EN_CAVITY}, {45, EN_CAVITY}, {48, EN_CAVITY},
		{72, EN_CAVITY}, {77, EN_CAVITY}, {94, EN_CAVITY}, {103, EN_BUG},
		{108, EN_CAVITY}, {123, EN_BUG}, {127, EN_CAVITY},
		{130, EN_CAVITY}, {153, EN_CAVITY}, {157, EN_CAVITY}
	};
	uint8_t r, i;
	uint16_t c;

	for (r = 0; r < MR_MAP_H; r++)
	{
		for (c = 0; c < MR_MAP_W; c++)
		{
			MrMap[r][c] = (uint8_t)Stage1_1[r][c];
		}
	}

	for (i = 0; i < MAX_ENEMIES; i++)
	{
		MrEn[i].x = (int16_t)(((int16_t)EnInit[i][0] * TILE_SZ) << 2);
		MrEn[i].y = (int16_t)((PLAY_TOP + 7 * TILE_SZ) << 2);
		MrEn[i].vx = -2;
		MrEn[i].vy = 0;
		MrEn[i].type = EnInit[i][1];
		MrEn[i].alive = 1;
		MrEn[i].squishT = 0;
		MrEn[i].woken = 0;
	}
	for (i = 0; i < MAX_ITEMS; i++) MrItems[i].active = 0;
	for (i = 0; i < MAX_FIREBALLS; i++) MrFires[i].active = 0;
	for (i = 0; i < MAX_FX; i++) MrFx[i].timer = 0;

	MrX = (int16_t)((3 * TILE_SZ) << 2);
	MrY = (int16_t)((PLAY_TOP + 7 * TILE_SZ) << 2);
	MrVx = 0;
	MrVy = 0;
	MrDir = 0;
	MrOnGnd = 1;
	MrJumpHold = 0;
	MrJumpCount = 0;
	MrDive = 0;
	MrBlastT = 0;
	MrInvT = 20;
	MrStarT = 0;
	MrCamX = 0;
	MrTime = 400;
	MrTimeDiv = 0;
	MrStage = 0;
	MrState = MR_PLAY;
	BossActive = 0;
	MrBumpT = 0;
}

/* 初始化 Boss 决战关: 默认已吃米饭+糖果(FORM_FIRE), 大 Boss 会不断扔蛀牙和虫子! */
static void StartBossStage(void)
{
	uint8_t r, i;
	uint16_t c;

	for (r = 0; r < MR_MAP_H; r++)
	{
		for (c = 0; c < MR_MAP_W; c++)
		{
			MrMap[r][c] = ' ';
		}
	}
	/* 单屏 Boss 竞技场 (列 0..21): 实心底板 + 左右封墙 + 2 个跳跃掩体平台 + 1 个补给花箱 */
	for (c = 0; c < 22; c++)
	{
		MrMap[8][c] = '#';
	}
	for (r = 0; r < 8; r++)
	{
		MrMap[r][0] = 'S';
		MrMap[r][21] = 'S';
	}
	MrMap[5][3] = 'M';
	MrMap[5][4] = 'B';
	MrMap[5][5] = 'B';
	MrMap[5][6] = 'B';
	MrMap[5][13] = 'B';
	MrMap[5][14] = 'B';
	MrMap[5][15] = 'B';

	for (i = 0; i < MAX_ENEMIES; i++) MrEn[i].alive = 0;
	for (i = 0; i < MAX_ITEMS; i++) MrItems[i].active = 0;
	for (i = 0; i < MAX_FIREBALLS; i++) MrFires[i].active = 0;
	for (i = 0; i < MAX_FX; i++) MrFx[i].timer = 0;

	/* 默认满状态: 米饭强化 + 糖果能量 (大体型 + 弹跳攻击!) */
	MrForm = FORM_FIRE;
	MrX = (int16_t)((2 * TILE_SZ) << 2);
	MrY = (int16_t)((PLAY_TOP + 8 * TILE_SZ - 11) << 2);
	MrVx = 0;
	MrVy = 0;
	MrDir = 0;
	MrOnGnd = 1;
	MrJumpHold = 0;
	MrJumpCount = 0;
	MrDive = 0;
	MrBlastT = 0;
	MrInvT = 30;
	MrStarT = 0;
	MrCamX = 0;
	MrTime = 180;
	MrTimeDiv = 0;
	MrStage = 1;
	MrState = MR_PLAY;
	MrBumpT = 0;

	BossActive = 1;
	BossX = (int16_t)(96 << 2);
	BossY = (int16_t)((PLAY_TOP + 8 * TILE_SZ - 16) << 2);
	BossVx = -2;
	BossVy = 0;
	BossHp = 18;
	BossMaxHp = 18;
	BossThrowCd = 16;
	BossThrowAnim = 0;
	BossJumpCd = 45;
	BossHitT = 0;
}

static void BossThrowMonster(uint8_t count)
{
	uint8_t i, k;
	uint8_t activeCnt = 0;

	for (i = 0; i < MAX_ENEMIES; i++)
	{
		if (MrEn[i].alive) activeCnt++;
	}

	for (k = 0; k < count; k++)
	{
		int8_t slot = -1;
		/* 场上最多同时存在 10 只 Boss 扔出的小怪，热闹爽快清屏 */
		if (activeCnt >= 10) break;
		for (i = 0; i < MAX_ENEMIES; i++)
		{
			if (!MrEn[i].alive)
			{
				slot = (int8_t)i;
				break;
			}
		}
		if (slot < 0) break;

		MrEn[slot].alive = 1;
		MrEn[slot].woken = 1;
		MrEn[slot].squishT = 0;
		/* 混杂蛀牙与虫子，踩爆/爆炸清怪超爽 */
		MrEn[slot].type = (((MrTick + k) % 3) == 0) ? EN_BUG : EN_CAVITY;
		MrEn[slot].x = (int16_t)(BossX - (4 << 2));
		MrEn[slot].y = (int16_t)(BossY - (2 << 2));
		/* 错开不同抛物线弧度，让小怪散落到整个竞技场 */
		MrEn[slot].vx = (int8_t)(-3 - (int8_t)((MrTick + k * 2) % 6));
		MrEn[slot].vy = (int8_t)(-10 - (int8_t)((MrTick + k * 3) % 7));
		activeCnt++;
	}
	BossThrowAnim = 10;
}

static void DamageBoss(int8_t dmg)
{
	if (!BossActive || BossHitT > 0) return;
	BossHp -= dmg;
	BossHitT = 6;
	MrScore += (uint16_t)(dmg * 150);
	AddFx((int16_t)((BossX >> 2) + 8), (int16_t)((BossY >> 2) + 6), -2, -3, 2, 10);
	AddFx((int16_t)((BossX >> 2) + 8), (int16_t)((BossY >> 2) + 6),  2, -3, 2, 10);
	if (BossHp <= 0)
	{
		BossHp = 0;
		BossActive = 0;
		MrScore += 3000;
		MrState = MR_WIN;
	}
}

void PixJump_Init(void)
{
	MrScore = 0;
	MrCoins = 0;
	MrLives = 3;
	MrForm = FORM_SMALL;
	MrPrevKey = 0;
	MrTick = 0;
	ResetLevel();
}

/* ================= 顶砖块与宝箱交互 ================= */
static void HitHeadTile(int16_t px, int16_t py)
{
	int16_t c = (int16_t)(px / TILE_SZ);
	int16_t r = (int16_t)((py - PLAY_TOP) / TILE_SZ);
	uint8_t t;
	if (c < 0 || c >= MR_MAP_W || r < 0 || r >= MR_MAP_H) return;
	t = MrMap[r][c];

	if (t == '?')
	{
		MrMap[r][c] = 'U';
		MrBumpC = (uint8_t)c; MrBumpR = (uint8_t)r; MrBumpT = 5;
		MrCoins++;
		MrScore += 200;
		AddFx((int16_t)(c * TILE_SZ + 2), (int16_t)(PLAY_TOP + r * TILE_SZ - 4), 0, -2, 1, 10);
	}
	else if (t == 'M')
	{
		MrMap[r][c] = 'U';
		MrBumpC = (uint8_t)c; MrBumpR = (uint8_t)r; MrBumpT = 5;
		SpawnItem(c, r, (MrForm == FORM_SMALL) ? IT_RICE : IT_CANDY);
	}
	else if (t == '*')
	{
		MrMap[r][c] = 'U';
		MrBumpC = (uint8_t)c; MrBumpR = (uint8_t)r; MrBumpT = 5;
		SpawnItem(c, r, IT_STAR);
	}
	else if (t == 'B')
	{
		if (MrForm >= FORM_BIG)
		{
			/* 强化形态顶碎砖块! */
			int16_t bx = (int16_t)(c * TILE_SZ + 2);
			int16_t by = (int16_t)(PLAY_TOP + r * TILE_SZ + 2);
			MrMap[r][c] = ' ';
			MrScore += 50;
			AddFx(bx, by, -2, -3, 2, 10);
			AddFx(bx, by,  2, -3, 2, 10);
		}
		else
		{
			/* 普通形态顶砖块抖动 */
			MrBumpC = (uint8_t)c; MrBumpR = (uint8_t)r; MrBumpT = 5;
		}
	}
}

	/* 踩爆砖块 / 礼盒交互 (空中按 A 加速下滑落地触发) */
static uint8_t SmashFootTile(int16_t px, int16_t py)
{
	int16_t cols[3];
	int16_t r = (int16_t)((py - PLAY_TOP) / TILE_SZ);
	uint8_t k;

	if (r < 0 || r >= MR_MAP_H) return 0;
	cols[0] = (int16_t)((px + 3) / TILE_SZ);
	cols[1] = (int16_t)((px + 1) / TILE_SZ);
	cols[2] = (int16_t)((px + 4) / TILE_SZ);

	for (k = 0; k < 3; k++)
	{
		int16_t c = cols[k];
		uint8_t t;
		if (c < 0 || c >= MR_MAP_W) continue;
		t = MrMap[r][c];
		if (t == 'B' || t == '?' || t == 'M' || t == '*')
		{
			int16_t bx = (int16_t)(c * TILE_SZ + 2);
			int16_t by = (int16_t)(PLAY_TOP + r * TILE_SZ + 2);
			MrMap[r][c] = ' ';
			AddFx(bx, by, -2, -3, 2, 10);
			AddFx(bx, by,  2, -3, 2, 10);
			AddFx(bx, by, -3, -1, 2, 8);
			AddFx(bx, by,  3, -1, 2, 8);
			if (t == '?')
			{
				MrCoins++;
				MrScore += 200;
				AddFx(bx, (int16_t)(by - 4), 0, -2, 1, 10);
			}
			else if (t == 'M')
			{
				SpawnItem(c, r, (MrForm == FORM_SMALL) ? IT_RICE : IT_CANDY);
				MrScore += 100;
			}
			else if (t == '*')
			{
				SpawnItem(c, r, IT_STAR);
				MrScore += 100;
			}
			else
			{
				MrScore += 50;
			}
			return 1;
		}
	}
	return 0;
}

/* 加速下滑落地爆炸: 产生冲击波并对周围怪物与 Boss 造成范围杀伤! */
static void TriggerGroundBlast(int16_t cx, int16_t cy)
{
	uint8_t i;

	MrBlastX = cx;
	MrBlastY = cy;
	MrBlastT = 10;

	AddFx(cx, (int16_t)(cy - 2), -3, -3, 2, 10);
	AddFx(cx, (int16_t)(cy - 2),  3, -3, 2, 10);
	AddFx(cx, (int16_t)(cy - 1), -4, -1, 2, 8);
	AddFx(cx, (int16_t)(cy - 1),  4, -1, 2, 8);

	/* 范围炸飞周围 34px 内的所有怪物 */
	for (i = 0; i < MAX_ENEMIES; i++)
	{
		int16_t ex, ey, dx, dy;
		if (!MrEn[i].alive || MrEn[i].squishT > 0) continue;
		ex = (int16_t)((MrEn[i].x >> 2) + 3);
		ey = (int16_t)((MrEn[i].y >> 2) + 3);
		dx = (ex >= cx) ? (int16_t)(ex - cx) : (int16_t)(cx - ex);
		dy = (ey >= cy) ? (int16_t)(ey - cy) : (int16_t)(cy - ey);
		if (dx <= 34 && dy <= 20)
		{
			MrEn[i].alive = 0;
			MrScore += 250;
			AddFx(ex, ey, -2, -3, 2, 8);
			AddFx(ex, ey,  2, -3, 2, 8);
		}
	}

	/* 若 Boss 在冲击波范围内，同样造成爆炸伤害 */
	if (BossActive)
	{
		int16_t bx = (int16_t)((BossX >> 2) + 8);
		int16_t by = (int16_t)((BossY >> 2) + 8);
		int16_t dx = (bx >= cx) ? (int16_t)(bx - cx) : (int16_t)(cx - bx);
		int16_t dy = (by >= cy) ? (int16_t)(by - cy) : (int16_t)(cy - by);
		if (dx <= 32 && dy <= 22)
		{
			DamageBoss(2);
		}
	}
}

/* 玩家受伤或掉坑 */
static void PlayerHurt(uint8_t instantDie)
{
	if (!instantDie && (MrInvT > 0 || MrStarT > 0)) return;
	if (!instantDie && MrForm > FORM_SMALL)
	{
		/* 强化/烈焰形态降回普通形态 + 无敌闪烁 */
		MrY += (int16_t)(5 << 2);
		MrForm = FORM_SMALL;
		MrInvT = 45;
		return;
	}
	if (MrLives > 1)
	{
		MrLives--;
		if (MrStage == 1)
		{
			StartBossStage();
		}
		else
		{
			MrForm = FORM_SMALL;
			ResetLevel();
		}
	}
	else
	{
		MrLives = 0;
		MrState = MR_OVER;
	}
}

/* ================= 主物理与 AI 更新 ================= */
static void StepHero(uint8_t key)
{
	int16_t px, py, ph, nx, ny;
	uint8_t i, j;

	/* 倒计时 */
	MrTimeDiv++;
	if (MrTimeDiv >= 20)
	{
		MrTimeDiv = 0;
		if (MrTime > 0) MrTime--;
		else { PlayerHurt(1); return; }
	}
	if (MrInvT > 0) MrInvT--;
	if (MrStarT > 0) MrStarT--;
	if (MrBumpT > 0) MrBumpT--;
	if (MrBlastT > 0) MrBlastT--;

	/* 1. 原版惯性左右加速 */
	if (key & KEY_LEFT)
	{
		MrDir = 1;
		if (MrVx > -9) MrVx -= 2;
	}
	else if (key & KEY_RIGHT)
	{
		MrDir = 0;
		if (MrVx < 9) MrVx += 2;
	}
	else
	{
		if (MrVx > 1) MrVx -= 2;
		else if (MrVx < -1) MrVx += 2;
		else MrVx = 0;
	}

	/* 2. 可变高度二连跳 (UP 或 B 均可跳! 空中可再跳一次) */
	if ((key & (KEY_UP | KEY_B)) && !(MrPrevKey & (KEY_UP | KEY_B)))
	{
		if (MrOnGnd)
		{
			MrVy = -23;
			MrOnGnd = 0;
			MrJumpHold = 8;
			MrJumpCount = 1;
			MrDive = 0;
		}
		else if (MrJumpCount < 2)
		{
			int16_t fxX = (int16_t)(MrX >> 2);
			int16_t fxY = (int16_t)((MrY >> 2) + PlayerH());
			MrVy = -21;
			MrJumpHold = 5;
			MrJumpCount = 2;
			MrDive = 0;
			AddFx(fxX, fxY, -1, 1, 2, 5);
			AddFx((int16_t)(fxX + 4), fxY, 1, 1, 2, 5);
		}
	}
	if ((key & (KEY_UP | KEY_B)) && MrJumpHold > 0 && MrVy < 0)
	{
		MrVy -= 1;
		MrJumpHold--;
	}
	else
	{
		MrJumpHold = 0;
	}

	/* 空中按 A 加速下滑踩爆；地面糖果形态按 A 发弹跳火球 */
	if ((key & KEY_A) && !(MrPrevKey & KEY_A))
	{
		if (!MrOnGnd)
		{
			if (!MrDive)
			{
				MrDive = 1;
				MrJumpHold = 0;
				MrVy = 34;
				MrVx >>= 1;
			}
		}
		else if (MrForm == FORM_FIRE)
		{
			for (i = 0; i < MAX_FIREBALLS; i++)
			{
				if (!MrFires[i].active)
				{
					MrFires[i].active = 1;
					MrFires[i].x = MrX + (MrDir ? -8 : 20);
					MrFires[i].y = MrY + 12;
					MrFires[i].vx = MrDir ? -12 : 12;
					MrFires[i].vy = 4;
					break;
				}
			}
		}
	}

	/* 3. 水平碰撞 */
	ph = PlayerH();
	nx = (int16_t)((MrX + MrVx) >> 2);
	py = (int16_t)(MrY >> 2);
	if (MrVx > 0)
	{
		if (!IsSolid(GetTile(nx + 5, py + 1)) && !IsSolid(GetTile(nx + 5, py + ph - 2)) &&
		    !IsSolid(GetTile(nx + 5, py + (ph >> 1))))
		{
			MrX += MrVx;
		}
		else MrVx = 0;
	}
	else if (MrVx < 0)
	{
		if (nx > MrCamX && !IsSolid(GetTile(nx, py + 1)) && !IsSolid(GetTile(nx, py + ph - 2)) &&
		    !IsSolid(GetTile(nx, py + (ph >> 1))))
		{
			MrX += MrVx;
		}
		else MrVx = 0;
	}

	/* 4. 垂直重力 + 落地/踩爆砖块礼盒/顶砖 */
	MrVy += MrDive ? 5 : 3;
	if (MrDive)
	{
		if (MrVy > 36) MrVy = 36;
	}
	else
	{
		if (MrVy > 22) MrVy = 22;
	}
	px = (int16_t)(MrX >> 2);
	ny = (int16_t)((MrY + MrVy) >> 2);

	if (MrVy > 0)
	{
		int16_t startY = (int16_t)(MrY >> 2);
		int16_t endY = ny;
		int16_t checkY;
		uint8_t hitGnd = 0;

		/* 逐像素扫掠下落路径，防止加速下滑单帧穿透 6px 厚的地面/砖块导致掉坑 */
		for (checkY = startY; checkY <= endY; checkY++)
		{
			if (IsSolid(GetTile(px + 1, (int16_t)(checkY + ph))) ||
			    IsSolid(GetTile(px + 4, (int16_t)(checkY + ph))))
			{
				int16_t footRow = (int16_t)((checkY + ph - PLAY_TOP) / TILE_SZ);
				if (MrDive && SmashFootTile(px, (int16_t)(checkY + ph)))
				{
					/* 加速下滑踩爆砖块或礼盒后轻弹起! */
					MrY = (int16_t)((PLAY_TOP + footRow * TILE_SZ - ph) << 2);
					MrVy = -12;
					MrOnGnd = 0;
					MrDive = 0;
					MrJumpCount = 1;
				}
				else
				{
					if (MrDive)
					{
						/* 加速下滑落地产生爆炸，杀伤周围怪物! */
						TriggerGroundBlast((int16_t)(px + 3), (int16_t)(PLAY_TOP + footRow * TILE_SZ - 1));
					}
					MrY = (int16_t)((PLAY_TOP + footRow * TILE_SZ - ph) << 2);
					MrVy = 0;
					MrOnGnd = 1;
					MrJumpCount = 0;
					MrDive = 0;
				}
				hitGnd = 1;
				break;
			}
		}
		if (!hitGnd)
		{
			MrY += MrVy;
			MrOnGnd = 0;
		}
	}
	else if (MrVy < 0)
	{
		if (IsSolid(GetTile(px + 1, ny)) || IsSolid(GetTile(px + 4, ny)))
		{
			HitHeadTile((int16_t)(px + 3), ny);
			MrVy = 2;
			MrJumpHold = 0;
		}
		else
		{
			MrY += MrVy;
		}
	}

	px = (int16_t)(MrX >> 2);
	py = (int16_t)(MrY >> 2);
	ph = PlayerH();

	/* 掉坑判定 */
	if (py > 64)
	{
		PlayerHurt(1);
		return;
	}

	/* 5. 主关终点城堡门 (列 184): 取消摘旗，直接进入 Boss 决战关! */
	if (MrStage == 0 && px + 5 >= 184 * TILE_SZ)
	{
		MrScore += 500;
		MrVx = 0;
		MrVy = 0;
		MrIntroT = 36;
		MrState = MR_BOSS_INTRO;
		return;
	}

	/* 镜头滚动 (Boss 关锁定单屏 MrCamX = 0) */
	if (MrStage == 0)
	{
		if (px - MrCamX > 54) MrCamX = (int16_t)(px - 54);
		if (MrCamX > MR_MAP_W * TILE_SZ - 128) MrCamX = MR_MAP_W * TILE_SZ - 128;
	}
	else
	{
		MrCamX = 0;
	}

	/* 6. 更新道具 (米饭滑行 / 无敌星弹跳 / 拾取强化!) */
	for (i = 0; i < MAX_ITEMS; i++)
	{
		int16_t ix, iy;
		if (!MrItems[i].active) continue;
		if (MrItems[i].type != IT_CANDY)
		{
			ix = (int16_t)((MrItems[i].x + MrItems[i].vx) >> 2);
			iy = (int16_t)(MrItems[i].y >> 2);
			if (IsSolid(GetTile((MrItems[i].vx > 0) ? (int16_t)(ix + 6) : ix, iy + 3)))
			{
				MrItems[i].vx = (int8_t)(-MrItems[i].vx);
			}
			else MrItems[i].x += MrItems[i].vx;

			MrItems[i].vy += 2;
			if (MrItems[i].vy > 16) MrItems[i].vy = 16;
			ix = (int16_t)(MrItems[i].x >> 2);
			iy = (int16_t)((MrItems[i].y + MrItems[i].vy) >> 2);
			if (MrItems[i].vy > 0 && IsSolid(GetTile(ix + 3, iy + 6)))
			{
				int16_t fr = (int16_t)((iy + 6 - PLAY_TOP) / TILE_SZ);
				MrItems[i].y = (int16_t)((PLAY_TOP + fr * TILE_SZ - 6) << 2);
				MrItems[i].vy = (MrItems[i].type == IT_STAR) ? -14 : 0;
			}
			else MrItems[i].y += MrItems[i].vy;
		}

		ix = (int16_t)(MrItems[i].x >> 2);
		iy = (int16_t)(MrItems[i].y >> 2);
		if (iy > 64) { MrItems[i].active = 0; continue; }

		if (px + 6 > ix && px < ix + 6 && py + ph > iy && py < iy + 6)
		{
			if (MrItems[i].type == IT_RICE)
			{
				if (MrForm == FORM_SMALL) { MrY -= (int16_t)(5 << 2); MrForm = FORM_BIG; }
				MrScore += 1000;
			}
			else if (MrItems[i].type == IT_CANDY)
			{
				if (MrForm == FORM_SMALL) MrY -= (int16_t)(5 << 2);
				MrForm = FORM_FIRE;
				MrScore += 1000;
			}
			else if (MrItems[i].type == IT_STAR)
			{
				MrStarT = 320;
				MrScore += 1000;
			}
			MrItems[i].active = 0;
		}
	}

	/* 7. 更新烈焰弹跳火球 */
	for (i = 0; i < MAX_FIREBALLS; i++)
	{
		int16_t fx, fy;
		if (!MrFires[i].active) continue;
		MrFires[i].x += MrFires[i].vx;
		MrFires[i].vy += 2;
		if (MrFires[i].vy > 12) MrFires[i].vy = 12;
		MrFires[i].y += MrFires[i].vy;

		fx = (int16_t)(MrFires[i].x >> 2);
		fy = (int16_t)(MrFires[i].y >> 2);
		if (fx < MrCamX - 4 || fx > MrCamX + 132 || fy > 64)
		{
			MrFires[i].active = 0;
			continue;
		}
		if (IsSolid(GetTile(fx + 2, fy + 2)))
		{
			if (MrFires[i].vy > 0 && !IsSolid(GetTile(fx + 2, fy - 2)))
			{
				MrFires[i].vy = -10;
			}
			else
			{
				MrFires[i].active = 0;
				continue;
			}
		}
		/* 火球击中大 Boss! */
		if (BossActive)
		{
			int16_t bx = (int16_t)(BossX >> 2);
			int16_t by = (int16_t)(BossY >> 2);
			if (fx + 3 > bx && fx < bx + 16 && fy + 3 > by && fy < by + 16)
			{
				MrFires[i].active = 0;
				DamageBoss(1);
				continue;
			}
		}
		/* 火球击杀敌怪 */
		for (j = 0; j < MAX_ENEMIES; j++)
		{
			int16_t ex, ey;
			if (!MrEn[j].alive || MrEn[j].squishT > 0) continue;
			ex = (int16_t)(MrEn[j].x >> 2);
			ey = (int16_t)(MrEn[j].y >> 2);
			if (fx + 3 > ex && fx < ex + 6 && fy + 3 > ey && fy < ey + 6)
			{
				MrEn[j].alive = 0;
				MrFires[i].active = 0;
				MrScore += 200;
				break;
			}
		}
	}

	/* 8. 更新蛀牙怪 & 虫子怪 & 滚动虫球 */
	for (i = 0; i < MAX_ENEMIES; i++)
	{
		int16_t ex, ey;
		if (!MrEn[i].alive) continue;
		if (MrEn[i].squishT > 0)
		{
			MrEn[i].squishT--;
			if (MrEn[i].squishT == 0) MrEn[i].alive = 0;
			continue;
		}

		ex = (int16_t)(MrEn[i].x >> 2);
		if (!MrEn[i].woken)
		{
			if (ex < MrCamX + 136) MrEn[i].woken = 1;
			else continue;
		}

		if (MrEn[i].type != EN_SHELL)
		{
			int16_t nxE = (int16_t)((MrEn[i].x + MrEn[i].vx) >> 2);
			ey = (int16_t)(MrEn[i].y >> 2);
			if (IsSolid(GetTile((MrEn[i].vx > 0) ? (int16_t)(nxE + 6) : nxE, ey + 3)))
			{
				MrEn[i].vx = (int8_t)(-MrEn[i].vx);
			}
			else
			{
				MrEn[i].x += MrEn[i].vx;
			}
		}

		/* 敌怪重力 */
		MrEn[i].vy += 2;
		if (MrEn[i].vy > 16) MrEn[i].vy = 16;
		ex = (int16_t)(MrEn[i].x >> 2);
		ey = (int16_t)((MrEn[i].y + MrEn[i].vy) >> 2);
		if (MrEn[i].vy > 0 && (IsSolid(GetTile(ex + 1, ey + 6)) || IsSolid(GetTile(ex + 4, ey + 6))))
		{
			int16_t fr = (int16_t)((ey + 6 - PLAY_TOP) / TILE_SZ);
			MrEn[i].y = (int16_t)((PLAY_TOP + fr * TILE_SZ - 6) << 2);
			MrEn[i].vy = 0;
		}
		else MrEn[i].y += MrEn[i].vy;

		ex = (int16_t)(MrEn[i].x >> 2);
		ey = (int16_t)(MrEn[i].y >> 2);
		if (ey > 66 || ex < MrCamX - 20) { MrEn[i].alive = 0; continue; }

		/* 滑行甲壳撞飞沿途其他敌怪 & 撞击大 Boss! */
		if (MrEn[i].type == EN_SHELL_RUN)
		{
			if (BossActive)
			{
				int16_t bx = (int16_t)(BossX >> 2);
				int16_t by = (int16_t)(BossY >> 2);
				if (ex + 6 > bx && ex < bx + 16 && ey + 6 > by && ey < by + 16)
				{
					MrEn[i].alive = 0;
					DamageBoss(3);
					continue;
				}
			}
			for (j = 0; j < MAX_ENEMIES; j++)
			{
				int16_t ox, oy;
				if (j == i || !MrEn[j].alive || MrEn[j].squishT > 0) continue;
				ox = (int16_t)(MrEn[j].x >> 2);
				oy = (int16_t)(MrEn[j].y >> 2);
				if (ex + 6 > ox && ex < ox + 6 && ey + 6 > oy && ey < oy + 6)
				{
					MrEn[j].alive = 0;
					MrScore += 200;
				}
			}
		}

		/* 玩家与敌怪碰撞判定 */
		if (px + 5 > ex && px < ex + 6 && py + ph > ey && py < ey + 6)
		{
			if (MrStarT > 0)
			{
				MrEn[i].alive = 0;
				MrScore += 200;
			}
			else if (MrDive)
			{
				/* 加速下滑直接踩爆任何怪物! */
				MrEn[i].alive = 0;
				MrScore += 300;
				MrVy = -18;
				MrDive = 0;
				MrJumpCount = 1;
				AddFx((int16_t)(ex + 2), (int16_t)(ey + 2), -2, -3, 2, 10);
				AddFx((int16_t)(ex + 2), (int16_t)(ey + 2),  2, -3, 2, 10);
				AddFx((int16_t)(ex + 2), (int16_t)(ey + 2), -3, -1, 2, 8);
				AddFx((int16_t)(ex + 2), (int16_t)(ey + 2),  3, -1, 2, 8);
			}
			else if (MrEn[i].type == EN_SHELL)
			{
				/* 踢飞静止甲壳! */
				MrEn[i].type = EN_SHELL_RUN;
				MrEn[i].vx = (px + 3 <= ex + 3) ? 10 : -10;
				MrEn[i].x += (int16_t)(MrEn[i].vx * 2);
				MrScore += 400;
			}
			else if (MrVy > 0 && py + ph - 3 <= ey + 3)
			{
				/* 从上方踩踏! */
				MrVy = -16;
				MrJumpCount = 1;
				if (MrEn[i].type == EN_CAVITY)
				{
					MrEn[i].squishT = 10;
					MrScore += 100;
				}
				else if (MrEn[i].type == EN_BUG || MrEn[i].type == EN_SHELL_RUN)
				{
					MrEn[i].type = EN_SHELL;
					MrEn[i].vx = 0;
					MrScore += 100;
				}
			}
			else
			{
				PlayerHurt(0);
				return;
			}
		}
	}

	/* 9. 更新 Boss 关大 Boss (移动 + 跳跃 + 抛掷小怪物 + 碰撞判定!) */
	if (BossActive)
	{
		int16_t bx, by;
		int16_t gndY = (int16_t)((PLAY_TOP + 8 * TILE_SZ - 16) << 2);

		if (BossHitT > 0) BossHitT--;
		if (BossThrowAnim > 0) BossThrowAnim--;

		BossX += BossVx;
		if ((BossX >> 2) < 64) { BossX = (int16_t)(64 << 2); BossVx = 2; }
		if ((BossX >> 2) > 104) { BossX = (int16_t)(104 << 2); BossVx = -2; }

		if (BossJumpCd > 0) BossJumpCd--;
		else if (BossY >= gndY)
		{
			BossVy = -14;
			BossJumpCd = (uint8_t)(42 + (MrTick & 31));
		}

		BossVy += 2;
		if (BossVy > 14) BossVy = 14;
		BossY += BossVy;
		if (BossY >= gndY)
		{
			BossY = gndY;
			BossVy = 0;
		}

		/* 高频连环抛掷小怪物 (普通每次扔 2 只，半血以下狂暴每次扔 3 只!) */
		if (BossThrowCd > 0) BossThrowCd--;
		else
		{
			uint8_t enraged = (BossHp <= (BossMaxHp >> 1)) ? 1 : 0;
			BossThrowMonster(enraged ? 3 : 2);
			BossThrowCd = enraged ? 18 : 28;
		}

		bx = (int16_t)(BossX >> 2);
		by = (int16_t)(BossY >> 2);
		if (px + 5 > bx + 1 && px + 1 < bx + 15 && py + ph > by + 1 && py < by + 15)
		{
			if (MrDive)
			{
				/* 加速下滑重击大 Boss (双倍伤害 + 爆裂特效)! */
				MrVy = -20;
				MrDive = 0;
				MrJumpCount = 1;
				DamageBoss(4);
				AddFx((int16_t)(bx + 7), (int16_t)(by + 3), -2, -3, 2, 10);
				AddFx((int16_t)(bx + 7), (int16_t)(by + 3),  2, -3, 2, 10);
			}
			else if (MrVy > 0 && (py + ph - 5) <= (by + 4))
			{
				/* 从上方踩踏大 Boss! */
				MrVy = -16;
				MrJumpCount = 1;
				DamageBoss(2);
			}
			else
			{
				PlayerHurt(0);
			}
		}
	}

	/* 10. 特效更新 */
	for (i = 0; i < MAX_FX; i++)
	{
		if (MrFx[i].timer == 0) continue;
		MrFx[i].x += MrFx[i].vx;
		MrFx[i].y += MrFx[i].vy;
		if (MrFx[i].type == 2) MrFx[i].vy += 1;
		MrFx[i].timer--;
	}
}

/* ================= 渲染画面 ================= */
static void Render_Hero(void)
{
	int16_t sc, ec, c, r, sx, sy, px, py;
	uint8_t i, t;

	OLED_ClearBuf();

	/* 1. 远景云朵与小山丘 */
	for (i = 0; i < 4; i++)
	{
		int16_t cx = (int16_t)(16 + i * 36 - ((MrCamX >> 2) % 36));
		OLED_DrawHLine(cx, cx + 8, 16 + (i & 1) * 4, 1);
		OLED_DrawHLine(cx + 2, cx + 6, 15 + (i & 1) * 4, 1);
	}

	/* 2. 地图砖块 / 遗迹石柱 / 旗杆 / 要塞 */
	sc = (int16_t)(MrCamX / TILE_SZ);
	ec = (int16_t)(sc + 23);
	if (ec > MR_MAP_W) ec = MR_MAP_W;

	for (r = 0; r < MR_MAP_H; r++)
	{
		sy = (int16_t)(PLAY_TOP + r * TILE_SZ);
		for (c = sc; c < ec; c++)
		{
			t = MrMap[r][c];
			if (t == ' ') continue;
			sx = (int16_t)(c * TILE_SZ - MrCamX);
			if (MrBumpT > 0 && c == MrBumpC && r == MrBumpR) sy -= 2;

			if (t == '#')
			{
				OLED_FillRect(sx, sy, 6, 6, 1);
				OLED_DrawPixel(sx + 2, sy + 1, 0);
				OLED_DrawPixel(sx + 4, sy + 4, 0);
			}
			else if (t == 'S')
			{
				OLED_DrawRect(sx, sy, 6, 6, 1);
				OLED_FillRect(sx + 2, sy + 2, 2, 2, 1);
			}
			else if (t == 'B' || t == '*')
			{
				OLED_DrawRect(sx, sy, 6, 6, 1);
				OLED_DrawHLine(sx + 1, sx + 4, sy + 3, 1);
				OLED_DrawPixel(sx + 3, sy + 1, 1);
			}
			else if (t == '?' || t == 'M')
			{
				/* + 号奖励箱 */
				OLED_FillRect(sx, sy, 6, 6, 1);
				OLED_DrawHLine(sx + 1, sx + 3, sy + 2, 0);
				OLED_DrawVLine(sx + 2, sy + 1, sy + 3, 0);
				if ((MrTick >> 3) & 1)
				{
					OLED_DrawPixel(sx + 4, sy + 4, 0);
				}
			}
			else if (t == 'U')
			{
				OLED_DrawRect(sx, sy, 6, 6, 1);
			}
			else if (t == '[')
			{
				/* 遗迹石柱顶左 */
				OLED_DrawRect(sx, sy, 6, 6, 1);
				OLED_DrawHLine(sx + 1, sx + 5, sy + 2, 1);
				OLED_DrawPixel(sx + 2, sy + 4, 1);
			}
			else if (t == ']')
			{
				/* 遗迹石柱顶右 */
				OLED_DrawRect(sx, sy, 6, 6, 1);
				OLED_DrawHLine(sx, sx + 4, sy + 2, 1);
				OLED_DrawPixel(sx + 3, sy + 4, 1);
			}
			else if (t == '{')
			{
				/* 石柱左身 */
				OLED_DrawRect(sx + 1, sy, 5, 6, 1);
				OLED_DrawHLine(sx + 2, sx + 5, sy + 3, 1);
			}
			else if (t == '}')
			{
				/* 石柱右身 */
				OLED_DrawRect(sx, sy, 5, 6, 1);
				OLED_DrawHLine(sx, sx + 3, sy + 3, 1);
			}
			else if (t == 'F')
			{
				OLED_DrawVLine(sx + 3, sy, sy + 5, 1);
				if (r == 0) OLED_FillRect(sx + 2, sy, 3, 2, 1);	/* 旗杆顶球 */
			}
			else if (t == 'C')
			{
				OLED_FillRect(sx, sy, 6, 6, 1);
				if (r == 5 && (c & 1)) OLED_FillRect(sx + 1, sy, 4, 2, 0);
				if (r == 6 && (c == 191 || c == 193)) OLED_FillRect(sx + 2, sy + 2, 2, 2, 0);
			}

			if (MrBumpT > 0 && c == MrBumpC && r == MrBumpR) sy += 2;
		}
	}

	/* 3. 道具 */
	for (i = 0; i < MAX_ITEMS; i++)
	{
		if (!MrItems[i].active) continue;
		sx = (int16_t)((MrItems[i].x >> 2) - MrCamX);
		sy = (int16_t)(MrItems[i].y >> 2);
		if (sx < -6 || sx > 128) continue;
		if (MrItems[i].type == IT_RICE)
		{
			/* 米饭碗 */
			OLED_DrawHLine(sx + 2, sx + 3, sy, 1);
			OLED_DrawHLine(sx + 1, sx + 4, sy + 1, 1);
			OLED_FillRect(sx, sy + 2, 6, 2, 1);
			OLED_DrawHLine(sx + 1, sx + 4, sy + 3, 0);
			OLED_DrawHLine(sx + 1, sx + 4, sy + 4, 1);
			OLED_DrawHLine(sx + 2, sx + 3, sy + 5, 1);
		}
		else if (MrItems[i].type == IT_CANDY)
		{
			/* 包装糖果 */
			OLED_DrawPixel(sx, sy + 1, 1);
			OLED_DrawPixel(sx, sy + 4, 1);
			OLED_DrawPixel(sx + 5, sy + 1, 1);
			OLED_DrawPixel(sx + 5, sy + 4, 1);
			OLED_DrawHLine(sx + 2, sx + 3, sy + 1, 1);
			OLED_FillRect(sx + 1, sy + 2, 4, 2, 1);
			OLED_DrawHLine(sx + 2, sx + 3, sy + 4, 1);
			if (MrTick & 2) OLED_DrawPixel(sx + 2, sy + 2, 0);
		}
		else
		{
			/* 闪烁无敌星 */
			if (MrTick & 1)
			{
				OLED_DrawHLine(sx, sx + 5, sy + 2, 1);
				OLED_DrawVLine(sx + 2, sy, sy + 5, 1);
				OLED_DrawPixel(sx + 1, sy + 4, 1);
				OLED_DrawPixel(sx + 4, sy + 4, 1);
			}
		}
	}

	/* 4. 火球 */
	for (i = 0; i < MAX_FIREBALLS; i++)
	{
		if (!MrFires[i].active) continue;
		sx = (int16_t)((MrFires[i].x >> 2) - MrCamX);
		sy = (int16_t)(MrFires[i].y >> 2);
		OLED_FillRect(sx, sy, 3, 3, 1);
	}

	/* 5. 蛀牙怪 / 虫子怪 / 蜷缩虫球 */
	for (i = 0; i < MAX_ENEMIES; i++)
	{
		if (!MrEn[i].alive) continue;
		sx = (int16_t)((MrEn[i].x >> 2) - MrCamX);
		sy = (int16_t)(MrEn[i].y >> 2);
		if (sx < -6 || sx > 128) continue;

		if (MrEn[i].squishT > 0)
		{
			OLED_FillRect(sx, sy + 4, 6, 2, 1);
		}
		else if (MrEn[i].type == EN_CAVITY)
		{
			/* 蛀牙怪: 磨牙冠 + 蛀洞 + 双牙根 */
			OLED_DrawPixel(sx + 1, sy, 1);
			OLED_DrawPixel(sx + 4, sy, 1);
			OLED_FillRect(sx, sy + 1, 6, 3, 1);
			OLED_DrawPixel(sx + 1, sy + 2, 0);	/* 蛀牙黑洞 */
			OLED_DrawPixel(sx + 4, sy + 2, 0);
			OLED_DrawPixel(sx + 2, sy + 1, 0);
			if (MrTick & 2)
			{
				OLED_FillRect(sx, sy + 4, 2, 2, 1);
				OLED_FillRect(sx + 4, sy + 4, 2, 2, 1);
			}
			else
			{
				OLED_DrawPixel(sx + 1, sy + 4, 1);
				OLED_DrawPixel(sx + 4, sy + 4, 1);
				OLED_DrawPixel(sx + 1, sy + 5, 1);
				OLED_DrawPixel(sx + 4, sy + 5, 1);
			}
		}
		else if (MrEn[i].type == EN_BUG)
		{
			/* 虫子怪: 触角 + 节段身躯 + 爬行小脚 */
			OLED_DrawPixel(sx + (MrEn[i].vx < 0 ? 0 : 5), sy, 1);
			OLED_DrawPixel(sx + (MrEn[i].vx < 0 ? 1 : 4), sy + 1, 1);
			OLED_FillRect(sx, sy + 2, 6, 2, 1);
			OLED_DrawPixel(sx + 2, sy + 2, 0);	/* 体节纹 */
			OLED_DrawPixel(sx + 4, sy + 2, 0);
			if (MrTick & 2)
			{
				OLED_DrawPixel(sx + 1, sy + 4, 1);
				OLED_DrawPixel(sx + 3, sy + 4, 1);
				OLED_DrawPixel(sx + 5, sy + 4, 1);
			}
			else
			{
				OLED_DrawPixel(sx, sy + 4, 1);
				OLED_DrawPixel(sx + 2, sy + 4, 1);
				OLED_DrawPixel(sx + 4, sy + 4, 1);
			}
		}
		else
		{
			/* 蜷缩虫球 */
			OLED_DrawRect(sx, sy + 2, 6, 4, 1);
			OLED_FillRect(sx + 2, sy + 3, 2, 2, 1);
		}
	}

	/* 6. 特效 (顶出金币 / 碎砖) */
	for (i = 0; i < MAX_FX; i++)
	{
		if (MrFx[i].timer == 0) continue;
		sx = (int16_t)(MrFx[i].x - MrCamX);
		sy = MrFx[i].y;
		if (MrFx[i].type == 1) OLED_DrawRect(sx, sy, 3, 5, 1);
		else                   OLED_FillRect(sx, sy, 2, 2, 1);
	}

	/* 6.5 Boss 关大 Boss 渲染 (16x16 尖角巨兽 + 扔怪挥臂 + 顶部血条!) */
	if (BossActive)
	{
		int16_t bx = (int16_t)(BossX >> 2);
		int16_t by = (int16_t)(BossY >> 2);
		if (BossHitT == 0 || (BossHitT & 1))
		{
			/* 头顶双角 */
			OLED_DrawVLine(bx + 2, by, by + 2, 1);
			OLED_DrawVLine(bx + 13, by, by + 2, 1);
			/* 巨兽躯干 */
			OLED_FillRect(bx + 2, by + 2, 12, 11, 1);
			/* 凶恶双眼 + 锯齿大嘴 */
			OLED_FillRect(bx + 4, by + 4, 2, 2, 0);
			OLED_FillRect(bx + 10, by + 4, 2, 2, 0);
			OLED_DrawHLine(bx + 4, bx + 11, by + 9, 0);
			OLED_DrawPixel(bx + 5, by + 8, 0);
			OLED_DrawPixel(bx + 10, by + 8, 0);
			/* 抛掷小怪挥臂动作 */
			if (BossThrowAnim > 0)
			{
				OLED_FillRect(bx - 2, by + 3, 4, 3, 1);
			}
			else
			{
				OLED_FillRect(bx, by + 7, 2, 4, 1);
			}
			/* 粗壮双脚 */
			if (MrTick & 4)
			{
				OLED_FillRect(bx + 3, by + 13, 3, 3, 1);
				OLED_FillRect(bx + 10, by + 13, 3, 3, 1);
			}
			else
			{
				OLED_FillRect(bx + 4, by + 13, 3, 3, 1);
				OLED_FillRect(bx + 9, by + 13, 3, 3, 1);
			}
		}
		/* Boss 血条 */
		OLED_DrawRect(24, 11, 80, 4, 1);
		if (BossHp > 0)
		{
			OLED_FillRect(25, 12, (int16_t)((BossHp * 78) / BossMaxHp), 2, 1);
		}
	}

	/* 6.5 落地爆炸冲击波 */
	if (MrBlastT > 0)
	{
		int16_t bx = (int16_t)(MrBlastX - MrCamX);
		int16_t by = MrBlastY;
		int16_t rad = (int16_t)((11 - MrBlastT) * 3);
		int16_t h = (int16_t)(rad >> 1);
		if (h > 12) h = 12;
		/* 扩散半圆冲击波 + 地面震荡火花 */
		OLED_DrawHLine((int16_t)(bx - rad), (int16_t)(bx + rad), by, 1);
		if (MrBlastT > 3)
		{
			OLED_DrawHLine((int16_t)(bx - (rad >> 1)), (int16_t)(bx + (rad >> 1)), (int16_t)(by - h), 1);
			OLED_DrawVLine((int16_t)(bx - rad), (int16_t)(by - (h >> 1)), by, 1);
			OLED_DrawVLine((int16_t)(bx + rad), (int16_t)(by - (h >> 1)), by, 1);
			OLED_DrawPixel((int16_t)(bx - (rad * 3) / 4), (int16_t)(by - (h * 3) / 4), 1);
			OLED_DrawPixel((int16_t)(bx + (rad * 3) / 4), (int16_t)(by - (h * 3) / 4), 1);
		}
		if (MrBlastT >= 7)
		{
			/* 初始爆心闪光 */
			OLED_FillRect((int16_t)(bx - 3), (int16_t)(by - 5), 7, 5, 1);
		}
	}

	/* 7. 主角 (小形态 / 大形态 / 火焰形态 / 无敌星闪烁 / 下滑残影) */
	px = (int16_t)((MrX >> 2) - MrCamX);
	py = (int16_t)(MrY >> 2);
	if (MrDive)
	{
		/* 加速下滑速度线 */
		OLED_DrawVLine(px, (int16_t)(py - 5), (int16_t)(py - 2), 1);
		OLED_DrawVLine((int16_t)(px + 5), (int16_t)(py - 5), (int16_t)(py - 2), 1);
	}
	if ((MrInvT == 0 || (MrInvT & 2)) && (MrStarT == 0 || (MrTick & 1)))
	{
		if (MrForm == FORM_SMALL)
		{
			OLED_FillRect(px + 1, py, 4, 2, 1);		/* 鸭舌帽 */
			OLED_DrawPixel(px + (MrDir ? 0 : 5), py + 1, 1);
			OLED_DrawRect(px + 1, py + 2, 4, 3, 1);
			if (MrVx != 0 && (MrTick & 2))
			{
				OLED_DrawPixel(px + 1, py + 5, 1);
				OLED_DrawPixel(px + 4, py + 5, 1);
			}
			else
			{
				OLED_DrawPixel(px + 2, py + 5, 1);
				OLED_DrawPixel(px + 3, py + 5, 1);
			}
		}
		else
		{
			/* 强化/烈焰像素勇者 (6x11) */
			if (MrForm == FORM_FIRE && (MrTick & 2))
			{
				OLED_DrawRect(px + 1, py, 4, 3, 1);	/* 烈焰头盔 */
			}
			else
			{
				OLED_FillRect(px + 1, py, 4, 2, 1);	/* 头盔顶 */
				OLED_DrawRect(px + 1, py + 2, 4, 2, 1);
			}
			OLED_DrawPixel(px + (MrDir ? 1 : 4), py + 2, 0);	/* 护目镜 */
			OLED_FillRect(px + 1, py + 4, 4, 5, 1);	/* 护甲身躯 */
			OLED_DrawHLine(px + 2, px + 3, py + 6, 0);	/* 腰带纹 */
			if (MrVx != 0 && (MrTick & 2))
			{
				OLED_DrawVLine(px + 1, py + 9, py + 10, 1);
				OLED_DrawVLine(px + 4, py + 9, py + 10, 1);
			}
			else
			{
				OLED_DrawVLine(px + 2, py + 9, py + 10, 1);
				OLED_DrawVLine(px + 3, py + 9, py + 10, 1);
			}
		}
	}

	/* 8. 顶部 HUD: 分数 C:金币 1-1 T:时间 */
	OLED_FillRect(0, 0, 128, 9, 0);
	OLED_DrawHLine(0, 127, 8, 1);
	OLED_DrawNum5x7(2, 1, MrScore, 5, 1);
	OLED_DrawString5x7(36, 1, "C", 1);
	OLED_DrawNum5x7(42, 1, MrCoins, 2, 1);
	OLED_DrawString5x7(56, 1, MrStage ? "BOSS" : "1-1", 1);
	OLED_DrawString5x7(80, 1, "L", 1);
	OLED_DrawNum5x7(86, 1, MrLives, 1, 1);
	OLED_DrawString5x7(98, 1, "T", 1);
	OLED_DrawNum5x7(105, 1, MrTime, 3, 1);

	/* 9. Boss 转场提示 / 结算弹窗 */
	if (MrState == MR_BOSS_INTRO)
	{
		OLED_FillRect(16, 18, 96, 30, 0);
		OLED_DrawRect(16, 18, 96, 30, 1);
		OLED_DrawString5x7(30, 23, "BOSS STAGE!", 1);
		OLED_DrawString5x7(22, 35, "CANDY POWER ON", 1);
	}
	else if (MrState == MR_WIN || MrState == MR_OVER)
	{
		OLED_FillRect(14, 16, 100, 36, 0);
		OLED_DrawRect(14, 16, 100, 36, 1);
		OLED_DrawString5x7(22, 21, (MrState == MR_WIN) ? "BOSS DEFEATED" : " GAME  OVER! ", 1);
		OLED_DrawString5x7(24, 31, "SCORE:", 1);
		OLED_DrawNum5x7(62, 31, MrScore, 5, 1);
		OLED_DrawString5x7(18, 41, "A:Retry 1s:Menu", 1);
	}

	ExitHold_DrawBar();
	OLED_Update();
}

/* ================= 主循环 ================= */
uint8_t PixJump_Loop(void)
{
	uint8_t key;

	key = Key_GetMask();
	if (ExitHold_Update(key))
	{
		return 1;
	}

	MrTick++;
	if (MrState == MR_PLAY)
	{
		StepHero(key);
	}
	else if (MrState == MR_BOSS_INTRO)
	{
		if (MrIntroT > 0) MrIntroT--;
		else StartBossStage();
	}
	else if ((key & KEY_A) && !(MrPrevKey & KEY_A))
	{
		Delay_ms(150);
		PixJump_Init();
	}

	MrPrevKey = key;
	Render_Hero();
	Delay_ms(24);
	return 0;
}
