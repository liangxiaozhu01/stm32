#include "StarJet.h"
#include "OLED.h"
#include "ADKey.h"
#include "Delay.h"
#include "GameMenu.h"

/* ================= 常量配置 ================= */
#define RD_PLAY			0
#define RD_OVER			1
#define RD_PLAY_W		106		/* 竖屏玩时: 0..105 为下方空战区，106..127 为顶部竖屏简略信息栏 */

#define MAX_PBULLETS	44
#define MAX_EBULLETS	16
#define MAX_RENEMIES	8
#define MAX_DROPS		5
#define MAX_STARS		14
#define MAX_EXPLOSIONS	8

#define ENEMY_SCOUT		0
#define ENEMY_WAVE		1
#define ENEMY_HEAVY		2
#define ENEMY_BOSS		3

/* 战机装备形态 (吃不同装备变形) */
#define SHIP_SPREAD		0	/* S: 烈焰散弹战机 */
#define SHIP_LASER		1	/* L: 极光激光战机 */
#define SHIP_MISSILE	2	/* M: 雷霆重炮导弹战机 */
#define SHIP_WINGMAN	3	/* W: 幻影僚机战机 */

/* 掉落道具类型 */
#define DROP_SPREAD		1	/* 'S' 散弹装备 */
#define DROP_LASER		2	/* 'L' 激光装备 */
#define DROP_MISSILE	3	/* 'M' 导弹装备 */
#define DROP_WINGMAN	4	/* 'W' 僚机装备 */
#define DROP_BOMB		5	/* 'B' 核弹 */
#define DROP_HEAL		6	/* '+' 维修回血 */

/* 玩家子弹类型 */
#define PB_NORMAL		0	/* 普通高速火神弹 */
#define PB_LASER		1	/* 贯穿激光束 */
#define PB_LASER_BIG	2	/* 粗脉冲主激光 */
#define PB_MISSILE		3	/* 重型爆破导弹(带溅射) */
#define PB_WING			4	/* 浮游僚机能量弹 */

typedef struct {
	int16_t x;
	int16_t y;
	int8_t vx;
	int8_t vy;
	uint8_t type;
	uint8_t dmg;
	uint8_t pierce;
	uint8_t active;
} PBullet_t;

typedef struct {
	int16_t x;
	int16_t y;
	int8_t vx;
	int8_t vy;
	uint8_t active;
} EBullet_t;

typedef struct {
	int16_t x;
	int16_t y;
	int8_t vy;
	int16_t hp;
	int16_t maxHp;
	uint8_t type;
	uint8_t shootCd;
	uint8_t active;
} REnemy_t;

typedef struct {
	int16_t x;
	int16_t y;
	uint8_t type;
	uint8_t active;
} Drop_t;

typedef struct {
	int16_t x;
	int16_t y;
	uint8_t speed;
} Star_t;

typedef struct {
	int16_t x;
	int16_t y;
	uint8_t timer;
	uint8_t big;
} Explosion_t;

/* ================= 游戏状态 ================= */
static uint8_t RdState;
static int16_t ShipX;
static int16_t ShipY;
static int8_t  ShipHP;
static uint8_t ShipBombs;
static uint8_t ShipType;
static uint8_t WeaponLv;
static uint8_t InvTimer;
static uint8_t MorphTimer;
static uint8_t FireCd;
static uint8_t ShotStep;
static uint8_t BombActive;
static int16_t BombScanX;
static uint8_t BombHitMask;
static uint8_t PrevBombKey;
static uint8_t FrameTick;

static uint16_t Score;
static uint16_t NextBossScore;
static uint8_t BossAlive;
static uint8_t SpawnCd;
static uint8_t KillSinceDrop;
static uint16_t RngState;

static PBullet_t PBullets[MAX_PBULLETS];
static EBullet_t EBullets[MAX_EBULLETS];
static REnemy_t REnemies[MAX_RENEMIES];
static Drop_t Drops[MAX_DROPS];
static Star_t Stars[MAX_STARS];
static Explosion_t Explosions[MAX_EXPLOSIONS];

/* 竖屏 90度逆时针(右侧朝上) 5x7 精简字模表: 0-9, B, H, L, M, O, S, W */
static const uint8_t kPortFont[17][5] = {
	{0x3E, 0x51, 0x49, 0x45, 0x3E},	/* 0: '0' */
	{0x00, 0x42, 0x7F, 0x40, 0x00},	/* 1: '1' */
	{0x42, 0x61, 0x51, 0x49, 0x46},	/* 2: '2' */
	{0x21, 0x41, 0x45, 0x4B, 0x31},	/* 3: '3' */
	{0x18, 0x14, 0x12, 0x7F, 0x10},	/* 4: '4' */
	{0x27, 0x45, 0x45, 0x45, 0x39},	/* 5: '5' */
	{0x3C, 0x4A, 0x49, 0x49, 0x30},	/* 6: '6' */
	{0x01, 0x71, 0x09, 0x05, 0x03},	/* 7: '7' */
	{0x36, 0x49, 0x49, 0x49, 0x36},	/* 8: '8' */
	{0x06, 0x49, 0x49, 0x29, 0x1E},	/* 9: '9' */
	{0x7F, 0x49, 0x49, 0x49, 0x36},	/* 10: 'B' */
	{0x7F, 0x08, 0x08, 0x08, 0x7F},	/* 11: 'H' */
	{0x7F, 0x40, 0x40, 0x40, 0x40},	/* 12: 'L' */
	{0x7F, 0x02, 0x0C, 0x02, 0x7F},	/* 13: 'M' */
	{0x3E, 0x41, 0x41, 0x41, 0x3E},	/* 14: 'O' */
	{0x46, 0x49, 0x49, 0x49, 0x31},	/* 15: 'S' */
	{0x3F, 0x40, 0x38, 0x40, 0x3F}	/* 16: 'W' */
};

static void DrawCharPort(int16_t py, int16_t pxTop, char ch, uint8_t color)
{
	int8_t idx = -1;
	uint8_t c, r;
	if (ch >= '0' && ch <= '9') idx = (int8_t)(ch - '0');
	else if (ch == 'B') idx = 10;
	else if (ch == 'H') idx = 11;
	else if (ch == 'L') idx = 12;
	else if (ch == 'M') idx = 13;
	else if (ch == 'O') idx = 14;
	else if (ch == 'S') idx = 15;
	else if (ch == 'W') idx = 16;
	if (idx < 0) return;

	for (c = 0; c < 5; c++)
	{
		uint8_t bits = kPortFont[idx][c];
		for (r = 0; r < 7; r++)
		{
			if ((bits >> r) & 1U)
			{
				OLED_DrawPixel((int16_t)(pxTop - r), (int16_t)(py + c), color);
			}
		}
	}
}

static void DrawNumPort(int16_t py, int16_t pxTop, uint32_t num, uint8_t digits, uint8_t color)
{
	int8_t i;
	for (i = (int8_t)(digits - 1); i >= 0; i--)
	{
		DrawCharPort((int16_t)(py + i * 6), pxTop, (char)('0' + (num % 10U)), color);
		num /= 10U;
	}
}

/* ================= 辅助工具 ================= */
static uint16_t RdRand(void)
{
	RngState = (uint16_t)(RngState * 25173U + 13849U);
	return RngState;
}

static void AddExplosion(int16_t x, int16_t y, uint8_t big)
{
	uint8_t i;
	for (i = 0; i < MAX_EXPLOSIONS; i++)
	{
		if (Explosions[i].timer == 0)
		{
			Explosions[i].x = x;
			Explosions[i].y = y;
			Explosions[i].timer = big ? 8 : 6;
			Explosions[i].big = big;
			return;
		}
	}
}

static void SpawnPlayerBullet(int16_t x, int16_t y, int8_t vx, int8_t vy,
                              uint8_t type, uint8_t dmg, uint8_t pierce)
{
	uint8_t i;
	for (i = 0; i < MAX_PBULLETS; i++)
	{
		if (!PBullets[i].active)
		{
			PBullets[i].x = x;
			PBullets[i].y = y;
			PBullets[i].vx = vx;
			PBullets[i].vy = vy;
			PBullets[i].type = type;
			PBullets[i].dmg = dmg;
			PBullets[i].pierce = pierce;
			PBullets[i].active = 1;
			return;
		}
	}
}

static void SpawnEnemyBullet(int16_t x, int16_t y, int8_t vx, int8_t vy)
{
	uint8_t i;
	for (i = 0; i < MAX_EBULLETS; i++)
	{
		if (!EBullets[i].active)
		{
			EBullets[i].x = x;
			EBullets[i].y = y;
			EBullets[i].vx = vx;
			EBullets[i].vy = vy;
			EBullets[i].active = 1;
			return;
		}
	}
}

/* 随机挑一个装备掉落 (略微偏向不同形态以便玩家体验变身) */
static uint8_t PickEquipDrop(void)
{
	uint8_t d;
	d = (uint8_t)(DROP_SPREAD + (RdRand() % 4));
	if (d == (uint8_t)(ShipType + 1) && (RdRand() & 1))
	{
		d = (uint8_t)(DROP_SPREAD + ((d) % 4));
	}
	return d;
}

static void SpawnDrop(int16_t x, int16_t y, uint8_t forceType)
{
	uint8_t i;
	uint8_t r;
	if (y < 2) y = 2;
	if (y > 53) y = 53;
	for (i = 0; i < MAX_DROPS; i++)
	{
		if (!Drops[i].active)
		{
			Drops[i].x = x;
			Drops[i].y = y;
			if (forceType != 0)
			{
				Drops[i].type = forceType;
			}
			else
			{
				r = (uint8_t)(RdRand() % 12);
				if (r < 9)
				{
					Drops[i].type = PickEquipDrop();
				}
				else if (r < 11)
				{
					Drops[i].type = DROP_BOMB;
				}
				else
				{
					Drops[i].type = DROP_HEAL;
				}
			}
			Drops[i].active = 1;
			return;
		}
	}
}

static void SpawnEnemy(uint8_t isBoss)
{
	uint8_t i;
	uint8_t r;
	for (i = 0; i < MAX_RENEMIES; i++)
	{
		if (!REnemies[i].active)
		{
			REnemies[i].active = 1;
			if (isBoss)
			{
				int16_t bhp = (int16_t)(36 + (Score / 25));
				if (bhp > 120) bhp = 120;
				REnemies[i].type = ENEMY_BOSS;
				REnemies[i].x = (int16_t)(RD_PLAY_W - 2);
				REnemies[i].y = 24;
				REnemies[i].vy = 1;
				REnemies[i].hp = bhp;
				REnemies[i].maxHp = bhp;
				REnemies[i].shootCd = 16;
				BossAlive = 1;
			}
			else
			{
				r = (uint8_t)(RdRand() % 10);
				if (r < 4)
				{
					REnemies[i].type = ENEMY_SCOUT;
					REnemies[i].hp = 2;
					REnemies[i].shootCd = 25;
				}
				else if (r < 8)
				{
					REnemies[i].type = ENEMY_WAVE;
					REnemies[i].hp = 3;
					REnemies[i].shootCd = (uint8_t)(16 + (RdRand() % 16));
				}
				else
				{
					REnemies[i].type = ENEMY_HEAVY;
					REnemies[i].hp = 6;
					REnemies[i].shootCd = 20;
				}
				REnemies[i].maxHp = REnemies[i].hp;
				REnemies[i].x = (int16_t)(RD_PLAY_W - 2);
				REnemies[i].y = (int16_t)(4 + (RdRand() % 48));
				REnemies[i].vy = (RdRand() & 1) ? 1 : -1;
			}
			return;
		}
	}
}

/* ================= 战机碰撞盒尺寸 ================= */
static void GetShipSize(int16_t *w, int16_t *h)
{
	if (ShipType == SHIP_MISSILE)
	{
		*w = 11;
		*h = 11;
	}
	else if (ShipType == SHIP_LASER)
	{
		*w = 11;
		*h = 9;
	}
	else
	{
		*w = 9;
		*h = 7;
	}
}

/* ================= 重置与初始化 ================= */
static void Raiden_Reset(void)
{
	uint8_t i;

	RdState = RD_PLAY;
	ShipX = 10;
	ShipY = 30;
	ShipHP = 3;
	ShipBombs = 2;
	ShipType = SHIP_SPREAD;
	WeaponLv = 1;
	InvTimer = 20;
	MorphTimer = 0;
	FireCd = 0;
	ShotStep = 0;
	BombActive = 0;
	BombScanX = 0;
	BombHitMask = 0;
	PrevBombKey = 0;
	FrameTick = 0;

	Score = 0;
	NextBossScore = 180;
	BossAlive = 0;
	SpawnCd = 12;
	KillSinceDrop = 0;
	RngState = (uint16_t)(TIM2->CNT ^ 0x5A3C);

	for (i = 0; i < MAX_PBULLETS; i++) PBullets[i].active = 0;
	for (i = 0; i < MAX_EBULLETS; i++) EBullets[i].active = 0;
	for (i = 0; i < MAX_RENEMIES; i++) REnemies[i].active = 0;
	for (i = 0; i < MAX_DROPS; i++) Drops[i].active = 0;
	for (i = 0; i < MAX_EXPLOSIONS; i++) Explosions[i].timer = 0;

	for (i = 0; i < MAX_STARS; i++)
	{
		Stars[i].x = (int16_t)(RdRand() % RD_PLAY_W);
		Stars[i].y = (int16_t)(RdRand() % 64);
		Stars[i].speed = (uint8_t)(1 + (i & 1));
	}
}

void StarJet_Init(void)
{
	Raiden_Reset();
}

/* ================= 4种形态战机绘制 ================= */
static void Draw_PlayerShip(int16_t x, int16_t y)
{
	uint8_t flame = (uint8_t)(FrameTick & 1);
	int16_t hover;

	/* 无敌闪烁效果 */
	if (InvTimer > 0 && (InvTimer & 2))
	{
		return;
	}

	/* 吃装备变身光环特效 */
	if (MorphTimer > 0)
	{
		int16_t r = (int16_t)(12 - MorphTimer);
		OLED_DrawRect(x - r / 2, y - r / 2, 10 + r, 8 + r, 1);
	}

	if (ShipType == SHIP_SPREAD)
	{
		/* 形态 S: 烈焰散弹战机 (流线三角翼 9x7, 随等级增加外翼炮管) */
		OLED_DrawHLine(x, x + 8, y + 3, 1);
		OLED_DrawHLine(x + 1, x + 6, y + 2, 1);
		OLED_DrawHLine(x + 1, x + 6, y + 4, 1);
		OLED_DrawHLine(x + 2, x + 4, y + 1, 1);
		OLED_DrawHLine(x + 2, x + 4, y + 5, 1);
		OLED_DrawPixel(x + 2, y, 1);
		OLED_DrawPixel(x + 2, y + 6, 1);
		if (WeaponLv >= 2)
		{
			/* Lv2/3 翼尖加装火神炮口 */
			OLED_DrawHLine(x + 3, x + 5, y, 1);
			OLED_DrawHLine(x + 3, x + 5, y + 6, 1);
		}
		if (WeaponLv >= 3)
		{
			/* Lv3 机头延长穿甲尖锥 */
			OLED_DrawPixel(x + 9, y + 3, 1);
		}
		/* 单喷口高亮尾焰 */
		OLED_DrawPixel(x - 1, y + 3, 1);
		if (flame)
		{
			OLED_DrawPixel(x - 2, y + 3, 1);
			OLED_DrawPixel(x - 3, y + 3, 1);
		}
	}
	else if (ShipType == SHIP_LASER)
	{
		/* 形态 L: 极光激光战机 (前掠翼双叉导轨 11x9) */
		/* 中央修长机身 */
		OLED_DrawHLine(x, x + 9, y + 4, 1);
		OLED_DrawHLine(x + 1, x + 7, y + 3, 1);
		OLED_DrawHLine(x + 1, x + 7, y + 5, 1);
		/* 前掠双激光导轨 (向前伸出，辨识度极高!) */
		OLED_DrawHLine(x + 4, x + 10, y + 1, 1);
		OLED_DrawHLine(x + 4, x + 10, y + 7, 1);
		OLED_DrawPixel(x + 3, y + 2, 1);
		OLED_DrawPixel(x + 3, y + 6, 1);
		/* 尾翼 */
		OLED_DrawVLine(x + 1, y + 1, y + 7, 1);
		if (WeaponLv >= 2)
		{
			/* 导轨充能亮尖 */
			OLED_DrawPixel(x + 10, y, 1);
			OLED_DrawPixel(x + 10, y + 8, 1);
		}
		if (WeaponLv >= 3 && flame)
		{
			/* Lv3 核心脉冲闪点 */
			OLED_DrawPixel(x + 10, y + 4, 1);
		}
		/* 双蓝光尾焰 */
		OLED_DrawPixel(x - 1, y + 3, 1);
		OLED_DrawPixel(x - 1, y + 5, 1);
		if (flame)
		{
			OLED_DrawPixel(x - 2, y + 3, 1);
			OLED_DrawPixel(x - 2, y + 5, 1);
		}
	}
	else if (ShipType == SHIP_MISSILE)
	{
		/* 形态 M: 雷霆重炮导弹战机 (宽体双机身重装甲 11x11) */
		/* 粗壮主装甲体 */
		OLED_FillRect(x + 2, y + 3, 6, 5, 1);
		OLED_DrawHLine(x + 8, x + 10, y + 5, 1);
		OLED_DrawHLine(x + 8, x + 9, y + 4, 1);
		OLED_DrawHLine(x + 8, x + 9, y + 6, 1);
		/* 上下重型导弹发射巢 */
		OLED_DrawRect(x + 1, y, 6, 3, 1);
		OLED_DrawRect(x + 1, y + 8, 6, 3, 1);
		/* 导弹头露出 */
		OLED_DrawPixel(x + 7, y + 1, 1);
		OLED_DrawPixel(x + 7, y + 9, 1);
		if (WeaponLv >= 2)
		{
			OLED_DrawPixel(x + 8, y + 1, 1);
			OLED_DrawPixel(x + 8, y + 9, 1);
		}
		/* 重型三喷口烈焰 */
		OLED_DrawPixel(x, y + 4, 1);
		OLED_DrawPixel(x, y + 6, 1);
		OLED_DrawPixel(x - 1, y + 5, 1);
		if (flame)
		{
			OLED_DrawPixel(x - 1, y + 4, 1);
			OLED_DrawPixel(x - 1, y + 6, 1);
			OLED_DrawPixel(x - 2, y + 5, 1);
		}
	}
	else
	{
		/* 形态 W: 幻影僚机战机 (锐利隐形菱形机身 + 上下2架浮游僚机!) */
		OLED_DrawHLine(x + 1, x + 8, y + 3, 1);
		OLED_DrawHLine(x + 2, x + 6, y + 2, 1);
		OLED_DrawHLine(x + 2, x + 6, y + 4, 1);
		OLED_DrawPixel(x + 4, y + 1, 1);
		OLED_DrawPixel(x + 4, y + 5, 1);
		/* 隐形反尾翼 */
		OLED_DrawPixel(x, y + 1, 1);
		OLED_DrawPixel(x, y + 5, 1);
		/* 尾焰 */
		OLED_DrawPixel(x, y + 3, 1);
		if (flame) OLED_DrawPixel(x - 1, y + 3, 1);

		/* 上下两架浮游僚机无人机 (微幅上下呼吸浮动) */
		hover = ((FrameTick >> 2) & 1) ? 0 : 1;

		/* 上僚机 */
		if (y - 6 - hover >= 9)
		{
			int16_t wy1 = y - 5 - hover;
			OLED_DrawHLine(x + 1, x + 5, wy1, 1);
			OLED_DrawPixel(x + 2, wy1 - 1, 1);
			OLED_DrawPixel(x + 2, wy1 + 1, 1);
			if (flame) OLED_DrawPixel(x, wy1, 1);
		}
		/* 下僚机 */
		if (y + 12 + hover <= 62)
		{
			int16_t wy2 = y + 11 + hover;
			OLED_DrawHLine(x + 1, x + 5, wy2, 1);
			OLED_DrawPixel(x + 2, wy2 - 1, 1);
			OLED_DrawPixel(x + 2, wy2 + 1, 1);
			if (flame) OLED_DrawPixel(x, wy2, 1);
		}
	}
}

static void Draw_Enemy(REnemy_t *e)
{
	int16_t x = e->x;
	int16_t y = e->y;

	if (e->type == ENEMY_SCOUT)
	{
		/* 小型侦察机 (6x5，朝向左方) */
		OLED_DrawHLine(x, x + 5, y + 2, 1);
		OLED_DrawHLine(x + 2, x + 5, y + 1, 1);
		OLED_DrawHLine(x + 2, x + 5, y + 3, 1);
		OLED_DrawPixel(x + 4, y, 1);
		OLED_DrawPixel(x + 4, y + 4, 1);
	}
	else if (e->type == ENEMY_WAVE)
	{
		/* 拦截机 (7x7) */
		OLED_DrawRect(x + 2, y + 1, 5, 5, 1);
		OLED_DrawHLine(x, x + 6, y + 3, 1);
		OLED_DrawPixel(x + 5, y, 1);
		OLED_DrawPixel(x + 5, y + 6, 1);
	}
	else if (e->type == ENEMY_HEAVY)
	{
		/* 重型装甲炮艇 (9x9) */
		OLED_DrawRect(x + 2, y + 1, 7, 7, 1);
		OLED_FillRect(x + 4, y + 3, 3, 3, 1);
		OLED_DrawHLine(x, x + 2, y + 2, 1);
		OLED_DrawHLine(x, x + 2, y + 6, 1);
		OLED_DrawPixel(x + 7, y, 1);
		OLED_DrawPixel(x + 7, y + 8, 1);
	}
	else
	{
		/* Boss 重型战舰 (14x14) + 头顶血条 */
		int16_t barW;
		OLED_DrawRect(x + 2, y + 2, 12, 10, 1);
		OLED_FillRect(x + 5, y + 4, 6, 6, 1);
		OLED_DrawHLine(x, x + 4, y + 6, 1);
		OLED_DrawHLine(x, x + 4, y + 7, 1);
		OLED_DrawHLine(x + 4, x + 12, y, 1);
		OLED_DrawHLine(x + 4, x + 12, y + 13, 1);
		OLED_DrawVLine(x + 12, y, y + 13, 1);
		if (e->maxHp > 0 && y > 11)
		{
			barW = (int16_t)((e->hp * 14) / e->maxHp);
			if (barW < 1) barW = 1;
			OLED_DrawHLine(x, x + barW - 1, y - 2, 1);
		}
	}
}

/* ================= 击毁敌机统一结算 ================= */
static void OnEnemyKilled(REnemy_t *e, int16_t ew, int16_t eh)
{
	e->active = 0;
	AddExplosion(e->x + (ew >> 1), e->y + (eh >> 1),
	             (uint8_t)(e->type == ENEMY_BOSS || e->type == ENEMY_HEAVY));

	if (e->type == ENEMY_BOSS)
	{
		BossAlive = 0;
		Score += 120;
		NextBossScore = Score + 220;
		/* Boss 必掉 1个装备箱 + 1个补给箱 */
		SpawnDrop(e->x, e->y + 2, PickEquipDrop());
		SpawnDrop(e->x + 6, e->y + 8, (RdRand() & 1) ? DROP_HEAL : DROP_BOMB);
	}
	else
	{
		if (e->type == ENEMY_HEAVY) Score += 30;
		else if (e->type == ENEMY_WAVE) Score += 20;
		else Score += 10;

		KillSinceDrop++;
		/* 重型敌机高概率掉装备，且每击杀5架必保底掉1个装备 */
		if (e->type == ENEMY_HEAVY && (RdRand() % 2) == 0)
		{
			SpawnDrop(e->x, e->y, PickEquipDrop());
			KillSinceDrop = 0;
		}
		else if (KillSinceDrop >= 5)
		{
			SpawnDrop(e->x, e->y, PickEquipDrop());
			KillSinceDrop = 0;
		}
		else if ((RdRand() % 4) == 0)
		{
			SpawnDrop(e->x, e->y, 0);
			KillSinceDrop = 0;
		}
	}
}

/* ================= 导弹范围溅射伤害 ================= */
static void MissileSplash(int16_t cx, int16_t cy, uint8_t splashDmg, uint8_t skipIdx)
{
	uint8_t k;
	int16_t ew, eh, ex, ey, dx, dy;

	AddExplosion(cx, cy, 1);
	for (k = 0; k < MAX_RENEMIES; k++)
	{
		if (k == skipIdx || !REnemies[k].active) continue;
		if (REnemies[k].type == ENEMY_BOSS) { ew = 14; eh = 14; }
		else if (REnemies[k].type == ENEMY_HEAVY) { ew = 9; eh = 9; }
		else if (REnemies[k].type == ENEMY_WAVE) { ew = 7; eh = 7; }
		else { ew = 6; eh = 5; }

		ex = REnemies[k].x + (ew >> 1);
		ey = REnemies[k].y + (eh >> 1);
		dx = ex - cx; if (dx < 0) dx = -dx;
		dy = ey - cy; if (dy < 0) dy = -dy;
		if (dx <= 14 && dy <= 14)
		{
			REnemies[k].hp -= (int16_t)splashDmg;
			if (REnemies[k].hp <= 0)
			{
				OnEnemyKilled(&REnemies[k], ew, eh);
			}
		}
	}
}

/* ================= 能量扫描线清屏大招 (从己方左侧向敌方右侧横扫清屏!) ================= */
static void Trigger_Bomb(void)
{
	if (ShipBombs == 0 || BombActive)
	{
		return;
	}
	ShipBombs--;
	BombActive = 1;
	BombScanX = 0;
	BombHitMask = 0;
	if (InvTimer < 24) InvTimer = 24;
}

static void Update_BombScan(void)
{
	uint8_t i;
	int16_t ew, eh;

	if (!BombActive) return;

	BombScanX += 6;

	/* 扫描线经过处，立即清除所有敌方弹幕 */
	for (i = 0; i < MAX_EBULLETS; i++)
	{
		if (EBullets[i].active && EBullets[i].x <= BombScanX)
		{
			EBullets[i].active = 0;
		}
	}

	/* 扫描线经过处，逐个爆破敌机（Boss 扣重伤，杂兵直接清屏） */
	for (i = 0; i < MAX_RENEMIES; i++)
	{
		if (!REnemies[i].active) continue;
		if (BombHitMask & (uint8_t)(1U << i)) continue;
		if (REnemies[i].x <= BombScanX)
		{
			BombHitMask |= (uint8_t)(1U << i);
			if (REnemies[i].type == ENEMY_BOSS) { ew = 14; eh = 14; }
			else if (REnemies[i].type == ENEMY_HEAVY) { ew = 9; eh = 9; }
			else if (REnemies[i].type == ENEMY_WAVE) { ew = 7; eh = 7; }
			else { ew = 6; eh = 5; }

			REnemies[i].hp -= 20;
			AddExplosion(REnemies[i].x + (ew >> 1), REnemies[i].y + (eh >> 1), 1);
			if (REnemies[i].hp <= 0)
			{
				OnEnemyKilled(&REnemies[i], ew, eh);
			}
		}
	}

	if (BombScanX >= RD_PLAY_W)
	{
		BombActive = 0;
	}
}

/* ================= 按战机形态开火 (高频连发!) ================= */
static void Player_Fire(void)
{
	ShotStep++;

	if (ShipType == SHIP_SPREAD)
	{
		/* 散弹战机: 超高频多向扇形火神弹 */
		FireCd = 2;
		if (WeaponLv == 1)
		{
			SpawnPlayerBullet(ShipX + 9, ShipY + 2, 6, 0, PB_NORMAL, 1, 0);
			SpawnPlayerBullet(ShipX + 9, ShipY + 4, 6, 0, PB_NORMAL, 1, 0);
		}
		else if (WeaponLv == 2)
		{
			SpawnPlayerBullet(ShipX + 9, ShipY + 3, 6, 0, PB_NORMAL, 1, 0);
			SpawnPlayerBullet(ShipX + 7, ShipY + 1, 6, -1, PB_NORMAL, 1, 0);
			SpawnPlayerBullet(ShipX + 7, ShipY + 5, 6, 1, PB_NORMAL, 1, 0);
		}
		else
		{
			SpawnPlayerBullet(ShipX + 10, ShipY + 3, 6, 0, PB_NORMAL, 1, 0);
			SpawnPlayerBullet(ShipX + 8, ShipY + 1, 6, -1, PB_NORMAL, 1, 0);
			SpawnPlayerBullet(ShipX + 8, ShipY + 5, 6, 1, PB_NORMAL, 1, 0);
			SpawnPlayerBullet(ShipX + 6, ShipY, 5, -2, PB_NORMAL, 1, 0);
			SpawnPlayerBullet(ShipX + 6, ShipY + 6, 5, 2, PB_NORMAL, 1, 0);
		}
	}
	else if (ShipType == SHIP_LASER)
	{
		/* 激光战机: 超高速穿透脉冲激光束 */
		FireCd = 2;
		if (WeaponLv == 1)
		{
			SpawnPlayerBullet(ShipX + 10, ShipY + 4, 9, 0, PB_LASER, 2, 1);
		}
		else if (WeaponLv == 2)
		{
			SpawnPlayerBullet(ShipX + 10, ShipY + 1, 9, 0, PB_LASER, 2, 1);
			SpawnPlayerBullet(ShipX + 10, ShipY + 7, 9, 0, PB_LASER, 2, 1);
		}
		else
		{
			SpawnPlayerBullet(ShipX + 10, ShipY + 4, 9, 0, PB_LASER_BIG, 3, 1);
			SpawnPlayerBullet(ShipX + 10, ShipY + 1, 9, 0, PB_LASER, 2, 1);
			SpawnPlayerBullet(ShipX + 10, ShipY + 7, 9, 0, PB_LASER, 2, 1);
		}
	}
	else if (ShipType == SHIP_MISSILE)
	{
		/* 导弹战机: 高频机头机炮 + 双翼重型爆破导弹 */
		FireCd = 2;
		SpawnPlayerBullet(ShipX + 10, ShipY + 4, 6, 0, PB_NORMAL, 1, 0);
		SpawnPlayerBullet(ShipX + 10, ShipY + 6, 6, 0, PB_NORMAL, 1, 0);
		if (WeaponLv == 1)
		{
			if ((ShotStep & 1) == 0)
			{
				int16_t my = (ShotStep & 2) ? (ShipY + 1) : (ShipY + 9);
				SpawnPlayerBullet(ShipX + 8, my, 5, 0, PB_MISSILE, 3, 0);
			}
		}
		else if (WeaponLv == 2)
		{
			if ((ShotStep & 1) == 0)
			{
				SpawnPlayerBullet(ShipX + 8, ShipY + 1, 5, 0, PB_MISSILE, 3, 0);
				SpawnPlayerBullet(ShipX + 8, ShipY + 9, 5, 0, PB_MISSILE, 3, 0);
			}
		}
		else
		{
			SpawnPlayerBullet(ShipX + 11, ShipY + 5, 6, 0, PB_NORMAL, 1, 0);
			if ((ShotStep & 1) == 0)
			{
				SpawnPlayerBullet(ShipX + 8, ShipY + 1, 5, -1, PB_MISSILE, 4, 0);
				SpawnPlayerBullet(ShipX + 8, ShipY + 9, 5, 1, PB_MISSILE, 4, 0);
			}
		}
	}
	else
	{
		/* 僚机战机: 主机 + 上下两架浮游僚机高频同步弹幕 */
		int16_t wy1 = ShipY - 5;
		int16_t wy2 = ShipY + 11;
		FireCd = 2;

		/* 主机火力 */
		if (WeaponLv == 1)
		{
			SpawnPlayerBullet(ShipX + 9, ShipY + 3, 6, 0, PB_NORMAL, 1, 0);
		}
		else
		{
			SpawnPlayerBullet(ShipX + 9, ShipY + 2, 6, 0, PB_NORMAL, 1, 0);
			SpawnPlayerBullet(ShipX + 9, ShipY + 4, 6, 0, PB_NORMAL, 1, 0);
		}

		/* 双浮游僚机同步齐射 */
		if (wy1 >= 9)
		{
			SpawnPlayerBullet(ShipX + 6, wy1, 6, 0, PB_WING, 1, 0);
			if (WeaponLv >= 3)
			{
				SpawnPlayerBullet(ShipX + 6, wy1, 5, -1, PB_WING, 1, 0);
			}
		}
		if (wy2 <= 62)
		{
			SpawnPlayerBullet(ShipX + 6, wy2, 6, 0, PB_WING, 1, 0);
			if (WeaponLv >= 3)
			{
				SpawnPlayerBullet(ShipX + 6, wy2, 5, 1, PB_WING, 1, 0);
			}
		}
	}
}

/* ================= 逻辑更新 ================= */
static void Raiden_UpdatePlay(uint8_t key)
{
	uint8_t i, j;
	int16_t sw, sh;

	FrameTick++;
	GetShipSize(&sw, &sh);

	/* 1. 星空滚动 (左侧空战区 0..99) */
	for (i = 0; i < MAX_STARS; i++)
	{
		Stars[i].x -= Stars[i].speed;
		if (Stars[i].x < 0)
		{
			Stars[i].x = (int16_t)(RD_PLAY_W - 1);
			Stars[i].y = (int16_t)(RdRand() % 64);
		}
	}

	/* 2. 战机八方向移动 (全高 0..63 空域) */
	if ((key & KEY_LEFT)  && ShipX > 3)  ShipX -= 3;
	if ((key & KEY_RIGHT) && ShipX < 68) ShipX += 3;
	if ((key & KEY_UP)    && ShipY > 2)  ShipY -= 3;
	if ((key & KEY_DOWN)  && ShipY < (int16_t)(62 - sh)) ShipY += 3;
	if (ShipY > (int16_t)(62 - sh)) ShipY = (int16_t)(62 - sh);

	/* A 或 B 键短按释放全屏核弹 */
	if ((key & (KEY_A | KEY_B)) && PrevBombKey == 0)
	{
		Trigger_Bomb();
	}
	PrevBombKey = (key & (KEY_A | KEY_B)) ? 1 : 0;

	/* 3. 高频自动连发 */
	if (FireCd > 0)
	{
		FireCd--;
	}
	else
	{
		Player_Fire();
	}

	/* 4. 更新玩家子弹 */
	for (i = 0; i < MAX_PBULLETS; i++)
	{
		if (!PBullets[i].active) continue;
		PBullets[i].x += PBullets[i].vx;
		PBullets[i].y += PBullets[i].vy;
		if (PBullets[i].x > (RD_PLAY_W - 2) || PBullets[i].y < 0 || PBullets[i].y > 63)
		{
			PBullets[i].active = 0;
		}
	}

	/* 5. 更新敌方子弹 & 子弹互相抵消 & 玩家碰撞检测 */
	for (i = 0; i < MAX_EBULLETS; i++)
	{
		if (!EBullets[i].active) continue;
		EBullets[i].x += EBullets[i].vx;
		EBullets[i].y += EBullets[i].vy;
		if (EBullets[i].x < 0 || EBullets[i].y < 0 || EBullets[i].y > 63)
		{
			EBullets[i].active = 0;
			continue;
		}
		/* 玩家子弹与敌方子弹相互抵消 (覆盖整帧扫过区间，绝不漏判!) */
		for (j = 0; j < MAX_PBULLETS; j++)
		{
			int16_t xMin, xMax, yDiff;
			if (!PBullets[j].active) continue;
			xMin = (int16_t)(PBullets[j].x - PBullets[j].vx - 2);
			xMax = (int16_t)(PBullets[j].x + ((PBullets[j].type == PB_LASER || PBullets[j].type == PB_LASER_BIG) ? 9 : 4));
			yDiff = (int16_t)(EBullets[i].y - PBullets[j].y);
			if (yDiff < 0) yDiff = (int16_t)(-yDiff);
			if (EBullets[i].x >= xMin && EBullets[i].x <= xMax && yDiff <= 3)
			{
				EBullets[i].active = 0;
				if (!PBullets[j].pierce) PBullets[j].active = 0;
				AddExplosion(EBullets[i].x, EBullets[i].y, 0);
				break;
			}
		}
		if (!EBullets[i].active) continue;
		if (InvTimer == 0 &&
			EBullets[i].x >= ShipX + 1 && EBullets[i].x <= ShipX + sw - 2 &&
			EBullets[i].y >= ShipY + 1 && EBullets[i].y <= ShipY + sh - 2)
		{
			EBullets[i].active = 0;
			ShipHP--;
			InvTimer = 25;
			AddExplosion(ShipX + (sw >> 1), ShipY + (sh >> 1), 1);
			if (WeaponLv > 1) WeaponLv--;
			if (ShipHP <= 0)
			{
				ShipHP = 0;
				RdState = RD_OVER;
				return;
			}
		}
	}

	/* 6. 生成敌机 / Boss */
	if (!BossAlive && Score >= NextBossScore)
	{
		SpawnEnemy(1);
	}
	else if (SpawnCd > 0)
	{
		SpawnCd--;
	}
	else
	{
		SpawnEnemy(0);
		SpawnCd = (Score > 250) ? 10 : 15;
	}

	/* 7. 更新敌机移动、开火、与子弹/玩家碰撞 */
	for (i = 0; i < MAX_RENEMIES; i++)
	{
		int16_t ew, eh;
		if (!REnemies[i].active) continue;

		if (REnemies[i].type == ENEMY_BOSS)
		{
			ew = 14; eh = 14;
			if (REnemies[i].x > 88)
			{
				REnemies[i].x -= 1;
			}
			else
			{
				REnemies[i].y += REnemies[i].vy;
				if (REnemies[i].y <= 4 || REnemies[i].y >= 46)
				{
					REnemies[i].vy = -REnemies[i].vy;
				}
			}
			if (REnemies[i].shootCd > 0)
			{
				REnemies[i].shootCd--;
			}
			else
			{
				REnemies[i].shootCd = 18;
				SpawnEnemyBullet(REnemies[i].x - 1, REnemies[i].y + 6, -3, 0);
				SpawnEnemyBullet(REnemies[i].x - 1, REnemies[i].y + 4, -3, -1);
				SpawnEnemyBullet(REnemies[i].x - 1, REnemies[i].y + 8, -3, 1);
			}
		}
		else if (REnemies[i].type == ENEMY_HEAVY)
		{
			ew = 9; eh = 9;
			REnemies[i].x -= 1;
			if (REnemies[i].shootCd > 0)
			{
				REnemies[i].shootCd--;
			}
			else
			{
				REnemies[i].shootCd = 24;
				SpawnEnemyBullet(REnemies[i].x - 1, REnemies[i].y + 2, -3, 0);
				SpawnEnemyBullet(REnemies[i].x - 1, REnemies[i].y + 6, -3, 0);
			}
		}
		else if (REnemies[i].type == ENEMY_WAVE)
		{
			ew = 7; eh = 7;
			REnemies[i].x -= 2;
			REnemies[i].y += REnemies[i].vy;
			if (REnemies[i].y <= 2 || REnemies[i].y >= 55)
			{
				REnemies[i].vy = -REnemies[i].vy;
			}
			if (REnemies[i].shootCd > 0)
			{
				REnemies[i].shootCd--;
			}
			else
			{
				REnemies[i].shootCd = 26;
				SpawnEnemyBullet(REnemies[i].x - 1, REnemies[i].y + 3, -3, 0);
			}
		}
		else
		{
			ew = 6; eh = 5;
			REnemies[i].x -= 3;
		}

		if (REnemies[i].x < -14)
		{
			REnemies[i].active = 0;
			continue;
		}

		/* 玩家子弹击中敌机 */
		for (j = 0; j < MAX_PBULLETS; j++)
		{
			int16_t bw;
			if (!PBullets[j].active) continue;
			bw = (PBullets[j].type == PB_LASER || PBullets[j].type == PB_LASER_BIG) ? 8 : 4;
			if (PBullets[j].x + bw >= REnemies[i].x && PBullets[j].x <= REnemies[i].x + ew &&
				PBullets[j].y >= REnemies[i].y - 1 && PBullets[j].y <= REnemies[i].y + eh)
			{
				uint8_t btype = PBullets[j].type;
				uint8_t bdmg = PBullets[j].dmg;

				/* 非穿透子弹或打中 Boss 时消失 */
				if (!PBullets[j].pierce || REnemies[i].type == ENEMY_BOSS)
				{
					PBullets[j].active = 0;
				}
				REnemies[i].hp -= (int16_t)bdmg;

				if (btype == PB_MISSILE)
				{
					MissileSplash(PBullets[j].x + 2, PBullets[j].y, (uint8_t)(WeaponLv >= 3 ? 3 : 2), i);
				}

				if (REnemies[i].hp <= 0)
				{
					OnEnemyKilled(&REnemies[i], ew, eh);
					break;
				}
			}
		}

		/* 敌机撞击玩家战机 */
		if (REnemies[i].active && InvTimer == 0 &&
			ShipX + 1 < REnemies[i].x + ew && ShipX + sw - 1 > REnemies[i].x &&
			ShipY + 1 < REnemies[i].y + eh && ShipY + sh - 1 > REnemies[i].y)
		{
			if (REnemies[i].type != ENEMY_BOSS)
			{
				REnemies[i].active = 0;
			}
			ShipHP--;
			InvTimer = 25;
			AddExplosion(ShipX + (sw >> 1), ShipY + (sh >> 1), 1);
			if (WeaponLv > 1) WeaponLv--;
			if (ShipHP <= 0)
			{
				ShipHP = 0;
				RdState = RD_OVER;
				return;
			}
		}
	}

	/* 8. 道具掉落与拾取 (吃不同装备 -> 战机变形 + 换武器!) */
	for (i = 0; i < MAX_DROPS; i++)
	{
		if (!Drops[i].active) continue;
		Drops[i].x -= 1;
		if (Drops[i].x < -8)
		{
			Drops[i].active = 0;
			continue;
		}
		if (ShipX < Drops[i].x + 8 && ShipX + sw > Drops[i].x &&
			ShipY < Drops[i].y + 9 && ShipY + sh > Drops[i].y)
		{
			uint8_t dt = Drops[i].type;
			if (dt >= DROP_SPREAD && dt <= DROP_WINGMAN)
			{
				uint8_t newType = (uint8_t)(dt - DROP_SPREAD);
				if (ShipType == newType)
				{
					if (WeaponLv < 3)
					{
						WeaponLv++;
					}
					else
					{
						Score += 50;
					}
				}
				else
				{
					ShipType = newType;
					MorphTimer = 10;
				}
			}
			else if (dt == DROP_BOMB)
			{
				if (ShipBombs < 5) ShipBombs++;
				else Score += 30;
			}
			else if (dt == DROP_HEAL)
			{
				if (ShipHP < 5) ShipHP++;
				else Score += 30;
			}
			Drops[i].active = 0;
		}
	}

	/* 9. 爆炸动画与计时器 */
	for (i = 0; i < MAX_EXPLOSIONS; i++)
	{
		if (Explosions[i].timer > 0) Explosions[i].timer--;
	}
	if (InvTimer > 0) InvTimer--;
	if (MorphTimer > 0) MorphTimer--;
	Update_BombScan();
}

/* ================= 渲染画面 ================= */
static void Raiden_RenderPlay(void)
{
	uint8_t i;
	char typeChar;

	OLED_ClearBuf();

	/* 星空背景 */
	{
		for (i = 0; i < MAX_STARS; i++)
		{
			OLED_DrawPixel(Stars[i].x, Stars[i].y, 1);
		}

		/* 装备/道具箱 (装备箱闪烁边框更醒目) */
		for (i = 0; i < MAX_DROPS; i++)
		{
			char ch;
			if (!Drops[i].active) continue;
			if (Drops[i].type == DROP_SPREAD) ch = 'S';
			else if (Drops[i].type == DROP_LASER) ch = 'L';
			else if (Drops[i].type == DROP_MISSILE) ch = 'M';
			else if (Drops[i].type == DROP_WINGMAN) ch = 'W';
			else if (Drops[i].type == DROP_BOMB) ch = 'B';
			else ch = '+';

			if (Drops[i].type <= DROP_WINGMAN && ((FrameTick >> 2) & 1))
			{
				/* 装备箱反白脉冲高亮 */
				OLED_FillRect(Drops[i].x, Drops[i].y, 7, 9, 1);
				OLED_DrawChar5x7(Drops[i].x + 1, Drops[i].y + 1, ch, 0);
			}
			else
			{
				OLED_DrawRect(Drops[i].x, Drops[i].y, 7, 9, 1);
				OLED_DrawChar5x7(Drops[i].x + 1, Drops[i].y + 1, ch, 1);
			}
		}

		/* 玩家各类子弹渲染 */
		for (i = 0; i < MAX_PBULLETS; i++)
		{
			int16_t bx, by;
			if (!PBullets[i].active) continue;
			bx = PBullets[i].x;
			by = PBullets[i].y;
			if (PBullets[i].type == PB_LASER)
			{
				OLED_DrawHLine(bx, bx + 7, by, 1);
			}
			else if (PBullets[i].type == PB_LASER_BIG)
			{
				OLED_DrawHLine(bx, bx + 9, by, 1);
				OLED_DrawHLine(bx + 1, bx + 8, by + 1, 1);
			}
			else if (PBullets[i].type == PB_MISSILE)
			{
				/* 粗导弹弹体 + 尾焰 */
				OLED_FillRect(bx, by - 1, 4, 3, 1);
				OLED_DrawPixel(bx + 4, by, 1);
				if (FrameTick & 1) OLED_DrawPixel(bx - 1, by, 1);
			}
			else if (PBullets[i].type == PB_WING)
			{
				OLED_FillRect(bx, by, 2, 2, 1);
			}
			else
			{
				OLED_DrawHLine(bx, bx + 3, by, 1);
			}
		}

		/* 敌方弹幕 */
		for (i = 0; i < MAX_EBULLETS; i++)
		{
			if (!EBullets[i].active) continue;
			OLED_FillRect(EBullets[i].x, EBullets[i].y, 2, 2, 1);
		}

		/* 敌机与 Boss */
		for (i = 0; i < MAX_RENEMIES; i++)
		{
			if (!REnemies[i].active) continue;
			Draw_Enemy(&REnemies[i]);
		}

		/* 爆炸粒子 */
		for (i = 0; i < MAX_EXPLOSIONS; i++)
		{
			int16_t r;
			if (Explosions[i].timer == 0) continue;
			r = (int16_t)((Explosions[i].big ? 9 : 7) - Explosions[i].timer);
			OLED_DrawPixel(Explosions[i].x - r, Explosions[i].y - r, 1);
			OLED_DrawPixel(Explosions[i].x + r, Explosions[i].y - r, 1);
			OLED_DrawPixel(Explosions[i].x - r, Explosions[i].y + r, 1);
			OLED_DrawPixel(Explosions[i].x + r, Explosions[i].y + r, 1);
			OLED_DrawPixel(Explosions[i].x, Explosions[i].y - r, 1);
			OLED_DrawPixel(Explosions[i].x, Explosions[i].y + r, 1);
			if (Explosions[i].big)
			{
				OLED_DrawPixel(Explosions[i].x - r, Explosions[i].y, 1);
				OLED_DrawPixel(Explosions[i].x + r, Explosions[i].y, 1);
			}
		}

		/* 玩家战机 (4种形态动态渲染) */
		Draw_PlayerShip(ShipX, ShipY);

		/* 能量扫描线大招: 从己方左侧向敌方右侧推进的发光扫描光束! */
		if (BombActive)
		{
			int16_t sx = BombScanX;
			int16_t y;
			if (sx >= 0 && sx < RD_PLAY_W) OLED_DrawVLine(sx, 0, 63, 1);
			if (sx - 1 >= 0 && sx - 1 < RD_PLAY_W) OLED_DrawVLine((int16_t)(sx - 1), 0, 63, 1);
			if (sx - 3 >= 0 && sx - 3 < RD_PLAY_W)
			{
				for (y = (int16_t)(FrameTick & 1); y < 64; y += 2)
				{
					OLED_DrawPixel((int16_t)(sx - 3), y, 1);
				}
			}
			if (sx - 5 >= 0 && sx - 5 < RD_PLAY_W)
			{
				for (y = (int16_t)((FrameTick & 3)); y < 64; y += 4)
				{
					OLED_DrawPixel((int16_t)(sx - 5), y, 1);
				}
			}
		}
	}

	/* 最右侧竖屏简略信息栏 (x=106..127，竖屏握持时正位于画面最上方，90度逆时针正立显示!) */
	OLED_FillRect(RD_PLAY_W, 0, (int16_t)(128 - RD_PLAY_W), 64, 0);
	OLED_DrawVLine(RD_PLAY_W, 0, 63, 1);

	if (ShipType == SHIP_SPREAD) typeChar = 'S';
	else if (ShipType == SHIP_LASER) typeChar = 'L';
	else if (ShipType == SHIP_MISSILE) typeChar = 'M';
	else typeChar = 'W';

	/* 竖屏第1行 (顶行 pxTop=126): 分数(4位) | 装备+等级反白徽章(如S1/L2) | 核弹(B2) */
	DrawNumPort(2, 126, Score, 4, 1);

	OLED_FillRect(119, 29, 9, 15, 1);
	DrawCharPort(31, 126, typeChar, 0);
	DrawCharPort(37, 126, (char)('0' + WeaponLv), 0);

	DrawCharPort(49, 126, 'B', 1);
	DrawCharPort(55, 126, (char)('0' + ShipBombs), 1);

	/* 竖屏第2行 (次行 pxTop=115): 生命 H5 | 血条 | BOSS闪烁警报 */
	DrawCharPort(2, 115, 'H', 1);
	DrawCharPort(8, 115, (char)('0' + ShipHP), 1);

	OLED_DrawRect(110, 16, 5, 26, 1);
	if (ShipHP > 0)
	{
		int16_t hw = (int16_t)((ShipHP * 24) / 5);
		if (hw > 24) hw = 24;
		OLED_FillRect(111, 17, 3, hw, 1);
	}

	if (BossAlive)
	{
		uint8_t inv = (FrameTick & 4) ? 1U : 0U;
		if (inv) OLED_FillRect(108, 44, 9, 19, 1);
		DrawCharPort(45, 115, 'B', inv ? 0 : 1);
		DrawCharPort(51, 115, 'O', inv ? 0 : 1);
		DrawCharPort(57, 115, 'S', inv ? 0 : 1);
	}

	/* 长按退出进度条 */
	ExitHold_DrawBar();

	OLED_Update();
}

static void Raiden_RenderOver(void)
{
	OLED_ClearBuf();
	OLED_DrawRect(0, 0, 128, 64, 1);
	OLED_DrawString5x7(28, 12, "GAME OVER!", 1);
	OLED_DrawString5x7(24, 26, "SCORE: ", 1);
	OLED_DrawNum5x7(66, 26, Score, 4, 1);
	OLED_DrawString5x7(14, 42, "A:Retry   1s:Menu", 1);
	ExitHold_DrawBar();
	OLED_Update();
}

/* ================= 主循环 (返回 1 表示退出到主页) ================= */
uint8_t StarJet_Loop(void)
{
	uint8_t key;

	key = Key_GetMask();

	/* 长按 B 或 A 键退出返回主页 */
	if (ExitHold_Update(key))
	{
		return 1;
	}

	if (RdState == RD_PLAY)
	{
		Raiden_UpdatePlay(key);
		Raiden_RenderPlay();
		Delay_ms(20);
	}
	else
	{
		Raiden_RenderOver();
		if ((key & KEY_A) && PrevBombKey == 0)
		{
			Delay_ms(200);
			Raiden_Reset();
		}
		PrevBombKey = (key & KEY_A) ? 1 : 0;
		Delay_ms(30);
	}

	return 0;
}
