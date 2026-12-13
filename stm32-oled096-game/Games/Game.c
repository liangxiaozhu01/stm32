#include "Game.h"
#include "OLED.h"
#include "ADKey.h"
#include "Encoder.h"
#include "Delay.h"
#include "GameMenu.h"

/* ================= 固定点与地图常量 ================= */
#define FP_SHIFT		8
#define FP_ONE			256
#define MAP_W			24
#define MAP_H			24

/* 地图格子类型 */
#define TILE_EMPTY		0	/* 平坦地面 / 屋内地面 */
#define TILE_HOUSE		1	/* 房屋砖墙 */
#define TILE_TREE		2	/* 户外大树 */
#define TILE_BORDER		3	/* 外围围墙 */

/* 游戏状态 */
#define STATE_LOBBY		0	/* 荒野求生准备页面 */
#define STATE_PLAY		1	/* 战斗中 */
#define STATE_WIN		2	/* 生存胜利结算 */
#define STATE_OVER		3	/* 阵亡结算 */
#define STATE_FIREWORKS	4	/* 胜利前 3 秒庆祝烟花 */

/* 10 人混战 = 1 玩家 + 9 NPC（NPC 之间也会互相攻击） */
#define MAX_NPCS		9
#define MAX_MEDKITS		6
#define MAX_SHELLS		6
#define MAX_TREES		20

/* 血量规则：满血 6 点 -> AK(2伤)=3枪死, 狙击枪(3伤)=2枪死 */
#define MAX_HP			6
#define DMG_AK			2
#define DMG_SNIPER		3

#define WPN_AK			0
#define WPN_SNIPER		1

/* 受击来袭方向 */
#define DMG_DIR_NONE	0
#define DMG_DIR_FRONT	1
#define DMG_DIR_BACK	2
#define DMG_DIR_LEFT	3
#define DMG_DIR_RIGHT	4

/* 256 步正弦查找表 (放大 256 倍) */
static const int16_t SinTab[256] = {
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
 * 24x24 户外大地图：
 *   3 = 边界围栏, 1 = 可进入的房子(留门洞), 2 = 户外树林, 0 = 平坦地面/屋内
 */
static const uint8_t OutdoorMap[MAP_H][MAP_W] = {
	{3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3},
	{3,0,0,0,0,0,2,0,0,0,0,0,0,0,0,2,0,0,0,0,0,0,0,3},
	{3,0,1,1,1,1,0,0,0,2,0,0,0,0,0,0,0,1,1,0,1,1,0,3},
	{3,0,1,0,0,1,0,0,0,0,0,0,2,0,0,0,0,1,0,0,0,1,0,3},
	{3,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0,0,1,0,3},
	{3,0,1,1,0,1,0,0,2,0,0,0,0,0,2,0,0,1,1,1,1,1,0,3},
	{3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,3},
	{3,2,0,0,0,0,0,0,0,0,2,0,0,0,0,0,0,0,2,0,0,0,0,3},
	{3,0,0,0,2,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,2,0,3},
	{3,0,0,0,0,0,0,0,1,1,0,1,1,1,0,0,0,0,0,0,0,0,0,3},
	{3,0,2,0,0,0,0,0,1,0,0,0,0,1,0,0,2,0,0,0,0,0,0,3},
	{3,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0,0,0,0,2,0,0,0,3},
	{3,0,0,0,0,2,0,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,3},
	{3,0,0,0,0,0,0,0,1,1,1,0,1,1,0,0,0,0,0,0,2,0,0,3},
	{3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,3},
	{3,0,0,2,0,0,0,0,0,0,0,2,0,0,0,0,0,0,0,0,0,0,0,3},
	{3,0,0,0,0,0,0,2,0,0,0,0,0,0,0,2,0,0,0,0,0,0,0,3},
	{3,0,1,1,1,1,1,0,0,0,0,0,0,0,0,0,0,1,1,1,0,1,0,3},
	{3,0,1,0,0,0,1,0,0,0,2,0,0,0,0,0,0,1,0,0,0,1,0,3},
	{3,0,1,0,0,0,0,0,0,0,0,0,0,2,0,0,0,1,0,0,0,1,0,3},
	{3,0,1,0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,3},
	{3,0,1,1,0,1,1,0,0,2,0,0,0,0,0,0,0,1,1,1,1,1,0,3},
	{3,0,0,0,0,0,0,0,0,0,0,0,2,0,0,0,0,0,0,0,0,0,0,3},
	{3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3}
};

/* 12x16 精致人形士兵点阵（面向正面，右手持枪：头盔+护目镜+颈+双肩+右手端枪+双腿战靴） */
static const uint16_t SpriteSoldierStand[16] = {
	0x01E0,	/* ....####.... 头盔顶 */
	0x03F0,	/* ...######... 头盔 */
	0x0210,	/* ...#....#... 护目镜/脸 */
	0x01E0,	/* ....####.... 下巴 */
	0x00C0,	/* .....##..... 脖子 */
	0x07F8,	/* ..########.. 宽肩 */
	0x03FB,	/* ..######.##. 枪托+手臂 */
	0x0FBB,	/* #####.##.##. 右手端枪瞄准 */
	0x03F0,	/* ...######... 胸甲 */
	0x01E0,	/* ....####.... 腰带 */
	0x03F0,	/* ...######... 胯部 */
	0x0330,	/* ...##..##... 大腿 */
	0x0330,	/* ...##..##... 膝盖 */
	0x0330,	/* ...##..##... 小腿 */
	0x0330,	/* ...##..##... 脚踝 */
	0x0738	/* ..###..###.. 战靴 */
};

static const uint16_t SpriteSoldierRun[16] = {
	0x01E0,	/* ....####.... 头盔顶 */
	0x03F0,	/* ...######... 头盔 */
	0x0210,	/* ...#....#... 脸部 */
	0x01E0,	/* ....####.... 下巴 */
	0x00C0,	/* .....##..... 脖子 */
	0x03F8,	/* ...#######.. 侧身肩 */
	0x07FC,	/* ..#########. 摆臂 */
	0x07E9,	/* ..######..#. 右手抱枪奔跑 */
	0x03F0,	/* ...######... 躯干 */
	0x01E0,	/* ....####.... 腰部 */
	0x01F0,	/* ....#####... 胯部 */
	0x0198,	/* ....##..##.. 跨步大腿 */
	0x030C,	/* ...##....##. 迈腿 */
	0x0604,	/* ..##......#. 奔跑小腿 */
	0x0C06,	/* .##.......## */
	0x0E07	/* ###.....###. 奔跑战靴 */
};

/* 阶段 1：被打翻仰倒/翻飞（双手扬起、身体后仰腾空） */
static const uint16_t SpriteSoldierKnock[16] = {
	0x0000,
	0x0000,
	0x0804,	/* .#.......#.. 双手扬起 */
	0x0C1C,	/* .##....###.. 失衡后仰 */
	0x0638,	/* ..##..###... 头盔歪斜 */
	0x03F0,	/* ...######... */
	0x01F8,	/* ....######.. 躯干倾斜 */
	0x00FE,	/* .....####### */
	0x00FC,	/* .....######. */
	0x01F8,	/* ....######.. 胯部翻起 */
	0x039C,	/* ...###..###. 双腿离地 */
	0x070E,	/* ..###....### */
	0x0606,	/* ..##......## */
	0x0000,
	0x0000,
	0x0000
};

/* 阶段 2：倒地躺平（横卧在地面底部） */
static const uint16_t SpriteSoldierFallen[16] = {
	0x0000,
	0x0000,
	0x0000,
	0x0000,
	0x0000,
	0x0000,
	0x0000,
	0x0000,
	0x0000,
	0x0000,
	0x0000,
	0x00C0,	/* .....##..... 微微隆起 */
	0x07F8,	/* ..########.. 头+躯干横卧 */
	0x0FFF,	/* ############ 全身倒地 */
	0x0E7E,	/* ###..######. 头盔+双腿贴地 */
	0x0000
};

/* 8x8 医疗包像素点阵 */
static const uint8_t SpriteMedkit[8] = {
	0x00, 0x7E, 0x66, 0x7E, 0x5A, 0x42, 0x7E, 0x00
};

/* 12x16 户外大树点阵（圆润茂密树冠 + 细长树干，一眼与方形房子区分！） */
static const uint16_t SpriteTree[16] = {
	0x01E0,	/* ....####.... 树顶 */
	0x07F8,	/* ..########.. */
	0x0DFC,	/* .##.######.. 树叶层次 */
	0x1FFE,	/* ############ */
	0x1FBE,	/* ######.##### */
	0x1FFE,	/* ############ */
	0x0FFC,	/* .##########. */
	0x07F8,	/* ..########.. 树冠底 */
	0x01E0,	/* ....####.... 树枝分叉 */
	0x00C0,	/* .....##..... 树干 */
	0x00C0,	/* .....##..... */
	0x00C0,	/* .....##..... */
	0x00C0,	/* .....##..... */
	0x00C0,	/* .....##..... */
	0x01E0,	/* ....####.... 树根 */
	0x03F0	/* ...######... */
};

typedef struct {
	int16_t x;
	int16_t y;
	int8_t  hp;
	uint8_t alive;
	uint8_t dieTimer;	/* 被击杀后：打翻仰倒 -> 倒地躺平动画计时 */
	uint8_t weapon;		/* 0:AK, 1:狙击 */
	uint8_t moveAngle;
	uint8_t panicTimer;	/* 被打中后惊慌奔跑 */
	uint8_t shootCd;
	uint8_t hitFlash;
} Npc_t;

typedef struct {
	int16_t x;
	int16_t y;
	uint8_t active;
} Medkit_t;

typedef struct {
	int16_t x;
	int16_t y;
	int8_t  vx;
	int8_t  vy;
	uint8_t life;
} Shell_t;

/* ================= 游戏全局状态 ================= */
static uint8_t  GameState;
static int16_t  PlayerX;
static int16_t  PlayerY;
static uint8_t  PlayerAngle;
static int8_t   PlayerHP;
static uint8_t  PlayerWeapon;	/* WPN_AK / WPN_SNIPER */
static uint8_t  ThirdPerson;	/* 0:第一人称, 1:第三人称(仅上半身) */
static uint8_t  ScopeOn;		/* 1:狙击枪 4 倍镜开启 */

static uint8_t  Kills;
static uint8_t  AliveCount;
static uint8_t  FinalRank;
static uint8_t  WinFwTimer;		/* 3 秒烟花倒计时 */
static uint16_t FrameTick;
static uint16_t RngState;

/* 射击 / 后坐力 / 与射速同步的震颤 / 拉栓 / 弹道 / 弹壳 */
static uint8_t  FireCd;
static uint8_t  BoltTimer;
static uint8_t  ScopeCloseDelay;	/* 狙击开枪后延迟关镜，便于在镜内观察弹道与命中 */
static uint8_t  AkRecoil;
static uint8_t  ShakeTimer;
static int8_t   ShakeX;
static int8_t   ShakeY;
static uint8_t  MuzzleFlash;
static uint8_t  HitMarker;
static uint8_t  DamageFlash;
static uint8_t  DamageArcCenter;/* 受击来袭方向在屏幕中央椭圆上的角度 (0=右,64=下/后,128=左,192=上/前) */
static uint8_t  HealToast;
static uint8_t  ViewToast;
static uint8_t  FeedToast;		/* NPC 互杀播报 */

static uint8_t  TracerTimer;
static int16_t  TracerX0, TracerY0, TracerX1, TracerY1;

static uint8_t  WalkBob;
static int32_t  LastEncCnt;

/* 按键长短按状态机 */
static uint8_t  AHoldFrames;
static uint8_t  ALongTriggered;
static uint8_t  BPrevDown;
static uint8_t  SwPrevDown;

typedef struct {
	int16_t x;
	int16_t y;
} Tree_t;

static Npc_t    Npcs[MAX_NPCS];
static Medkit_t Medkits[MAX_MEDKITS];
static Shell_t  Shells[MAX_SHELLS];
static Tree_t   Trees[MAX_TREES];
static uint8_t  TreeCount;

static int16_t  ZBuffer[64];

/* ================= 工具函数 ================= */
static uint16_t GameRand(void)
{
	RngState = (uint16_t)(RngState * 25173U + 13849U);
	return RngState;
}

static int16_t FastSin(uint8_t a) { return SinTab[a]; }
static int16_t FastCos(uint8_t a) { return SinTab[(uint8_t)(a + 64)]; }

static uint8_t MapAt(int16_t fpX, int16_t fpY)
{
	int16_t gx = fpX >> FP_SHIFT;
	int16_t gy = fpY >> FP_SHIFT;
	if (gx < 0 || gx >= MAP_W || gy < 0 || gy >= MAP_H)
	{
		return TILE_BORDER;
	}
	return OutdoorMap[gy][gx];
}

static uint8_t IsWallOrBorder(int16_t fpX, int16_t fpY)
{
	uint8_t t = MapAt(fpX, fpY);
	return (t == TILE_HOUSE || t == TILE_BORDER) ? 1 : 0;
}

static uint8_t IsSolid(int16_t fpX, int16_t fpY)
{
	uint8_t t = MapAt(fpX, fpY);
	if (t == TILE_EMPTY) return 0;
	if (t == TILE_TREE)
	{
		/* 仅中央细树干阻挡视线与子弹，树干两侧可穿透 */
		int16_t lx = (int16_t)((fpX & 0xFF) - 128);
		int16_t ly = (int16_t)((fpY & 0xFF) - 128);
		if (lx < 0) lx = -lx;
		if (ly < 0) ly = -ly;
		return (lx < 20 && ly < 20) ? 1 : 0;
	}
	return 1;
}

static uint8_t CanMoveTo(int16_t x, int16_t y, int16_t r)
{
	uint8_t i;
	int16_t trunkR;
	/* 房屋与外围围墙按整格碰撞 */
	if (IsWallOrBorder(x - r, y - r)) return 0;
	if (IsWallOrBorder(x + r, y - r)) return 0;
	if (IsWallOrBorder(x - r, y + r)) return 0;
	if (IsWallOrBorder(x + r, y + r)) return 0;

	/* 户外大树仅中央细树干有真实树干体积碰撞，紧贴树干两侧即可丝滑通过！ */
	trunkR = (int16_t)(12 + (r >> 2));
	for (i = 0; i < TreeCount; i++)
	{
		int16_t dx = x - Trees[i].x;
		int16_t dy = y - Trees[i].y;
		if (dx < 0) dx = -dx;
		if (dy < 0) dy = -dy;
		if (dx < trunkR && dy < trunkR)
		{
			return 0;
		}
	}
	return 1;
}

static void FindRandomOpenPos(int16_t *outX, int16_t *outY, int16_t minDistFromPlayer)
{
	uint8_t tries;
	int16_t gx, gy, px, py, dx, dy;

	for (tries = 0; tries < 80; tries++)
	{
		gx = (int16_t)(1 + (GameRand() % (MAP_W - 2)));
		gy = (int16_t)(1 + (GameRand() % (MAP_H - 2)));
		if (OutdoorMap[gy][gx] != TILE_EMPTY) continue;

		px = (int16_t)((gx << FP_SHIFT) + 128);
		py = (int16_t)((gy << FP_SHIFT) + 128);
		if (minDistFromPlayer > 0)
		{
			dx = px - PlayerX;
			dy = py - PlayerY;
			if (dx < 0) dx = -dx;
			if (dy < 0) dy = -dy;
			if ((dx + dy) < minDistFromPlayer) continue;
		}
		*outX = px;
		*outY = py;
		return;
	}
	*outX = (2 << FP_SHIFT) + 128;
	*outY = (6 << FP_SHIFT) + 128;
}

static uint8_t HasLineOfSight(int16_t x0, int16_t y0, int16_t x1, int16_t y1)
{
	int16_t dx = x1 - x0;
	int16_t dy = y1 - y0;
	int16_t ax = (dx < 0) ? -dx : dx;
	int16_t ay = (dy < 0) ? -dy : dy;
	int16_t steps = ((ax > ay) ? ax : ay) >> 6;
	int16_t i;

	if (steps < 2) return 1;
	if (steps > 40) steps = 40;
	for (i = 1; i < steps; i++)
	{
		int16_t tx = (int16_t)(x0 + ((int32_t)dx * i) / steps);
		int16_t ty = (int16_t)(y0 + ((int32_t)dy * i) / steps);
		if (IsSolid(tx, ty)) return 0;
	}
	return 1;
}

static void DrawLine2D(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint8_t color)
{
	int16_t dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
	int16_t sx = (x0 < x1) ? 1 : -1;
	int16_t dy = -((y1 > y0) ? (y1 - y0) : (y0 - y1));
	int16_t sy = (y0 < y1) ? 1 : -1;
	int16_t err = dx + dy;
	int16_t e2;

	while (1)
	{
		OLED_DrawPixel(x0, y0, color);
		if (x0 == x1 && y0 == y1) break;
		e2 = (int16_t)(err * 2);
		if (e2 >= dy) { err += dy; x0 += sx; }
		if (e2 <= dx) { err += dx; y0 += sy; }
	}
}

static void SpawnShell(void)
{
	uint8_t i;
	for (i = 0; i < MAX_SHELLS; i++)
	{
		if (Shells[i].life == 0)
		{
			Shells[i].x = (int16_t)(92 + (GameRand() % 8));
			Shells[i].y = (int16_t)(46 + (GameRand() % 4));
			Shells[i].vx = (int8_t)(2 + (GameRand() % 3));
			Shells[i].vy = (int8_t)(-4 - (GameRand() % 2));
			Shells[i].life = 12;
			break;
		}
	}
}

static void UpdateShells(void)
{
	uint8_t i;
	for (i = 0; i < MAX_SHELLS; i++)
	{
		if (Shells[i].life > 0)
		{
			Shells[i].x += Shells[i].vx;
			Shells[i].y += Shells[i].vy;
			Shells[i].vy += 1;
			Shells[i].life--;
			if (Shells[i].y >= 63 || Shells[i].x >= 127)
			{
				Shells[i].life = 0;
			}
		}
	}
}

/* ================= 开局随机初始化 10 人与医疗包 ================= */
static void StartNewMatch(void)
{
	uint8_t i;

	RngState ^= (uint16_t)(TIM2->CNT ^ 0xA531);

	FindRandomOpenPos(&PlayerX, &PlayerY, 0);
	PlayerAngle = (uint8_t)(GameRand() & 0xFF);
	PlayerHP = MAX_HP;
	PlayerWeapon = WPN_AK;
	ThirdPerson = 0;
	ScopeOn = 0;

	Kills = 0;
	AliveCount = MAX_NPCS + 1;	/* 共 10 人 */
	FinalRank = 1;

	FireCd = 0;
	BoltTimer = 0;
	ScopeCloseDelay = 0;
	AkRecoil = 0;
	ShakeTimer = 0;
	ShakeX = 0;
	ShakeY = 0;
	MuzzleFlash = 0;
	HitMarker = 0;
	DamageFlash = 0;
	DamageArcCenter = 192;
	HealToast = 0;
	ViewToast = 0;
	FeedToast = 0;
	TracerTimer = 0;
	WalkBob = 0;

	AHoldFrames = 0;
	ALongTriggered = 0;
	BPrevDown = 0;
	SwPrevDown = 0;
	LastEncCnt = Encoder_GetCount();
	(void)Encoder_CheckButtonClick();

	for (i = 0; i < MAX_SHELLS; i++) Shells[i].life = 0;

	/* 9 名 NPC 随机生成 */
	for (i = 0; i < MAX_NPCS; i++)
	{
		FindRandomOpenPos(&Npcs[i].x, &Npcs[i].y, 640);
		Npcs[i].hp = MAX_HP;
		Npcs[i].alive = 1;
		Npcs[i].dieTimer = 0;
		Npcs[i].weapon = (uint8_t)((i % 3 == 0) ? WPN_SNIPER : WPN_AK);
		Npcs[i].moveAngle = (uint8_t)(GameRand() & 0xFF);
		Npcs[i].panicTimer = 0;
		Npcs[i].shootCd = (uint8_t)(25 + (GameRand() % 45));
		Npcs[i].hitFlash = 0;
	}

	/* 6 个医疗包随机刷新 */
	for (i = 0; i < MAX_MEDKITS; i++)
	{
		FindRandomOpenPos(&Medkits[i].x, &Medkits[i].y, 256);
		Medkits[i].active = 1;
	}

	/* 从 24x24 地图中提取所有大树坐标，供 3D 精灵渲染成真正的茂密大树 */
	TreeCount = 0;
	{
		uint8_t gx, gy;
		for (gy = 0; gy < MAP_H; gy++)
		{
			for (gx = 0; gx < MAP_W; gx++)
			{
				if (OutdoorMap[gy][gx] == TILE_TREE && TreeCount < MAX_TREES)
				{
					Trees[TreeCount].x = (int16_t)((gx << FP_SHIFT) + 128);
					Trees[TreeCount].y = (int16_t)((gy << FP_SHIFT) + 128);
					TreeCount++;
				}
			}
		}
	}

	GameState = STATE_PLAY;
}

/* ================= 玩家开火（更快射速 + 震颤与每发子弹节拍 1:1 同步） ================= */
static void PlayerFire(void)
{
	int8_t bestIdx = -1;
	int32_t bestDist = 0x7FFFFFFF;
	int32_t camCos, camSin;
	int16_t spreadAngle;
	uint8_t fireAngle;
	uint8_t i;
	int16_t hitScreenX = 64;
	int16_t hitScreenY = 32;
	int8_t dmg;

	if (FireCd > 0 || BoltTimer > 0) return;

	if (PlayerWeapon == WPN_AK)
	{
		/* 步枪快速连发（每 2 帧一发），每发精确触发 1 帧脉冲震颤 -> 与射速完全同步！ */
		FireCd = 2;
		dmg = DMG_AK;
		if (AkRecoil < 14) AkRecoil += 3;
		spreadAngle = (int16_t)(((int16_t)(GameRand() % (uint16_t)(AkRecoil * 2 + 1)) - (int16_t)AkRecoil) >> 1);
		ShakeTimer = 1;	/* 单帧脉冲抖动，下一帧复位，严格对齐每次射击节拍 */
		ShakeX = (int8_t)(((GameRand() & 1) ? 1 : -1) * ((AkRecoil > 6) ? 2 : 1));
		ShakeY = (int8_t)(-(1 + (AkRecoil >> 3)));
		MuzzleFlash = 1;
		SpawnShell();
	}
	else
	{
		/* 狙击枪：高精准；开镜射击时先留镜观察弹道与命中，稍后再自动关镜拉栓 */
		FireCd = 3;
		if (ScopeOn)
		{
			ScopeCloseDelay = 13;	/* 保持开镜约 0.35s 观察子弹路径与命中反馈 */
			BoltTimer = 0;
		}
		else
		{
			BoltTimer = 14;
		}
		dmg = DMG_SNIPER;
		spreadAngle = ScopeOn ? 0 : (int16_t)((GameRand() % 3) - 1);
		ShakeTimer = 4;
		ShakeX = (int8_t)((GameRand() & 1) ? 1 : -1);
		ShakeY = -7;	/* 狙击枪更强的向上后坐力抖动 */
		MuzzleFlash = 2;
	}

	fireAngle = (uint8_t)(PlayerAngle + spreadAngle);
	camCos = FastCos(fireAngle);
	camSin = FastSin(fireAngle);

	for (i = 0; i < MAX_NPCS; i++)
	{
		int32_t dx, dy, fwd, right, aimTol;
		if (!Npcs[i].alive) continue;

		dx = Npcs[i].x - PlayerX;
		dy = Npcs[i].y - PlayerY;
		fwd = (dx * camCos + dy * camSin) >> FP_SHIFT;
		right = (-dx * camSin + dy * camCos) >> FP_SHIFT;
		if (fwd < 40 || fwd > 4200) continue;

		aimTol = (PlayerWeapon == WPN_SNIPER && ScopeOn) ? 95 : 130;
		if (right < 0) right = -right;
		if (right * 3 < (fwd * aimTol) / 256 + 60)
		{
			if (fwd < bestDist && HasLineOfSight(PlayerX, PlayerY, Npcs[i].x, Npcs[i].y))
			{
				bestDist = fwd;
				bestIdx = (int8_t)i;
			}
		}
	}

	hitScreenX = (int16_t)(64 + spreadAngle * 2);
	hitScreenY = (int16_t)(32 - (AkRecoil >> 1));
	if (hitScreenX < 10) hitScreenX = 10;
	if (hitScreenX > 118) hitScreenX = 118;

	if (bestIdx >= 0)
	{
		Npcs[bestIdx].hp -= dmg;
		Npcs[bestIdx].hitFlash = (PlayerWeapon == WPN_SNIPER) ? 10 : 5;
		HitMarker = (PlayerWeapon == WPN_SNIPER) ? 10 : 4;

		if (Npcs[bestIdx].hp <= 0)
		{
			/* 击杀：触发向后击飞一小步 + 打翻仰倒再倒地动画 */
			int16_t kx = (int16_t)(Npcs[bestIdx].x + ((camCos * 42) >> FP_SHIFT));
			int16_t ky = (int16_t)(Npcs[bestIdx].y + ((camSin * 42) >> FP_SHIFT));
			if (CanMoveTo(kx, ky, 40))
			{
				Npcs[bestIdx].x = kx;
				Npcs[bestIdx].y = ky;
			}
			Npcs[bestIdx].alive = 0;
			Npcs[bestIdx].dieTimer = 20;	/* 前 10 帧打翻仰倒，后 10 帧倒地躺平 */
			Kills++;
			if (AliveCount > 1) AliveCount--;
			if (AliveCount <= 1)
			{
				ScopeOn = 0;
				WinFwTimer = 15;	/* 防开枪松手误跳过，随后一直放烟花直到按任意键 */
				GameState = STATE_FIREWORKS;
			}
		}
		else
		{
			Npcs[bestIdx].panicTimer = 90;
			Npcs[bestIdx].moveAngle = (uint8_t)(PlayerAngle + 64 + (GameRand() & 0x7F));
		}
	}

	/* 曳光弹道：从真实 3D 枪口飞向准星 */
	TracerTimer = (PlayerWeapon == WPN_SNIPER) ? 8 : 2;
	TracerX0 = ScopeOn ? 64 : (ThirdPerson ? 69 : 80);
	TracerY0 = ScopeOn ? 58 : (ThirdPerson ? 43 : 43);
	TracerX1 = hitScreenX;
	TracerY1 = hitScreenY;
}

/* ================= 更新 NPC 混战 AI（互相攻击 + 攻击玩家）与医疗包 ================= */
static void UpdateWorld(void)
{
	uint8_t i, j;

	/* 拾取医疗包加血 */
	for (i = 0; i < MAX_MEDKITS; i++)
	{
		int16_t dx, dy;
		if (!Medkits[i].active) continue;
		dx = Medkits[i].x - PlayerX;
		dy = Medkits[i].y - PlayerY;
		if (dx < 0) dx = -dx;
		if (dy < 0) dy = -dy;
		if (dx < 110 && dy < 110 && PlayerHP < MAX_HP)
		{
			Medkits[i].active = 0;
			PlayerHP += 3;
			if (PlayerHP > MAX_HP) PlayerHP = MAX_HP;
			HealToast = 25;
		}
	}

	/* 更新 9 名 NPC（会寻找最近的可见目标：玩家或其他 NPC，真正 10 人大逃杀混战！） */
	for (i = 0; i < MAX_NPCS; i++)
	{
		int16_t spd, nx, ny;
		int8_t targetIdx = -2;	/* -2=无目标, -1=玩家, 0..8=其他NPC */
		int16_t bestDist = 1900;
		int16_t dx, dy, dist;

		if (!Npcs[i].alive)
		{
			if (Npcs[i].dieTimer > 0) Npcs[i].dieTimer--;
			continue;
		}

		if (Npcs[i].hitFlash > 0) Npcs[i].hitFlash--;
		if (Npcs[i].shootCd > 0) Npcs[i].shootCd--;

		/* 移动逻辑：受击惊慌奔跑 vs 平时巡逻 */
		if (Npcs[i].panicTimer > 0)
		{
			Npcs[i].panicTimer--;
			spd = 26;
			if ((Npcs[i].panicTimer & 0x1F) == 0)
			{
				Npcs[i].moveAngle = (uint8_t)(Npcs[i].moveAngle + ((GameRand() & 63) - 32));
			}
		}
		else if (AliveCount <= 3)
		{
			/* 决赛圈剩最后 <=3 人：互相暴露位置，敌人主动向玩家包抄靠近！ */
			spd = 14;
			if (((FrameTick + i * 7) & 0x1F) == 0)
			{
				int16_t pdx = PlayerX - Npcs[i].x;
				int16_t pdy = PlayerY - Npcs[i].y;
				int16_t apx = (pdx < 0) ? (int16_t)(-pdx) : pdx;
				int16_t apy = (pdy < 0) ? (int16_t)(-pdy) : pdy;
				uint8_t aimAng;
				if (apx > apy * 2)      aimAng = (pdx >= 0) ? 0 : 128;
				else if (apy > apx * 2) aimAng = (pdy >= 0) ? 64 : 192;
				else if (pdx >= 0)      aimAng = (pdy >= 0) ? 32 : 224;
				else                    aimAng = (pdy >= 0) ? 96 : 160;
				Npcs[i].moveAngle = (uint8_t)(aimAng + ((GameRand() & 31) - 16));
			}
		}
		else
		{
			spd = 9;
			if ((GameRand() & 0x3F) == 0)
			{
				Npcs[i].moveAngle = (uint8_t)(GameRand() & 0xFF);
			}
		}

		nx = (int16_t)(Npcs[i].x + ((FastCos(Npcs[i].moveAngle) * spd) >> FP_SHIFT));
		ny = (int16_t)(Npcs[i].y + ((FastSin(Npcs[i].moveAngle) * spd) >> FP_SHIFT));
		if (CanMoveTo(nx, ny, 48))
		{
			Npcs[i].x = nx;
			Npcs[i].y = ny;
		}
		else
		{
			Npcs[i].moveAngle = (uint8_t)(Npcs[i].moveAngle + 70 + (GameRand() & 63));
		}

		if (Npcs[i].shootCd > 0) continue;

		/* 1) 先评估玩家距离 */
		dx = PlayerX - Npcs[i].x;
		dy = PlayerY - Npcs[i].y;
		if (dx < 0) dx = -dx;
		if (dy < 0) dy = -dy;
		dist = (dx > dy) ? (int16_t)(dx + (dy >> 1)) : (int16_t)(dy + (dx >> 1));
		if (dist < bestDist && HasLineOfSight(Npcs[i].x, Npcs[i].y, PlayerX, PlayerY))
		{
			bestDist = dist;
			targetIdx = -1;
		}

		/* 2) 再评估其他存活 NPC 距离（谁更近打谁！） */
		for (j = 0; j < MAX_NPCS; j++)
		{
			if (j == i || !Npcs[j].alive) continue;
			dx = Npcs[j].x - Npcs[i].x;
			dy = Npcs[j].y - Npcs[i].y;
			if (dx < 0) dx = -dx;
			if (dy < 0) dy = -dy;
			dist = (dx > dy) ? (int16_t)(dx + (dy >> 1)) : (int16_t)(dy + (dx >> 1));
			if (dist < bestDist && HasLineOfSight(Npcs[i].x, Npcs[i].y, Npcs[j].x, Npcs[j].y))
			{
				bestDist = dist;
				targetIdx = (int8_t)j;
			}
		}

		if (targetIdx == -2)
		{
			Npcs[i].shootCd = 18;
			continue;
		}

		/* 向最近目标开火 */
		{
			uint8_t hitChance = (Npcs[i].panicTimer > 0) ? 20 : 38;
			int8_t dmg = (Npcs[i].weapon == WPN_SNIPER) ? DMG_SNIPER : DMG_AK;
			Npcs[i].shootCd = (Npcs[i].weapon == WPN_SNIPER) ? 70 : 38;

			if ((GameRand() % 100) < hitChance)
			{
				if (targetIdx == -1)
				{
					/* 命中玩家：计算攻击者 8 方向相对角度，映射到中央椭圆弧段 (0=右,64=后,128=左,192=前) */
					int32_t adx = Npcs[i].x - PlayerX;
					int32_t ady = Npcs[i].y - PlayerY;
					int32_t pc = FastCos(PlayerAngle);
					int32_t ps = FastSin(PlayerAngle);
					int32_t fwd = (adx * pc + ady * ps) >> FP_SHIFT;
					int32_t rgt = (-adx * ps + ady * pc) >> FP_SHIFT;
					int32_t af = (fwd < 0) ? -fwd : fwd;
					int32_t ar = (rgt < 0) ? -rgt : rgt;

					if (af > (ar * 2))
					{
						DamageArcCenter = (fwd >= 0) ? 192 : 64;	/* 正前 / 正后 */
					}
					else if (ar > (af * 2))
					{
						DamageArcCenter = (rgt >= 0) ? 0 : 128;		/* 正右 / 正左 */
					}
					else
					{
						/* 四个斜向来袭 */
						if (fwd >= 0) DamageArcCenter = (rgt >= 0) ? 224 : 160;
						else          DamageArcCenter = (rgt >= 0) ? 32  : 96;
					}

					PlayerHP -= dmg;
					DamageFlash = 14;
					ShakeTimer = 3;
					ShakeX = (int8_t)((rgt < 0) ? -3 : ((rgt > 0) ? 3 : 0));
					ShakeY = (int8_t)((fwd >= 0) ? 3 : -3);
					if (PlayerHP <= 0)
					{
						PlayerHP = 0;
						FinalRank = AliveCount;
						ScopeOn = 0;
						GameState = STATE_OVER;
						return;
					}
				}
				else
				{
					/* NPC 命中另一个 NPC！ */
					Npcs[targetIdx].hp -= dmg;
					Npcs[targetIdx].hitFlash = 5;
					if (Npcs[targetIdx].hp <= 0)
					{
						Npcs[targetIdx].alive = 0;
						Npcs[targetIdx].dieTimer = 20;
						if (AliveCount > 1) AliveCount--;
						FeedToast = 24;
						if (AliveCount <= 1)
						{
							ScopeOn = 0;
							WinFwTimer = 15;
							GameState = STATE_FIREWORKS;
							return;
						}
					}
					else
					{
						Npcs[targetIdx].panicTimer = 85;
						Npcs[targetIdx].moveAngle = (uint8_t)(GameRand() & 0xFF);
					}
				}
			}
		}
	}
}

/* ================= 第三人称精致上半身（过肩视角，仅上半身，不挡准星） ================= */
static void DrawPlayer3PPUpperBody(int16_t sxOff, int16_t syOff)
{
	int16_t bob = (int16_t)((WalkBob & 4) ? 1 : 0);
	/* 人物正居中于画面中下方，头顶略低于 (64,32) 准星，既居中又不挡瞄准 */
	int16_t cx = (int16_t)(64 + sxOff);
	int16_t topY = (int16_t)(38 + bob + syOff);

	/* 1. 精致圆顶三级头盔 + 护目镜带（加黑边防与实心白地融合） */
	OLED_FillRect((int16_t)(cx - 6), (int16_t)(topY - 1), 13, 11, 0);
	OLED_FillRect((int16_t)(cx - 4), topY, 9, 2, 1);
	OLED_FillRect((int16_t)(cx - 5), (int16_t)(topY + 2), 11, 5, 1);
	OLED_DrawHLine((int16_t)(cx - 4), (int16_t)(cx + 4), (int16_t)(topY + 4), 0);
	OLED_FillRect((int16_t)(cx - 3), (int16_t)(topY + 7), 7, 2, 1);

	/* 2. 颈部与衣领 */
	OLED_FillRect((int16_t)(cx - 2), (int16_t)(topY + 9), 5, 2, 1);

	/* 3. 宽阔肩部 + 战术防弹背心 + 三级包（外围 1px 黑边衬托在实心白地面上！） */
	OLED_FillRect((int16_t)(cx - 11), (int16_t)(topY + 10), 23, 21, 0);
	OLED_FillRect((int16_t)(cx - 9), (int16_t)(topY + 11), 19, 3, 1);
	OLED_FillRect((int16_t)(cx - 10), (int16_t)(topY + 14), 21, 16, 1);
	OLED_DrawRect((int16_t)(cx - 6), (int16_t)(topY + 13), 13, 14, 0);
	OLED_DrawHLine((int16_t)(cx - 5), (int16_t)(cx + 5), (int16_t)(topY + 18), 0);
	OLED_DrawVLine((int16_t)(cx - 7), (int16_t)(topY + 14), (int16_t)(topY + 28), 0);
	OLED_DrawVLine((int16_t)(cx + 7), (int16_t)(topY + 14), (int16_t)(topY + 28), 0);

	/* 4. 右手持枪：枪把在右手 (cx+10, topY+16)，枪口斜向左上方直指中央准星 (64,32)！ */
	if (PlayerWeapon == WPN_AK)
	{
		/* 枪把与右手握持处 */
		OLED_FillRect((int16_t)(cx + 9), (int16_t)(topY + 15), 4, 4, 1);
		/* 黑描边 + 斜向左上指向准星的枪身与枪口 */
		DrawLine2D((int16_t)(cx + 12), (int16_t)(topY + 16), (int16_t)(cx + 7), (int16_t)(topY + 6), 0);
		DrawLine2D((int16_t)(cx + 8), (int16_t)(topY + 16), (int16_t)(cx + 3), (int16_t)(topY + 6), 0);
		DrawLine2D((int16_t)(cx + 10), (int16_t)(topY + 16), (int16_t)(cx + 5), (int16_t)(topY + 6), 1);
		DrawLine2D((int16_t)(cx + 11), (int16_t)(topY + 16), (int16_t)(cx + 6), (int16_t)(topY + 6), 1);
		if (MuzzleFlash > 0)
		{
			OLED_FillRect((int16_t)(cx + 3), (int16_t)(topY + 3), 4, 4, 1);
		}
	}
	else
	{
		int16_t tilt = (BoltTimer > 0) ? 2 : 0;
		/* 枪把在右手 */
		OLED_FillRect((int16_t)(cx + 9), (int16_t)(topY + 15 + tilt), 4, 4, 1);
		/* 黑描边 + 斜向左上直指准星的狙击枪管 */
		DrawLine2D((int16_t)(cx + 12), (int16_t)(topY + 16 + tilt), (int16_t)(cx + 6), (int16_t)(topY + 3 + tilt), 0);
		DrawLine2D((int16_t)(cx + 8), (int16_t)(topY + 16 + tilt), (int16_t)(cx + 2), (int16_t)(topY + 3 + tilt), 0);
		DrawLine2D((int16_t)(cx + 10), (int16_t)(topY + 16 + tilt), (int16_t)(cx + 4), (int16_t)(topY + 3 + tilt), 1);
		DrawLine2D((int16_t)(cx + 11), (int16_t)(topY + 16 + tilt), (int16_t)(cx + 5), (int16_t)(topY + 3 + tilt), 1);
		/* 瞄准镜 */
		DrawLine2D((int16_t)(cx + 11), (int16_t)(topY + 11 + tilt), (int16_t)(cx + 9), (int16_t)(topY + 7 + tilt), 1);
		if (MuzzleFlash > 0)
		{
			OLED_FillRect((int16_t)(cx + 2), (int16_t)(topY + 0 + tilt), 4, 4, 1);
		}
	}
}

/* 狙击镜画中画(PiP)圆形裁剪半高表: floor(sqrt(839 - dx*dx)), |dx| <= 28 */
static const uint8_t kScopeHalfH[29] = {
	28, 28, 28, 28, 28, 28, 28, 28, 27, 27,
	27, 26, 26, 25, 25, 24, 24, 23, 22, 21,
	20, 19, 18, 17, 16, 14, 12, 10,  7
};

static uint8_t InScopeCircle(int16_t x, int16_t y)
{
	int16_t adx = (int16_t)(x - 64);
	int16_t ady = (int16_t)(y - 32);
	if (adx < 0) adx = (int16_t)(-adx);
	if (ady < 0) ady = (int16_t)(-ady);
	return (adx <= 28 && ady <= (int16_t)kScopeHalfH[adx]) ? 1U : 0U;
}

static void ScDrawPixel(int16_t x, int16_t y, uint8_t c, uint8_t clipScope)
{
	if (!clipScope || InScopeCircle(x, y))
	{
		OLED_DrawPixel(x, y, c);
	}
}

static void ScDrawVLine(int16_t x, int16_t y0, int16_t y1, uint8_t c, uint8_t clipScope)
{
	if (clipScope)
	{
		int16_t adx = (int16_t)(x - 64);
		int16_t minY, maxY;
		if (adx < 0) adx = (int16_t)(-adx);
		if (adx > 28) return;
		minY = (int16_t)(32 - (int16_t)kScopeHalfH[adx]);
		maxY = (int16_t)(32 + (int16_t)kScopeHalfH[adx]);
		if (y0 < minY) y0 = minY;
		if (y1 > maxY) y1 = maxY;
		if (y0 > y1) return;
	}
	OLED_DrawVLine(x, y0, y1, c);
}

static void ScDrawVLinePattern(int16_t x, int16_t y0, int16_t y1, uint8_t shade, uint8_t clipScope)
{
	if (clipScope)
	{
		int16_t adx = (int16_t)(x - 64);
		int16_t minY, maxY;
		if (adx < 0) adx = (int16_t)(-adx);
		if (adx > 28) return;
		minY = (int16_t)(32 - (int16_t)kScopeHalfH[adx]);
		maxY = (int16_t)(32 + (int16_t)kScopeHalfH[adx]);
		if (y0 < minY) y0 = minY;
		if (y1 > maxY) y1 = maxY;
		if (y0 > y1) return;
	}
	OLED_DrawVLinePattern(x, y0, y1, shade);
}

/* 3D 场景单次渲染通道：zoomed=0 未放大(1X)，zoomed=1 狙击4倍放大；clipScope=1 仅绘制在镜圈内部 */
static void Render3DPass(int16_t camX, int16_t camY, int16_t camCos, int16_t camSin,
						 int16_t sxOff, int16_t syOff, int16_t horizonY,
						 uint8_t zoomed, uint8_t clipScope)
{
	int16_t col;
	int16_t colStart = clipScope ? 16 : 0;
	int16_t colEnd = clipScope ? 49 : 64;
	uint8_t i;

	/* 1. 远密近疏的 3D 透视细点地面（地平线用轻虚线，避免吞掉远处人物轮廓） */
	if (horizonY >= 9 && horizonY < 64)
	{
		int16_t dy = 3;
		int16_t fwdScroll = (int16_t)((PlayerX * camCos + PlayerY * camSin) >> 12);
		for (col = 0; col < 128; col += 3)
		{
			ScDrawPixel(col, horizonY, 1, clipScope);
		}

		while ((horizonY + dy) < 64)
		{
			int16_t gy = (int16_t)(horizonY + dy);
			int16_t stepX = (int16_t)(3 + (dy >> 2));	/* 远处 3px -> 近处 10px */
			int16_t stepY = (dy < 8) ? 2 : ((dy < 18) ? 2 : 3);
			/* 透视视差：越近的地面随转动与移动滚动越快 */
			int16_t xShift = (int16_t)((((int32_t)PlayerAngle * (dy + 4)) >> 4) % stepX);
			int16_t yPhase = (int16_t)((fwdScroll + dy) & 1);
			int16_t gx;
			if (xShift < 0) xShift += stepX;

			for (gx = (int16_t)(stepX - 1 - xShift + (yPhase ? (stepX >> 1) : 0)); gx < 128; gx += stepX)
			{
				if (gx >= 0)
				{
					ScDrawPixel(gx, gy, 1, clipScope);
					if (dy >= 18 && (gx + 1) < 128)
					{
						ScDrawPixel((int16_t)(gx + 1), gy, 1, clipScope);	/* 近处颗粒略粗，增强纵深立体感 */
					}
				}
			}
			dy += stepY;
		}
	}

	/* 2. 射线投射（仅房屋与围墙作方块墙体，大树改用 3D 精灵渲染出圆润树冠+树干！） */
	for (col = colStart; col < colEnd; col++)
	{
		int16_t rayDelta;
		uint8_t rayAngle;
		int16_t rayCos, raySin;
		int16_t rx = camX, ry = camY;
		int16_t dist = 0;
		uint8_t hitTile = TILE_EMPTY;
		int16_t step;
		int16_t corrDist, wallH, y0, y1, screenX;
		uint8_t shade;

		rayDelta = zoomed ? (int16_t)((col - 32) >> 3) : (int16_t)(((col - 32) * 3) >> 2);
		rayAngle = (uint8_t)(PlayerAngle + rayDelta);
		rayCos = FastCos(rayAngle);
		raySin = FastSin(rayAngle);

		for (step = 0; step < 72; step++)
		{
			int16_t stepLen = (step < 24) ? 28 : 48;
			rx += (int16_t)((rayCos * stepLen) >> FP_SHIFT);
			ry += (int16_t)((raySin * stepLen) >> FP_SHIFT);
			dist += stepLen;
			if (IsWallOrBorder(rx, ry))
			{
				hitTile = MapAt(rx, ry);
				break;
			}
		}

		if (hitTile == TILE_EMPTY)
		{
			ZBuffer[col] = 4096;
			continue;
		}

		corrDist = (int16_t)(((int32_t)dist * FastCos((uint8_t)rayDelta)) >> FP_SHIFT);
		if (corrDist < 48) corrDist = 48;
		ZBuffer[col] = corrDist;

		wallH = zoomed ? (int16_t)(26000L / corrDist) : (int16_t)(8800L / corrDist);
		if (wallH > 62) wallH = 62;

		y0 = (int16_t)(horizonY - (wallH >> 1));
		y1 = (int16_t)(horizonY + (wallH >> 1));
		screenX = (int16_t)(col * 2 + sxOff);

		/* 先清掉墙体区域避免细格地面透出来 */
		ScDrawVLine(screenX, y0, y1, 0, clipScope);
		ScDrawVLine((int16_t)(screenX + 1), y0, y1, 0, clipScope);

		if (hitTile == TILE_HOUSE)
		{
			shade = (corrDist < 320) ? 1 : ((corrDist < 800) ? 2 : 3);
			ScDrawVLinePattern(screenX, y0, y1, shade, clipScope);
			ScDrawVLinePattern((int16_t)(screenX + 1), y0, y1, shade, clipScope);
			ScDrawPixel(screenX, y0, 1, clipScope);
			ScDrawPixel(screenX, y1, 1, clipScope);
		}
		else
		{
			int16_t fy0 = (int16_t)(horizonY - (wallH >> 2));
			ScDrawVLinePattern(screenX, fy0, y1, 3, clipScope);
		}
	}

	/* 2.5 绘制高大户外大树（树干细长、树冠高耸入天，两侧可自由穿行） */
	for (i = 0; i < TreeCount; i++)
	{
		int32_t dx, dy, fwd, right;
		int16_t spScreenX, spH, spW, x0, y0, px, py;

		dx = Trees[i].x - camX;
		dy = Trees[i].y - camY;
		fwd = (dx * camCos + dy * camSin) >> FP_SHIFT;
		if (fwd < 60 || fwd > 3800) continue;
		right = (-dx * camSin + dy * camCos) >> FP_SHIFT;

		if (zoomed)
		{
			spScreenX = (int16_t)(64 + (right * 220L) / fwd + sxOff);
			spH = (int16_t)(34000L / fwd);
		}
		else
		{
			spScreenX = (int16_t)(64 + (right * 68L) / fwd + sxOff);
			spH = (int16_t)(13200L / fwd);
		}
		if (spH < 10) spH = 10;
		if (spH > 60) spH = 60;
		spW = (int16_t)((spH * 5) >> 3);	/* 更挺拔修长的树形比例 */
		if (spW < 6) spW = 6;
		if (spScreenX < -28 || spScreenX > 156) continue;

		x0 = (int16_t)(spScreenX - (spW >> 1));
		y0 = (int16_t)(horizonY - (spH * 3) / 4);	/* 树冠高高探入天空，树根落在地面 */

		for (px = 0; px < spW; px++)
		{
			int16_t drawX = (int16_t)(x0 + px);
			int16_t zCol;
			uint8_t srcCol;
			if (drawX < 0 || drawX >= 128) continue;
			if (clipScope && (drawX < 36 || drawX > 92)) continue;
			zCol = drawX >> 1;
			if (fwd >= ZBuffer[zCol]) continue;

			srcCol = (uint8_t)((px * 12) / spW);
			for (py = 0; py < spH; py++)
			{
				uint8_t srcRow = (uint8_t)((py * 16) / spH);
				if ((SpriteTree[srcRow] >> (11 - srcCol)) & 1U)
				{
					ScDrawPixel(drawX, (int16_t)(y0 + py), 1, clipScope);
				}
			}
		}
	}

	/* 3. 绘制 9 名精致 12x16 人形士兵 NPC */
	for (i = 0; i < MAX_NPCS; i++)
	{
		int32_t dx, dy, fwd, right;
		int16_t spScreenX, spH, spW, x0, y0, py, px;
		const uint16_t *spr;

		if (!Npcs[i].alive && Npcs[i].dieTimer == 0) continue;
		dx = Npcs[i].x - camX;
		dy = Npcs[i].y - camY;
		fwd = (dx * camCos + dy * camSin) >> FP_SHIFT;
		if (fwd < 48 || fwd > 3800) continue;
		right = (-dx * camSin + dy * camCos) >> FP_SHIFT;

		if (zoomed)
		{
			spScreenX = (int16_t)(64 + (right * 220L) / fwd + sxOff);
			spH = (int16_t)(24000L / fwd);
		}
		else
		{
			spScreenX = (int16_t)(64 + (right * 68L) / fwd + sxOff);
			spH = (int16_t)(9000L / fwd);
		}
		if (spH < 9) spH = 9;
		if (spH > 50) spH = 50;
		spW = (int16_t)((spH * 3) >> 2);
		if (spW < 6) spW = 6;
		if (spScreenX < -24 || spScreenX > 152) continue;

		if (!Npcs[i].alive)
		{
			/* 前 10 帧被打翻仰倒（轻微腾空后仰），后 10 帧倒地躺平 */
			spr = (Npcs[i].dieTimer > 10) ? SpriteSoldierKnock : SpriteSoldierFallen;
		}
		else
		{
			spr = (Npcs[i].panicTimer > 0 && ((FrameTick >> 1) & 1)) ? SpriteSoldierRun : SpriteSoldierStand;
		}

		x0 = (int16_t)(spScreenX - (spW >> 1));
		y0 = (int16_t)(horizonY - (spH >> 1) + (spH >> 3));
		if (!Npcs[i].alive && Npcs[i].dieTimer > 10)
		{
			y0 -= 2;	/* 被打翻瞬间轻微腾空 */
		}

		/* 先在可见列清出 1px 黑色隔离底，让远处敌人在墙面/树林/地平线前都能一眼看清！ */
		for (px = -1; px <= spW; px++)
		{
			int16_t drawX = (int16_t)(x0 + px);
			if (drawX < 0 || drawX >= 128) continue;
			if (clipScope && (drawX < 36 || drawX > 92)) continue;
			if (fwd >= ZBuffer[drawX >> 1]) continue;
			ScDrawVLine(drawX, (int16_t)(y0 - 1), (int16_t)(y0 + spH), 0, clipScope);
		}

		for (px = 0; px < spW; px++)
		{
			int16_t drawX = (int16_t)(x0 + px);
			int16_t zCol;
			uint8_t srcCol;
			if (drawX < 0 || drawX >= 128) continue;
			if (clipScope && (drawX < 36 || drawX > 92)) continue;
			zCol = drawX >> 1;
			if (fwd >= ZBuffer[zCol]) continue;

			srcCol = (uint8_t)((px * 12) / spW);
			for (py = 0; py < spH; py++)
			{
				uint8_t srcRow = (uint8_t)((py * 16) / spH);
				if ((spr[srcRow] >> (11 - srcCol)) & 1U)
				{
					uint8_t c = (Npcs[i].hitFlash > 0 && (FrameTick & 1)) ? 0 : 1;
					ScDrawPixel(drawX, (int16_t)(y0 + py), c, clipScope);
				}
			}
		}

		/* 头顶小血条（仅存活且受伤时显示） */
		if (Npcs[i].alive && Npcs[i].hp < MAX_HP && spScreenX > 8 && spScreenX < 120 &&
			(!clipScope || (spScreenX >= 36 && spScreenX <= 92)) && fwd < ZBuffer[spScreenX >> 1])
		{
			int16_t bw = (int16_t)(Npcs[i].hp * 2);
			int16_t bx;
			for (bx = (int16_t)(spScreenX - 6); bx < (int16_t)(spScreenX + 8); bx++)
			{
				ScDrawPixel(bx, (int16_t)(y0 - 4), 1, clipScope);
				ScDrawPixel(bx, (int16_t)(y0 - 2), 1, clipScope);
			}
			ScDrawPixel((int16_t)(spScreenX - 6), (int16_t)(y0 - 3), 1, clipScope);
			ScDrawPixel((int16_t)(spScreenX + 7), (int16_t)(y0 - 3), 1, clipScope);
			for (bx = 0; bx < bw; bx++)
			{
				ScDrawPixel((int16_t)(spScreenX - 5 + bx), (int16_t)(y0 - 3), 1, clipScope);
			}
		}
	}

	/* 3.5 决赛圈 (剩余 <= 3 人): 互相暴露位置 -> 敌人头顶天空显示穿透墙体的向下小箭头 ▼ ! */
	if (AliveCount <= 3)
	{
		int16_t bob = (int16_t)((FrameTick >> 2) & 1);
		for (i = 0; i < MAX_NPCS; i++)
		{
			int32_t dx, dy, fwd, right;
			int16_t ax, ay;
			if (!Npcs[i].alive) continue;

			dx = Npcs[i].x - camX;
			dy = Npcs[i].y - camY;
			fwd = (dx * camCos + dy * camSin) >> FP_SHIFT;
			right = (-dx * camSin + dy * camCos) >> FP_SHIFT;

			ay = (int16_t)(11 + bob);
			if (fwd > 40)
			{
				ax = (int16_t)(64 + (right * (zoomed ? 220L : 68L)) / fwd + sxOff);
				if (ax >= 6 && ax <= 121)
				{
					/* 敌方头顶天空小箭头 ▼ (穿透房屋/树木可见) */
					int16_t k;
					for (k = -2; k <= 2; k++) ScDrawPixel((int16_t)(ax + k), ay, 1, clipScope);
					for (k = -1; k <= 1; k++) ScDrawPixel((int16_t)(ax + k), (int16_t)(ay + 1), 1, clipScope);
					ScDrawPixel(ax, (int16_t)(ay + 2), 1, clipScope);
					ScDrawPixel(ax, (int16_t)(ay - 2), 1, clipScope);
					ScDrawPixel(ax, (int16_t)(ay - 1), 1, clipScope);
				}
				else if (!clipScope && ax < 6 && (FrameTick & 4))
				{
					OLED_DrawChar5x7(2, 11, '<', 1);
				}
				else if (!clipScope && ax > 121 && (FrameTick & 4))
				{
					OLED_DrawChar5x7(121, 11, '>', 1);
				}
			}
			else if (!clipScope && (FrameTick & 4))
			{
				/* 敌人在身后时，在天空左右边缘闪烁箭头提示转身方向 */
				OLED_DrawChar5x7((right < 0) ? 2 : 121, 11, (right < 0) ? '<' : '>', 1);
			}
		}
	}

	/* 4. 绘制医疗包 */
	for (i = 0; i < MAX_MEDKITS; i++)
	{
		int32_t dx, dy, fwd, right;
		int16_t spScreenX, spSize, x0, y0, px, py;

		if (!Medkits[i].active) continue;
		dx = Medkits[i].x - camX;
		dy = Medkits[i].y - camY;
		fwd = (dx * camCos + dy * camSin) >> FP_SHIFT;
		if (fwd < 48 || fwd > 2200) continue;
		right = (-dx * camSin + dy * camCos) >> FP_SHIFT;

		spScreenX = (int16_t)(64 + (right * (zoomed ? 220L : 68L)) / fwd + sxOff);
		spSize = (int16_t)((zoomed ? 9000L : 3200L) / fwd);
		if (spSize < 4) spSize = 4;
		if (spSize > 20) spSize = 20;
		if (spScreenX < -10 || spScreenX > 138) continue;

		x0 = (int16_t)(spScreenX - (spSize >> 1));
		y0 = (int16_t)(horizonY + 6 + (spSize >> 2));
		for (px = 0; px < spSize; px++)
		{
			int16_t drawX = (int16_t)(x0 + px);
			if (drawX < 0 || drawX >= 128) continue;
			if (clipScope && (drawX < 36 || drawX > 92)) continue;
			if (fwd >= ZBuffer[drawX >> 1]) continue;
			for (py = 0; py < spSize; py++)
			{
				if ((SpriteMedkit[(py * 8) / spSize] >> (7 - ((px * 8) / spSize))) & 1U)
				{
					ScDrawPixel(drawX, (int16_t)(y0 + py), 1, clipScope);
				}
			}
		}
	}
}

/* ================= 渲染 3D 户外场景（清晰天空/地面分界 + 房屋/树 + 12x16 士兵） ================= */
static void Render3DScene(void)
{
	int16_t camX = PlayerX;
	int16_t camY = PlayerY;
	int16_t camCos = FastCos(PlayerAngle);
	int16_t camSin = FastSin(PlayerAngle);
	int16_t sxOff = (ShakeTimer > 0) ? ShakeX : 0;
	int16_t syOff = (ShakeTimer > 0) ? ShakeY : 0;
	int16_t horizonY = (int16_t)(32 + syOff);
	uint8_t i;

	/* 第三人称视角：摄像机后移到右肩后方 */
	if (ThirdPerson && !ScopeOn)
	{
		int16_t backDist;
		for (backDist = 150; backDist >= 40; backDist -= 30)
		{
			int16_t tx = (int16_t)(PlayerX - ((camCos * backDist) >> FP_SHIFT));
			int16_t ty = (int16_t)(PlayerY - ((camSin * backDist) >> FP_SHIFT));
			if (CanMoveTo(tx, ty, 32) && HasLineOfSight(PlayerX, PlayerY, tx, ty))
			{
				camX = tx;
				camY = ty;
				break;
			}
		}
	}

	/* 1~4. 先绘制未放大(1X)全屏场景；若开狙击镜，再在镜圈内叠加4倍放大画中画(PiP)！ */
	Render3DPass(camX, camY, camCos, camSin, sxOff, syOff, horizonY, 0, 0);

	if (ScopeOn)
	{
		int16_t x, y;
		/* 清空镜圈内部及 1px 黑色外描边(r2 <= 961)，保留镜外未放大画面 */
		for (y = 1; y < 64; y++)
		{
			int16_t dy = (int16_t)(y - 32);
			int16_t dy2 = (int16_t)(dy * dy);
			for (x = 33; x <= 95; x++)
			{
				int16_t dx = (int16_t)(x - 64);
				if ((dx * dx + dy2) <= 961)
				{
					OLED_DrawPixel(x, y, 0);
				}
			}
		}
		/* 仅在镜圈内部渲染 4X 放大画面 */
		Render3DPass(camX, camY, camCos, camSin, sxOff, syOff, horizonY, 1, 1);
	}

	/* 5. 子弹曳光轨迹 */
	if (TracerTimer > 0)
	{
		DrawLine2D(TracerX0, TracerY0, TracerX1, TracerY1, 1);
	}

	/* 6. 掉落弹壳 */
	for (i = 0; i < MAX_SHELLS; i++)
	{
		if (Shells[i].life > 0)
		{
			OLED_FillRect(Shells[i].x, Shells[i].y, 2, 2, 1);
		}
	}

	/* 7. 4倍狙击镜画中画边框与分划 / 第三人称上半身 / 第一人称持枪 */
	if (ScopeOn)
	{
		int16_t x, y;
		for (y = 1; y < 64; y++)
		{
			int16_t dy = (int16_t)(y - 32);
			int16_t dy2 = (int16_t)(dy * dy);
			for (x = 33; x <= 95; x++)
			{
				int16_t dx = (int16_t)(x - 64);
				int16_t r2 = (int16_t)(dx * dx + dy2);
				if (r2 >= 840 && r2 <= 900)
				{
					OLED_DrawPixel(x, y, 1);
				}
			}
		}
		OLED_DrawHLine(35, 93, 32, 1);
		OLED_DrawVLine(64, 3, 61, 1);
		OLED_DrawHLine(61, 67, 40, 1);
		OLED_DrawHLine(62, 66, 46, 1);
		OLED_FillRect(1, 54, 15, 9, 0);
		OLED_DrawString5x7(2, 55, "4X", 1);
	}
	else if (ThirdPerson)
	{
		DrawPlayer3PPUpperBody(sxOff, syOff);
	}
	else
	{
		/* 第一人称 3D 透视手持枪模：从右下角斜向画面中央准星（近粗远细，直指前方敌人！） */
		int16_t bob = (int16_t)((WalkBob & 4) ? 1 : 0);
		int16_t kick = (ShakeTimer > 0) ? 3 : 0;
		int16_t ox = (int16_t)(kick + sxOff);
		int16_t oy = (int16_t)(bob + kick + syOff);
		int16_t t;

		if (PlayerWeapon == WPN_AK)
		{
			/* 紧凑 3D 透视步枪：枪身到 (90,49)，短枪管到 (80,43) */
			for (t = -4; t <= 4; t++)
			{
				DrawLine2D((int16_t)(112 + t + ox), (int16_t)(63 + oy),
						   (int16_t)(90 + (t >> 1) + ox), (int16_t)(50 + oy), 0);
			}
			for (t = -2; t <= 2; t++)
			{
				DrawLine2D((int16_t)(112 + t + ox), (int16_t)(63 + oy),
						   (int16_t)(90 + (t >> 1) + ox), (int16_t)(50 + oy), 1);
			}
			DrawLine2D((int16_t)(107 + ox), (int16_t)(60 + oy), (int16_t)(92 + ox), (int16_t)(51 + oy), 0);
			DrawLine2D((int16_t)(89 + ox), (int16_t)(49 + oy), (int16_t)(79 + ox), (int16_t)(43 + oy), 0);
			DrawLine2D((int16_t)(92 + ox), (int16_t)(52 + oy), (int16_t)(82 + ox), (int16_t)(46 + oy), 0);
			DrawLine2D((int16_t)(90 + ox), (int16_t)(50 + oy), (int16_t)(80 + ox), (int16_t)(44 + oy), 1);
			DrawLine2D((int16_t)(91 + ox), (int16_t)(51 + oy), (int16_t)(81 + ox), (int16_t)(45 + oy), 1);
			OLED_DrawVLine((int16_t)(82 + ox), (int16_t)(42 + oy), (int16_t)(45 + oy), 1);
			/* 弯弹匣 */
			DrawLine2D((int16_t)(98 + ox), (int16_t)(56 + oy), (int16_t)(95 + ox), (int16_t)(63 + oy), 1);
			DrawLine2D((int16_t)(99 + ox), (int16_t)(56 + oy), (int16_t)(96 + ox), (int16_t)(63 + oy), 1);
			if (MuzzleFlash > 0)
			{
				OLED_FillRect((int16_t)(77 + ox), (int16_t)(41 + oy), 5, 5, 0);
				OLED_FillRect((int16_t)(78 + ox), (int16_t)(42 + oy), 3, 3, 1);
			}
		}
		else
		{
			/* 紧凑 3D 透视狙击枪：枪管比步枪略长至 (77,41)，不显过长 */
			int16_t boltShift = 0;
			int16_t tilt = 0;
			if (BoltTimer > 0)
			{
				boltShift = (BoltTimer > 7) ? (int16_t)(14 - BoltTimer) : (int16_t)BoltTimer;
				tilt = 4;
			}
			for (t = -4; t <= 4; t++)
			{
				DrawLine2D((int16_t)(114 + t + ox), (int16_t)(63 + oy + tilt),
						   (int16_t)(91 + (t >> 1) + ox), (int16_t)(50 + oy + tilt), 0);
			}
			for (t = -2; t <= 2; t++)
			{
				DrawLine2D((int16_t)(114 + t + ox), (int16_t)(63 + oy + tilt),
						   (int16_t)(91 + (t >> 1) + ox), (int16_t)(50 + oy + tilt), 1);
			}
			DrawLine2D((int16_t)(90 + ox), (int16_t)(49 + oy + tilt), (int16_t)(76 + ox), (int16_t)(40 + oy + tilt), 0);
			DrawLine2D((int16_t)(93 + ox), (int16_t)(52 + oy + tilt), (int16_t)(79 + ox), (int16_t)(43 + oy + tilt), 0);
			DrawLine2D((int16_t)(91 + ox), (int16_t)(50 + oy + tilt), (int16_t)(77 + ox), (int16_t)(41 + oy + tilt), 1);
			DrawLine2D((int16_t)(92 + ox), (int16_t)(51 + oy + tilt), (int16_t)(78 + ox), (int16_t)(42 + oy + tilt), 1);
			/* 顶部圆筒狙击镜 */
			DrawLine2D((int16_t)(103 + ox), (int16_t)(52 + oy + tilt), (int16_t)(90 + ox), (int16_t)(44 + oy + tilt), 1);
			DrawLine2D((int16_t)(104 + ox), (int16_t)(51 + oy + tilt), (int16_t)(91 + ox), (int16_t)(43 + oy + tilt), 1);
			/* 拉栓柄动画 */
			OLED_FillRect((int16_t)(100 + boltShift + ox), (int16_t)(55 + (boltShift >> 1) + oy + tilt), 4, 2, 1);
			if (MuzzleFlash > 0)
			{
				OLED_FillRect((int16_t)(74 + ox), (int16_t)(38 + oy + tilt), 5, 5, 0);
				OLED_FillRect((int16_t)(75 + ox), (int16_t)(39 + oy + tilt), 3, 3, 1);
			}
		}
	}

	/* 8. 动态准星 */
	if (!ScopeOn)
	{
		int16_t gap = (int16_t)(2 + ((PlayerWeapon == WPN_AK) ? (AkRecoil >> 1) : 0));
		OLED_DrawHLine((int16_t)(64 - gap - 3), (int16_t)(64 - gap), 32, 1);
		OLED_DrawHLine((int16_t)(64 + gap), (int16_t)(64 + gap + 3), 32, 1);
		OLED_DrawVLine(64, (int16_t)(32 - gap - 3), (int16_t)(32 - gap), 1);
		OLED_DrawVLine(64, (int16_t)(32 + gap), (int16_t)(32 + gap + 3), 1);
	}

	if (HitMarker > 0)
	{
		OLED_DrawPixel(60, 28, 1); OLED_DrawPixel(68, 28, 1);
		OLED_DrawPixel(60, 36, 1); OLED_DrawPixel(68, 36, 1);
	}

	/* 9. 顶部 HUD */
	OLED_FillRect(0, 0, 128, 9, 0);
	OLED_DrawString5x7(1, 1, "HP", 1);
	OLED_DrawRect(14, 1, 26, 7, 1);
	if (PlayerHP > 0)
	{
		OLED_FillRect(16, 3, (int16_t)(PlayerHP * 4), 3, 1);
	}
	OLED_DrawString5x7(44, 1, "ALV:", 1);
	OLED_DrawNum5x7(68, 1, AliveCount, 2, 1);
	OLED_DrawString5x7(86, 1, (PlayerWeapon == WPN_AK) ? "RFL " : "SNP ", 1);
	OLED_DrawString5x7(112, 1, ThirdPerson ? "3P" : "1P", 1);

	if (BoltTimer > 0)
	{
		int16_t bw = (int16_t)(((14 - BoltTimer) * 40) / 14);
		OLED_FillRect(38, 52, 52, 11, 0);
		OLED_DrawRect(38, 52, 52, 11, 1);
		OLED_DrawString5x7(41, 54, "BOLT", 1);
		if (bw > 0) OLED_FillRect(44, 60, bw, 2, 1);
	}
	else if (HealToast > 0)
	{
		OLED_FillRect(44, 12, 40, 10, 0);
		OLED_DrawString5x7(48, 14, "+3 HP!", 1);
	}
	else if (ViewToast > 0)
	{
		OLED_FillRect(38, 12, 52, 10, 0);
		OLED_DrawString5x7(42, 14, ThirdPerson ? "3RD VIEW" : "1ST VIEW", 1);
	}
	else if (FeedToast > 0)
	{
		OLED_FillRect(34, 12, 60, 10, 0);
		OLED_DrawString5x7(38, 14, "NPC DOWN!", 1);
	}

	/* 战术竞技受击提示：屏幕中央椭圆圈 + 来袭方向一段椭圆弧高亮 + 瞬间跳动闪烁 */
	if (DamageFlash > 0)
	{
		int16_t k;
		/* 1. 中弹瞬间屏幕外框闪烁一下 */
		if (DamageFlash >= 12)
		{
			OLED_DrawRect(0, 9, 128, 55, 1);
			OLED_DrawRect(1, 10, 126, 53, 1);
		}
		/* 2. 中央淡淡的虚线椭圆轮廓 (rx=22, ry=14) */
		for (k = 0; k < 256; k += 8)
		{
			int16_t ex = (int16_t)(64 + ((22 * FastCos((uint8_t)k)) >> FP_SHIFT));
			int16_t ey = (int16_t)(32 + ((14 * FastSin((uint8_t)k)) >> FP_SHIFT));
			OLED_DrawPixel(ex, ey, 1);
		}
		/* 3. 来袭方向那一段椭圆边加粗高亮（带黑底隔离更醒目） */
		for (k = -26; k <= 26; k += 2)
		{
			uint8_t ang = (uint8_t)(DamageArcCenter + k);
			int16_t ex = (int16_t)(64 + ((22 * FastCos(ang)) >> FP_SHIFT));
			int16_t ey = (int16_t)(32 + ((14 * FastSin(ang)) >> FP_SHIFT));
			OLED_FillRect((int16_t)(ex - 1), (int16_t)(ey - 1), 3, 3, 1);
		}
	}
}

/* ================= 荒野求生准备页面（精致角色立绘） ================= */
static void RenderLobby(void)
{
	int16_t bob = (int16_t)((FrameTick >> 3) & 1);
	uint8_t r, c;

	OLED_ClearBuf();
	OLED_FillRect(0, 0, 128, 11, 1);
	OLED_DrawString5x7(18, 2, "ISLAND SURVIVAL", 0);

	/* 左侧：2 倍放大绘制精致 12x16 士兵立绘 (24x32) */
	for (r = 0; r < 16; r++)
	{
		uint16_t bits = SpriteSoldierStand[r];
		for (c = 0; c < 12; c++)
		{
			if ((bits >> (11 - c)) & 1U)
			{
				OLED_FillRect((int16_t)(12 + c * 2), (int16_t)(17 + bob + r * 2), 2, 2, 1);
			}
		}
	}

	/* 右侧：战局信息 */
	OLED_DrawString5x7(48, 16, "PLAYERS: 10", 1);
	OLED_DrawString5x7(48, 26, "RIFLE/SNIPER", 1);
	OLED_DrawString5x7(48, 36, "FFA BATTLE", 1);
	OLED_DrawString5x7(48, 45, "ENC:LOOK/FIRE", 1);

	if ((FrameTick & 16) == 0)
	{
		OLED_DrawString5x7(14, 55, "PRESS A/SW READY", 1);
	}

	ExitHold_DrawBar();
	OLED_Update();
}

/* ================= 3 秒华丽炸开烟花（5 组错峰冲天 + 爆闪 + 双层减速流光礼花） ================= */
static void RenderFireworks(void)
{
	static const uint8_t kFwX[5] = { 22, 64, 106, 42, 86 };
	static const uint8_t kFwY[5] = { 22, 16, 20, 26, 18 };
	static const uint8_t kFwOff[5] = { 0, 7, 14, 21, 26 };
	uint8_t fw, ray;
	uint16_t elapsed = FrameTick;

	OLED_ClearBuf();

	for (fw = 0; fw < 5; fw++)
	{
		uint8_t cyc = (uint8_t)((elapsed + kFwOff[fw]) % 32);
		int16_t wave = (int16_t)((elapsed + kFwOff[fw]) / 32);
		int16_t bx = (int16_t)(kFwX[fw] + ((wave & 1) ? 5 : -3));
		int16_t by = (int16_t)(kFwY[fw] + ((wave & 1) ? 3 : -2));

		if (cyc < 7)
		{
			/* 1. 升空尾迹：明亮弹头 + 闪烁拖尾 */
			int16_t ry = (int16_t)(62 - ((int32_t)(62 - by) * cyc) / 7);
			OLED_FillRect((int16_t)(bx - 1), ry, 2, 2, 1);
			OLED_DrawPixel(bx, (int16_t)(ry + 3), 1);
			if ((cyc & 1) == 0) OLED_DrawPixel(bx, (int16_t)(ry + 6), 1);
		}
		else
		{
			/* 2. 炸开阶段 (t = 0..24) */
			int16_t t = (int16_t)(cyc - 7);
			int16_t inv = (int16_t)(24 - t);
			/* 真实先快后慢减速扩张半径：瞬间炸开到 24px 再缓缓悬停飘落 */
			int16_t rOuter = (int16_t)(24 - ((inv * inv) / 24));
			int16_t rInner = (int16_t)((rOuter * 3) >> 3);
			int16_t grav = (int16_t)((t * t) >> 5);

			/* 爆炸瞬间中心强闪光星芒 */
			if (t <= 2)
			{
				OLED_FillRect((int16_t)(bx - 2), (int16_t)(by - 2), 5, 5, 1);
				OLED_DrawHLine((int16_t)(bx - 5), (int16_t)(bx + 5), by, 1);
				OLED_DrawVLine(bx, (int16_t)(by - 5), (int16_t)(by + 5), 1);
			}

			/* 外圈 16 条流光主礼花（带拖尾光轨） */
			for (ray = 0; ray < 16; ray++)
			{
				uint8_t ang = (uint8_t)(ray * 16 + fw * 7);
				int16_t c = FastCos(ang);
				int16_t s = FastSin(ang);
				int16_t xHead = (int16_t)(bx + ((c * rOuter) >> FP_SHIFT));
				int16_t yHead = (int16_t)(by + ((s * rOuter) >> FP_SHIFT) + grav);

				if (t < 17 || ((t + ray) & 1) == 0)
				{
					/* 前半程画 2x2 亮火星头 + 流光尾迹，后半程化作闪烁星尘下坠 */
					if (t < 11)
					{
						int16_t xTail1 = (int16_t)(bx + ((c * (rOuter - 3)) >> FP_SHIFT));
						int16_t yTail1 = (int16_t)(by + ((s * (rOuter - 3)) >> FP_SHIFT) + (grav >> 1));
						int16_t xTail2 = (int16_t)(bx + ((c * (rOuter - 6)) >> FP_SHIFT));
						int16_t yTail2 = (int16_t)(by + ((s * (rOuter - 6)) >> FP_SHIFT) + (grav >> 2));
						OLED_FillRect(xHead, yHead, 2, 2, 1);
						OLED_DrawPixel(xTail1, yTail1, 1);
						if (rOuter > 7) OLED_DrawPixel(xTail2, yTail2, 1);
					}
					else
					{
						OLED_DrawPixel(xHead, yHead, 1);
						if (((t + ray) & 3) == 0)
						{
							OLED_DrawPixel((int16_t)(xHead + 1), (int16_t)(yHead + 1), 1);
						}
					}
				}
			}

			/* 内圈 8 条二次绽放小花蕊 */
			if (t >= 2 && t < 16)
			{
				for (ray = 0; ray < 8; ray++)
				{
					uint8_t ang = (uint8_t)(ray * 32 + 16 + fw * 5);
					int16_t ix = (int16_t)(bx + ((FastCos(ang) * rInner) >> FP_SHIFT));
					int16_t iy = (int16_t)(by + ((FastSin(ang) * rInner) >> FP_SHIFT) + (grav >> 1));
					if (t < 12 || ((t + ray) & 1) == 0)
					{
						OLED_DrawPixel(ix, iy, 1);
					}
				}
			}
		}
	}

	OLED_DrawString5x7(44, 55, "NO.1 !!", 1);
	ExitHold_DrawBar();
	OLED_Update();
}

/* ================= 胜利 / 阵亡结算页面 ================= */
static void RenderEndScreen(uint8_t isWin)
{
	OLED_ClearBuf();
	OLED_DrawRect(0, 0, 128, 64, 1);

	if (isWin)
	{
		OLED_DrawString5x7(18, 8, "VICTORY! #1/10", 1);
		OLED_DrawRect(18, 20, 92, 13, 1);
		OLED_DrawString5x7(28, 23, "CHAMPION #1!", 1);
		OLED_DrawString5x7(34, 37, "KILLS:", 1);
		OLED_DrawNum5x7(72, 37, Kills, 2, 1);
	}
	else
	{
		OLED_DrawString5x7(34, 10, "GAME OVER", 1);
		OLED_DrawString5x7(28, 25, "RANK: #", 1);
		OLED_DrawNum5x7(70, 25, FinalRank, 2, 1);
		OLED_DrawString5x7(82, 25, "/10", 1);
		OLED_DrawString5x7(34, 37, "KILLS:", 1);
		OLED_DrawNum5x7(72, 37, Kills, 2, 1);
	}

	if ((FrameTick & 16) == 0)
	{
		OLED_DrawString5x7(16, 51, "A/SW: LOBBY", 1);
	}

	ExitHold_DrawBar();
	OLED_Update();
}

/* ================= 对外接口 ================= */
void Game_Init(void)
{
	RngState = (uint16_t)(TIM2->CNT ^ 0x5B93);
	FrameTick = 0;
	GameState = STATE_LOBBY;
	LastEncCnt = Encoder_GetCount();
	(void)Encoder_CheckButtonClick();
	AHoldFrames = 0;
	ALongTriggered = 0;
	BPrevDown = 0;
	SwPrevDown = 0;
}

uint8_t Game_Loop(void)
{
	uint8_t keyMask = Key_GetMask();
	uint8_t aDown = (keyMask & KEY_A) ? 1 : 0;
	uint8_t bDown = (keyMask & KEY_B) ? 1 : 0;
	uint8_t swDown = Encoder_IsButtonPressed();
	uint8_t swClick = Encoder_CheckButtonClick();
	int32_t encCnt = Encoder_GetCount();
	int32_t encDelta = encCnt - LastEncCnt;
	LastEncCnt = encCnt;

	FrameTick++;

	/* 未按 A 键时检测长按 B 键 1 秒退出（避免长按 A 切换视角误触退出） */
	if (!aDown)
	{
		if (ExitHold_Update(0))
		{
			return 1;
		}
	}
	else
	{
		ExitHold_Reset();
	}

	if (GameState == STATE_LOBBY)
	{
		if (aDown || swClick)
		{
			while (Key_GetMask() != KEY_NONE || Encoder_IsButtonPressed())
			{
				Delay_ms(10);
			}
			StartNewMatch();
			return 0;
		}
		RenderLobby();
		Delay_ms(25);
		return 0;
	}

	if (GameState == STATE_FIREWORKS)
	{
		RenderFireworks();
		if (WinFwTimer > 0)
		{
			WinFwTimer--;
		}
		else if (keyMask != KEY_NONE || swClick || swDown)
		{
			while (Key_GetMask() != KEY_NONE || Encoder_IsButtonPressed())
			{
				Delay_ms(10);
			}
			GameState = STATE_WIN;
			return 0;
		}
		Delay_ms(30);
		return 0;
	}

	if (GameState == STATE_WIN || GameState == STATE_OVER)
	{
		if (aDown || swClick)
		{
			while (Key_GetMask() != KEY_NONE || Encoder_IsButtonPressed())
			{
				Delay_ms(10);
			}
			GameState = STATE_LOBBY;
			return 0;
		}
		RenderEndScreen((GameState == STATE_WIN) ? 1 : 0);
		Delay_ms(25);
		return 0;
	}

	/* ================= 战斗主循环 ================= */
	if (FireCd > 0) FireCd--;
	if (ScopeCloseDelay > 0)
	{
		ScopeCloseDelay--;
		if (ScopeCloseDelay == 0)
		{
			ScopeOn = 0;		/* 看完弹道与命中后再关狙击镜 */
			BoltTimer = 14;		/* 关镜后进入拉栓上弹动作 */
		}
	}
	if (BoltTimer > 0)
	{
		BoltTimer--;
		if (BoltTimer == 8) SpawnShell();
	}
	if (AkRecoil > 0 && !swDown) AkRecoil--;
	if (ShakeTimer > 0)
	{
		ShakeTimer--;
		if (ShakeY < -1) ShakeY += 2;	/* 狙击强后坐力逐帧平滑回落 */
	}
	if (MuzzleFlash > 0) MuzzleFlash--;
	if (HitMarker > 0) HitMarker--;
	if (DamageFlash > 0) DamageFlash--;
	if (HealToast > 0) HealToast--;
	if (ViewToast > 0) ViewToast--;
	if (FeedToast > 0) FeedToast--;
	if (TracerTimer > 0) TracerTimer--;

	/* 1. 旋转编码器左右转动视角 */
	if (encDelta != 0)
	{
		int32_t step = ScopeOn ? (encDelta * 2) : (encDelta * 6);
		PlayerAngle = (uint8_t)(PlayerAngle + step);
	}

	/* 2. 上下左右 = 前进 / 后退 / 左移 / 右移 */
	{
		int16_t moveSpd = ScopeOn ? 12 : 26;
		int16_t dx = 0, dy = 0;
		int16_t c = FastCos(PlayerAngle);
		int16_t s = FastSin(PlayerAngle);

		if (keyMask & KEY_UP)    { dx += (int16_t)((c * moveSpd) >> FP_SHIFT); dy += (int16_t)((s * moveSpd) >> FP_SHIFT); }
		if (keyMask & KEY_DOWN)  { dx -= (int16_t)((c * moveSpd) >> FP_SHIFT); dy -= (int16_t)((s * moveSpd) >> FP_SHIFT); }
		if (keyMask & KEY_LEFT)  { dx += (int16_t)((s * moveSpd) >> FP_SHIFT); dy -= (int16_t)((c * moveSpd) >> FP_SHIFT); }
		if (keyMask & KEY_RIGHT) { dx -= (int16_t)((s * moveSpd) >> FP_SHIFT); dy += (int16_t)((c * moveSpd) >> FP_SHIFT); }

		if (dx != 0 || dy != 0)
		{
			if (CanMoveTo((int16_t)(PlayerX + dx), PlayerY, 44)) PlayerX += dx;
			if (CanMoveTo(PlayerX, (int16_t)(PlayerY + dy), 44)) PlayerY += dy;
			WalkBob++;
		}
	}

	/* 3. B 键短按切换步枪 / 狙击枪 */
	if (bDown && !BPrevDown)
	{
		PlayerWeapon = (PlayerWeapon == WPN_AK) ? WPN_SNIPER : WPN_AK;
		ScopeOn = 0;
		ScopeCloseDelay = 0;
		AkRecoil = 0;
		BoltTimer = 0;
	}
	BPrevDown = bDown;

	/* 4. A 键：长按切换第一/第三人称；短按狙击枪开关 4 倍镜 */
	if (aDown)
	{
		if (AHoldFrames < 30) AHoldFrames++;
		if (AHoldFrames == 12 && !ALongTriggered)
		{
			ALongTriggered = 1;
			ThirdPerson = (uint8_t)(!ThirdPerson);
			ScopeOn = 0;
			ScopeCloseDelay = 0;
			ViewToast = 25;
		}
	}
	else
	{
		if (AHoldFrames > 0 && !ALongTriggered)
		{
			if (PlayerWeapon == WPN_SNIPER && BoltTimer == 0 && ScopeCloseDelay == 0)
			{
				ScopeOn = (uint8_t)(!ScopeOn);
			}
		}
		AHoldFrames = 0;
		ALongTriggered = 0;
	}

	/* 5. 编码器 SW：
	 *    - AK 模式：单点单发，长按快速连发
	 *    - 狙击枪模式：按下立刻开 4 倍镜 -> 松手开枪 -> 镜内保留片刻看弹道与命中 -> 自动关镜拉栓
	 */
	if (PlayerWeapon == WPN_AK)
	{
		if (swClick || swDown)
		{
			PlayerFire();
		}
	}
	else
	{
		if (swDown)
		{
			if (BoltTimer == 0 && ScopeCloseDelay == 0)
			{
				ScopeOn = 1;
			}
		}
		else if (SwPrevDown)
		{
			if (BoltTimer == 0 && ScopeCloseDelay == 0)
			{
				PlayerFire();
			}
		}
	}
	SwPrevDown = swDown;

	UpdateWorld();
	UpdateShells();

	if (GameState == STATE_PLAY)
	{
		OLED_ClearBuf();
		Render3DScene();
		ExitHold_DrawBar();
		OLED_Update();
	}

	Delay_ms(20);
	return 0;
}
