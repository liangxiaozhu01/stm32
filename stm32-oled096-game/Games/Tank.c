#include "Tank.h"
#include "Tank_Data.h"
#include "OLED.h"
#include "ADKey.h"
#include "Delay.h"
#include "GameMenu.h"

/* ================= 游戏状态常量 ================= */
#define TK_SELECT		0		/* 经典 FC 选关界面 (STAGE 01 ~ 20) */
#define TK_INTRO		1		/* STAGE XX 开场过渡 */
#define TK_PLAY			2		/* 战斗中 */
#define TK_STAGE_CLR	3		/* 过关结算 */
#define TK_OVER			4		/* 失败 (生命耗尽) */
#define TK_WIN			5		/* 通关全部 20 关 */

/* ================= 1:1 FC 战场尺寸 (13x13 网格, 每格 8x8 = 104x104) ================= */
#define MAP_COLS		13
#define MAP_ROWS		13
#define TILE_SZ			8
#define HALF_SZ			4
#define WORLD_W			104		/* 13 * 8 */
#define WORLD_H			104		/* 13 * 8 */
#define VIEW_H			64		/* OLED 高度, 纵向平滑跟随 0..40 */
#define TANK_SZ			7		/* 7x7 碰撞箱(居中在 8x8 通道中不卡墙) */

/* 地图方块类型 */
#define T_EMPTY			0
#define T_BRICK			1		/* 砖墙 (4x4 四象限独立破坏!) */
#define T_STEEL			2		/* 钢墙 (3星坦克可破坏!) */
#define T_WATER			3		/* 河流 (阻挡坦克, 子弹可飞过) */
#define T_TREES			4		/* 树林 (遮挡坦克, 绘制在最上层) */
#define T_ICE			5		/* 冰面 (坦克打滑) */

/* 方向 */
#define DIR_UP			0
#define DIR_RIGHT		1
#define DIR_DOWN		2
#define DIR_LEFT		3

/* 4种经典 FC 敌方坦克 */
#define EN_BASIC		0		/* 普通坦克 (1血, 100分) */
#define EN_FAST			1		/* 高速装甲车 (1血, 2倍速, 200分) */
#define EN_POWER		2		/* 快弹坦克 (1血, 快炮弹, 300分) */
#define EN_ARMOR		3		/* 重装坦克 (4血, 400分) */

/* 5种强化道具 */
#define PU_NONE			0
#define PU_STAR			1		/* S: 五角星升级 (0->1快弹->2双发->3破钢) */
#define PU_HELMET		2		/* H: 钢盔无敌护盾 */
#define PU_TIMER		3		/* T: 时钟定身全屏敌军 */
#define PU_GRENADE		4		/* G: 手雷炸毁全屏敌军 */
#define PU_TANK			5		/* 1: 额外一条命 */

#define MAX_STAGES		20
#define MAX_ENEMIES		4		/* FC 原版同屏最多 4 辆敌方坦克 */
#define MAX_SHELLS		12
#define MAX_TEXPL		6

typedef struct {
	int16_t x;
	int16_t y;
	uint8_t dir;
	uint8_t type;
	int8_t  hp;
	uint8_t active;
	uint8_t spawnAnim;		/* 出生星光闪烁倒计时 */
	uint8_t isPowerUp;		/* 红闪道具坦克 */
	uint8_t shootCd;
	uint8_t turnCd;
	uint8_t moveTick;
} EnemyTank_t;

typedef struct {
	int16_t x;
	int16_t y;
	uint8_t dir;
	uint8_t fromPlayer;
	uint8_t speed;
	uint8_t canSteel;		/* 3星玩家炮弹可打碎钢墙 */
	uint8_t active;
} Shell_t;

typedef struct {
	int16_t x;
	int16_t y;
	uint8_t timer;
	uint8_t big;
} TExpl_t;

typedef struct {
	int16_t x;
	int16_t y;
	uint8_t type;
	uint16_t timer;
} PowerUp_t;

/* ================= 游戏状态变量 ================= */
static uint8_t TkState;
static uint8_t CurStage;			/* 0..19 对应 Stage 1..20 */
static uint8_t TileType[MAP_ROWS][MAP_COLS];
static uint8_t TileMask[MAP_ROWS][MAP_COLS]; /* bit0=TL, bit1=TR, bit2=BL, bit3=BR */

static int16_t PlayerX;
static int16_t PlayerY;
static uint8_t PlayerDir;
static uint8_t PlayerLives;
static uint8_t PlayerTier;			/* 0..3 星级 */
static uint16_t PlayerShield;		/* 无敌护盾倒计时 */
static uint8_t PlayerSlide;			/* 冰面滑行帧数 */
static uint8_t PlayerMoveTick;
static uint8_t PrevKey;
static uint8_t PrevFire;

static EnemyTank_t Enemies[MAX_ENEMIES];
static Shell_t Shells[MAX_SHELLS];
static TExpl_t TExpls[MAX_TEXPL];
static PowerUp_t PowerUp;

static uint8_t EnemiesLeftToSpawn;	/* 20 -> 0 */
static uint8_t EnemiesRemaining;	/* 20 -> 0 */
static uint8_t SpawnTimer;
static uint8_t SpawnSlot;
static uint16_t FreezeTimer;		/* 时钟定身计时 */
static uint8_t StageTimer;
static int16_t CamY;
static uint16_t TkScore;
static uint16_t TkRng;
static uint8_t FrameTick;

static char ToastMsg[14];
static uint8_t ToastTimer;

/* ================= 辅助函数 ================= */
static uint16_t TkRand(void)
{
	TkRng = (uint16_t)(TkRng * 25173U + 13849U);
	return TkRng;
}

static void SetToast(const char *s)
{
	uint8_t i;
	for (i = 0; i < 13 && s[i] != '\0'; i++)
	{
		ToastMsg[i] = s[i];
	}
	ToastMsg[i] = '\0';
	ToastTimer = 40;
}

static void AddTExpl(int16_t x, int16_t y, uint8_t big)
{
	uint8_t i;
	for (i = 0; i < MAX_TEXPL; i++)
	{
		if (TExpls[i].timer == 0)
		{
			TExpls[i].x = x;
			TExpls[i].y = y;
			TExpls[i].timer = big ? 8 : 5;
			TExpls[i].big = big;
			return;
		}
	}
}

static void ResetPlayerPos(void)
{
	PlayerX = 6 * TILE_SZ;			/* P1 出生点: 底部中央 */
	PlayerY = 12 * TILE_SZ;
	PlayerDir = DIR_UP;
	PlayerShield = 90;				/* 出生 2 秒护盾 */
	PlayerSlide = 0;
	CamY = WORLD_H - VIEW_H;		/* 镜头对准底部出生区 */
}

/* 从 ROM 压缩表解码 1:1 关卡地图 (13x13) */
static void LoadStage(uint8_t st)
{
	uint8_t r, c, i;
	uint16_t idx;
	uint8_t rawByte, nib;

	CurStage = st % MAX_STAGES;
	for (r = 0; r < MAP_ROWS; r++)
	{
		for (c = 0; c < MAP_COLS; c++)
		{
			idx = (uint16_t)(r * MAP_COLS + c);
			rawByte = BC_Stages[CurStage][idx >> 1];
			nib = (idx & 1) ? (rawByte & 0x0F) : ((rawByte >> 4) & 0x0F);

			if (nib <= 4)
			{
				TileType[r][c] = T_BRICK;
				if (nib == 0) TileMask[r][c] = 0x0A;		/* BRICK_R */
				else if (nib == 1) TileMask[r][c] = 0x0C;	/* BRICK_B */
				else if (nib == 2) TileMask[r][c] = 0x05;	/* BRICK_L */
				else if (nib == 3) TileMask[r][c] = 0x03;	/* BRICK_T */
				else TileMask[r][c] = 0x0F;					/* FULL BRICK */
			}
			else if (nib <= 9)
			{
				TileType[r][c] = T_STEEL;
				if (nib == 5) TileMask[r][c] = 0x0A;		/* STEEL_R */
				else if (nib == 6) TileMask[r][c] = 0x0C;	/* STEEL_B */
				else if (nib == 7) TileMask[r][c] = 0x05;	/* STEEL_L */
				else if (nib == 8) TileMask[r][c] = 0x03;	/* STEEL_T */
				else TileMask[r][c] = 0x0F;					/* FULL STEEL */
			}
			else if (nib == 10)
			{
				TileType[r][c] = T_WATER;
				TileMask[r][c] = 0x0F;
			}
			else if (nib == 11)
			{
				TileType[r][c] = T_TREES;
				TileMask[r][c] = 0x0F;
			}
			else if (nib == 12)
			{
				TileType[r][c] = T_ICE;
				TileMask[r][c] = 0x0F;
			}
			else
			{
				TileType[r][c] = T_EMPTY;
				TileMask[r][c] = 0x00;
			}
		}
	}

	/* 清除3个敌军出生点与玩家出生点上的阻挡砖块 */
	TileType[0][0] = T_EMPTY;  TileMask[0][0] = 0;
	TileType[0][6] = T_EMPTY;  TileMask[0][6] = 0;
	TileType[0][12] = T_EMPTY; TileMask[0][12] = 0;
	TileType[12][6] = T_EMPTY; TileMask[12][6] = 0;

	for (i = 0; i < MAX_ENEMIES; i++) Enemies[i].active = 0;
	for (i = 0; i < MAX_SHELLS; i++) Shells[i].active = 0;
	for (i = 0; i < MAX_TEXPL; i++) TExpls[i].timer = 0;

	PowerUp.type = PU_NONE;
	PowerUp.timer = 0;
	EnemiesLeftToSpawn = 20;
	EnemiesRemaining = 20;
	SpawnTimer = 15;
	SpawnSlot = 1;		/* 第1辆从正中开始，随后右->左->中循环 */
	FreezeTimer = 0;
	ToastTimer = 0;

	ResetPlayerPos();
}

void Tank_Init(void)
{
	CurStage = 0;
	PlayerLives = 3;
	PlayerTier = 0;
	TkScore = 0;
	PrevKey = 0;
	PrevFire = 0;
	FrameTick = 0;
	TkRng = (uint16_t)(TIM2->CNT ^ 0x3C69);
	TkState = TK_SELECT;
}

/* ================= 4x4 精确子象限碰撞检测 ================= */
static uint8_t SubTileBlocksTank(int16_t px, int16_t py)
{
	int16_t c, r;
	uint8_t t, qx, qy, bit;

	if (px < 0 || py < 0 || px >= WORLD_W || py >= WORLD_H) return 1;
	c = px / TILE_SZ;
	r = py / TILE_SZ;
	t = TileType[r][c];
	if (t == T_EMPTY || t == T_TREES || t == T_ICE) return 0;
	if (t == T_WATER) return 1;

	/* T_BRICK 或 T_STEEL: 检查 4x4 子象限掩码 */
	qx = (uint8_t)((px % TILE_SZ) >= HALF_SZ ? 1 : 0);
	qy = (uint8_t)((py % TILE_SZ) >= HALF_SZ ? 1 : 0);
	bit = (uint8_t)(1U << (qy * 2 + qx));
	return (TileMask[r][c] & bit) ? 1 : 0;
}

static uint8_t RectHitsMap(int16_t x, int16_t y, int16_t w, int16_t h)
{
	if (x < 0 || y < 0 || x + w > WORLD_W || y + h > WORLD_H) return 1;
	/* 检查四角 + 四边中点，确保覆盖 4x4 半格 */
	if (SubTileBlocksTank(x, y)) return 1;
	if (SubTileBlocksTank(x + w - 1, y)) return 1;
	if (SubTileBlocksTank(x, y + h - 1)) return 1;
	if (SubTileBlocksTank(x + w - 1, y + h - 1)) return 1;
	if (SubTileBlocksTank(x + (w >> 1), y)) return 1;
	if (SubTileBlocksTank(x + (w >> 1), y + h - 1)) return 1;
	if (SubTileBlocksTank(x, y + (h >> 1))) return 1;
	if (SubTileBlocksTank(x + w - 1, y + (h >> 1))) return 1;
	return 0;
}

static uint8_t TankOverlap(int16_t x1, int16_t y1, int16_t x2, int16_t y2)
{
	return (x1 < x2 + TANK_SZ && x1 + TANK_SZ > x2 &&
	        y1 < y2 + TANK_SZ && y1 + TANK_SZ > y2) ? 1 : 0;
}

static uint8_t CanTankMove(int16_t nx, int16_t ny, int8_t skipEnemyIdx, uint8_t checkPlayer)
{
	uint8_t i;
	if (RectHitsMap(nx, ny, TANK_SZ, TANK_SZ)) return 0;
	if (checkPlayer && TankOverlap(nx, ny, PlayerX, PlayerY)) return 0;
	for (i = 0; i < MAX_ENEMIES; i++)
	{
		if ((int8_t)i == skipEnemyIdx || !Enemies[i].active || Enemies[i].spawnAnim > 0) continue;
		if (TankOverlap(nx, ny, Enemies[i].x, Enemies[i].y)) return 0;
	}
	return 1;
}

static uint8_t IsOnIce(int16_t x, int16_t y)
{
	int16_t c = (x + 3) / TILE_SZ;
	int16_t r = (y + 3) / TILE_SZ;
	if (c >= 0 && c < MAP_COLS && r >= 0 && r < MAP_ROWS)
	{
		return (TileType[r][c] == T_ICE) ? 1 : 0;
	}
	return 0;
}

/* ================= 道具生成与拾取 ================= */
static void SpawnPowerUp(void)
{
	uint8_t tries;
	int16_t px, py;
	int16_t c, r;

	for (tries = 0; tries < 20; tries++)
	{
		c = (int16_t)(1 + (TkRand() % 11));
		r = (int16_t)(1 + (TkRand() % 10));
		if (TileType[r][c] != T_WATER)
		{
			px = c * TILE_SZ;
			py = r * TILE_SZ;
			PowerUp.x = px;
			PowerUp.y = py;
			PowerUp.type = (uint8_t)(PU_STAR + (TkRand() % 5));
			PowerUp.timer = 450;	/* 存在约 10 秒 */
			return;
		}
	}
}

/* ================= 发射炮弹 ================= */
static void FireShell(int16_t tx, int16_t ty, uint8_t dir, uint8_t fromPlayer,
                      uint8_t speed, uint8_t canSteel)
{
	uint8_t i;
	uint8_t pCount = 0;
	uint8_t maxP;

	if (fromPlayer)
	{
		maxP = (PlayerTier >= 2) ? 2 : 1;
		for (i = 0; i < MAX_SHELLS; i++)
		{
			if (Shells[i].active && Shells[i].fromPlayer) pCount++;
		}
		if (pCount >= maxP) return;
	}

	for (i = 0; i < MAX_SHELLS; i++)
	{
		if (!Shells[i].active)
		{
			Shells[i].active = 1;
			Shells[i].fromPlayer = fromPlayer;
			Shells[i].dir = dir;
			Shells[i].speed = speed;
			Shells[i].canSteel = canSteel;
			Shells[i].x = tx + 3;
			Shells[i].y = ty + 3;
			if (dir == DIR_UP)    Shells[i].y = ty - 1;
			if (dir == DIR_DOWN)  Shells[i].y = ty + TANK_SZ;
			if (dir == DIR_LEFT)  Shells[i].x = tx - 1;
			if (dir == DIR_RIGHT) Shells[i].x = tx + TANK_SZ;
			return;
		}
	}
}

/* ================= 生成原版波次敌军 ================= */
static void SpawnEnemyTank(void)
{
	static const uint8_t SpawnCols[3] = {0, 6, 12};
	uint8_t i, waveIdx, etype;
	int16_t sx, sy;

	if (EnemiesLeftToSpawn == 0) return;

	for (i = 0; i < MAX_ENEMIES; i++)
	{
		if (!Enemies[i].active)
		{
			sx = (int16_t)SpawnCols[SpawnSlot % 3] * TILE_SZ;
			sy = 0;

			/* 若该出生点被其他坦克占用则换槽下次再试 */
			if (TankOverlap(sx, sy, PlayerX, PlayerY))
			{
				SpawnSlot++;
				return;
			}
			{
				uint8_t k;
				for (k = 0; k < MAX_ENEMIES; k++)
				{
					if (Enemies[k].active && TankOverlap(sx, sy, Enemies[k].x, Enemies[k].y))
					{
						SpawnSlot++;
						return;
					}
				}
			}

			waveIdx = (uint8_t)(20 - EnemiesLeftToSpawn);
			etype = (uint8_t)((BC_Waves[CurStage][waveIdx >> 2] >> ((waveIdx & 3) * 2)) & 0x03);

			Enemies[i].active = 1;
			Enemies[i].x = sx;
			Enemies[i].y = sy;
			Enemies[i].dir = DIR_DOWN;
			Enemies[i].type = etype;
			Enemies[i].hp = (etype == EN_ARMOR) ? 4 : 1;
			Enemies[i].spawnAnim = 18;
			/* FC 原版第 4、11、18 辆敌军(剩余 17/10/3)是红闪道具坦克! */
			Enemies[i].isPowerUp = (EnemiesLeftToSpawn == 17 ||
			                        EnemiesLeftToSpawn == 10 ||
			                        EnemiesLeftToSpawn == 3) ? 1 : 0;
			Enemies[i].shootCd = (uint8_t)(20 + (TkRand() % 22));
			Enemies[i].turnCd = (uint8_t)(16 + (TkRand() % 24));
			Enemies[i].moveTick = 0;

			EnemiesLeftToSpawn--;
			SpawnSlot++;
			return;
		}
	}
}

/* ================= 炮弹破坏 4x4 砖墙/钢墙 ================= */
static uint8_t BulletHitTile(int16_t bx, int16_t by, uint8_t dir, uint8_t canSteel)
{
	int16_t c, r;
	uint8_t t, qx, qy, bit, clearMask;

	if (bx < 0 || by < 0 || bx >= WORLD_W || by >= WORLD_H) return 1;
	c = bx / TILE_SZ;
	r = by / TILE_SZ;
	t = TileType[r][c];
	if (t == T_EMPTY || t == T_WATER || t == T_TREES || t == T_ICE) return 0;

	qx = (uint8_t)((bx % TILE_SZ) >= HALF_SZ ? 1 : 0);
	qy = (uint8_t)((by % TILE_SZ) >= HALF_SZ ? 1 : 0);
	bit = (uint8_t)(1U << (qy * 2 + qx));

	if ((TileMask[r][c] & bit) == 0) return 0;

	/* 命中砖墙或钢墙的实心象限 */
	if (t == T_BRICK || (t == T_STEEL && canSteel))
	{
		/* 沿炮弹垂直方向一次炸掉一整条半格(宽度=8px)，方便坦克顺畅穿行 */
		if (dir == DIR_UP || dir == DIR_DOWN)
		{
			clearMask = (qy == 0) ? 0x03 : 0x0C;
		}
		else
		{
			clearMask = (qx == 0) ? 0x05 : 0x0A;
		}
		TileMask[r][c] &= (uint8_t)(~clearMask);
		if (TileMask[r][c] == 0)
		{
			TileType[r][c] = T_EMPTY;
		}
	}
	AddTExpl(bx, by, 0);
	return 1;
}

/* ================= 击毁敌方坦克结算 ================= */
static void KillEnemy(uint8_t idx)
{
	static const uint16_t ScoreTab[4] = {100, 200, 300, 400};
	Enemies[idx].active = 0;
	AddTExpl(Enemies[idx].x + 3, Enemies[idx].y + 3, 1);
	TkScore += ScoreTab[Enemies[idx].type & 3];
	if (EnemiesRemaining > 0) EnemiesRemaining--;
	if (EnemiesRemaining == 0)
	{
		if (CurStage + 1 < MAX_STAGES)
		{
			TkState = TK_STAGE_CLR;
			StageTimer = 55;
		}
		else
		{
			TkState = TK_WIN;
		}
	}
}

/* ================= 主战斗逻辑更新 ================= */
static void Tank_UpdatePlay(uint8_t key)
{
	int16_t nx, ny, targetCam;
	uint8_t i, j, moved, newDir;

	FrameTick++;

	/* 1. 玩家坦克四方向移动 + FC 转弯对齐辅助 + 冰面打滑 */
	moved = 0;
	newDir = PlayerDir;
	if (key & KEY_LEFT)       { newDir = DIR_LEFT;  moved = 1; }
	else if (key & KEY_RIGHT) { newDir = DIR_RIGHT; moved = 1; }
	else if (key & KEY_UP)    { newDir = DIR_UP;    moved = 1; }
	else if (key & KEY_DOWN)  { newDir = DIR_DOWN;  moved = 1; }

	if (moved)
	{
		/* 轴向切换时自动微调对齐到 4px 网格，杜绝卡墙角 */
		if (((newDir == DIR_UP || newDir == DIR_DOWN) &&
		     (PlayerDir == DIR_LEFT || PlayerDir == DIR_RIGHT)))
		{
			int16_t snapX = (int16_t)(((PlayerX + 2) / 4) * 4);
			if (CanTankMove(snapX, PlayerY, -1, 0)) PlayerX = snapX;
		}
		else if (((newDir == DIR_LEFT || newDir == DIR_RIGHT) &&
		          (PlayerDir == DIR_UP || PlayerDir == DIR_DOWN)))
		{
			int16_t snapY = (int16_t)(((PlayerY + 2) / 4) * 4);
			if (CanTankMove(PlayerX, snapY, -1, 0)) PlayerY = snapY;
		}
		PlayerDir = newDir;
		if (IsOnIce(PlayerX, PlayerY)) PlayerSlide = 6;
	}
	else if (PlayerSlide > 0)
	{
		PlayerSlide--;
		moved = 1;
	}

	if (moved)
	{
		PlayerMoveTick++;
		nx = PlayerX;
		ny = PlayerY;
		if (PlayerDir == DIR_LEFT)       nx -= 1;
		else if (PlayerDir == DIR_RIGHT) nx += 1;
		else if (PlayerDir == DIR_UP)    ny -= 1;
		else                             ny += 1;
		if (CanTankMove(nx, ny, -1, 0))
		{
			PlayerX = nx;
			PlayerY = ny;
		}
		/* 再走 1px 让手感更轻快 (每2帧步进3px -> 等效 1.5px/帧) */
		if (PlayerMoveTick & 1)
		{
			nx = PlayerX;
			ny = PlayerY;
			if (PlayerDir == DIR_LEFT)       nx -= 1;
			else if (PlayerDir == DIR_RIGHT) nx += 1;
			else if (PlayerDir == DIR_UP)    ny -= 1;
			else                             ny += 1;
			if (CanTankMove(nx, ny, -1, 0))
			{
				PlayerX = nx;
				PlayerY = ny;
			}
		}
	}

	/* 纵向镜头平滑跟随玩家 (0..40) */
	targetCam = PlayerY - 28;
	if (targetCam < 0) targetCam = 0;
	if (targetCam > WORLD_H - VIEW_H) targetCam = WORLD_H - VIEW_H;
	if (CamY < targetCam)
	{
		CamY += 2;
		if (CamY > targetCam) CamY = targetCam;
	}
	else if (CamY > targetCam)
	{
		CamY -= 2;
		if (CamY < targetCam) CamY = targetCam;
	}

	/* A 键开火 (支持边走边开火) */
	if ((key & KEY_A) && PrevFire == 0)
	{
		uint8_t spd = (PlayerTier >= 1) ? 4 : 3;
		uint8_t stl = (PlayerTier >= 3) ? 1 : 0;
		FireShell(PlayerX, PlayerY, PlayerDir, 1, spd, stl);
	}
	PrevFire = (key & KEY_A) ? 1 : 0;

	/* 各类计时器更新 */
	if (PlayerShield > 0) PlayerShield--;
	if (FreezeTimer > 0) FreezeTimer--;
	if (ToastTimer > 0) ToastTimer--;

	/* 2. 道具拾取判定 */
	if (PowerUp.type != PU_NONE)
	{
		if (PowerUp.timer > 0) PowerUp.timer--;
		if (PowerUp.timer == 0)
		{
			PowerUp.type = PU_NONE;
		}
		else if (TankOverlap(PlayerX, PlayerY, PowerUp.x, PowerUp.y))
		{
			uint8_t pt = PowerUp.type;
			PowerUp.type = PU_NONE;
			TkScore += 500;
			if (pt == PU_STAR)
			{
				if (PlayerTier < 3) PlayerTier++;
				if (PlayerTier == 1) SetToast("STAR: FAST!");
				else if (PlayerTier == 2) SetToast("STAR: 2-SHOT!");
				else SetToast("STAR: STEEL!");
			}
			else if (pt == PU_HELMET)
			{
				PlayerShield = 360;
				SetToast("SHIELD ON!");
			}
			else if (pt == PU_TIMER)
			{
				FreezeTimer = 360;
				SetToast("TIME FREEZE!");
			}
			else if (pt == PU_GRENADE)
			{
				SetToast("BOOM! ALL!");
				for (i = 0; i < MAX_ENEMIES; i++)
				{
					if (Enemies[i].active && Enemies[i].spawnAnim == 0)
					{
						KillEnemy(i);
						if (TkState != TK_PLAY) return;
					}
				}
			}
			else if (pt == PU_TANK)
			{
				if (PlayerLives < 9) PlayerLives++;
				SetToast("1UP! LIFE+1");
			}
		}
	}

	/* 3. 生成敌方坦克 */
	if (SpawnTimer > 0)
	{
		SpawnTimer--;
	}
	else
	{
		SpawnEnemyTank();
		SpawnTimer = 42;
	}

	/* 4. 更新敌方坦克 AI */
	for (i = 0; i < MAX_ENEMIES; i++)
	{
		int16_t ex, ey;
		uint8_t steps, s;
		if (!Enemies[i].active) continue;

		if (Enemies[i].spawnAnim > 0)
		{
			Enemies[i].spawnAnim--;
			continue;
		}

		/* 时钟道具生效期间全屏敌军定身 */
		if (FreezeTimer > 0) continue;

		Enemies[i].moveTick++;
		/* Fast 坦克每帧 2px, 其他坦克每帧 1px */
		steps = (Enemies[i].type == EN_FAST) ? 2 : ((Enemies[i].moveTick & 1) ? 1 : 1);
		if (Enemies[i].type != EN_FAST && (Enemies[i].moveTick % 3) == 0) steps = 0;

		for (s = 0; s < steps; s++)
		{
			ex = Enemies[i].x;
			ey = Enemies[i].y;
			if (Enemies[i].dir == DIR_UP)         ey -= 1;
			else if (Enemies[i].dir == DIR_DOWN)  ey += 1;
			else if (Enemies[i].dir == DIR_LEFT)  ex -= 1;
			else                                  ex += 1;

			if (CanTankMove(ex, ey, (int8_t)i, 1))
			{
				Enemies[i].x = ex;
				Enemies[i].y = ey;
			}
			else
			{
				/* 撞墙转向 (稍微倾向朝玩家方向追击) */
				if ((TkRand() % 3) == 0)
				{
					int16_t dx = PlayerX - Enemies[i].x;
					int16_t dy = PlayerY - Enemies[i].y;
					int16_t adx = (dx >= 0) ? dx : -dx;
					int16_t ady = (dy >= 0) ? dy : -dy;
					if (ady >= adx) Enemies[i].dir = (dy >= 0) ? DIR_DOWN : DIR_UP;
					else Enemies[i].dir = (dx >= 0) ? DIR_RIGHT : DIR_LEFT;
				}
				else
				{
					Enemies[i].dir = (uint8_t)(TkRand() & 3);
				}
				break;
			}
		}

		if (Enemies[i].turnCd > 0)
		{
			Enemies[i].turnCd--;
		}
		else
		{
			Enemies[i].turnCd = (uint8_t)(24 + (TkRand() % 32));
			if ((TkRand() % 3) == 0)
			{
				Enemies[i].dir = (Enemies[i].y < 88) ? DIR_DOWN :
				                 ((Enemies[i].x < 48) ? DIR_RIGHT : DIR_LEFT);
			}
			else
			{
				Enemies[i].dir = (uint8_t)(TkRand() & 3);
			}
		}

		if (Enemies[i].shootCd > 0)
		{
			Enemies[i].shootCd--;
		}
		else
		{
			uint8_t espd = (Enemies[i].type == EN_POWER) ? 4 : 3;
			Enemies[i].shootCd = (uint8_t)(24 + (TkRand() % 28));
			FireShell(Enemies[i].x, Enemies[i].y, Enemies[i].dir, 0, espd, 0);
		}
	}

	/* 5. 更新炮弹与碰撞判定 */
	for (i = 0; i < MAX_SHELLS; i++)
	{
		uint8_t step;
		if (!Shells[i].active) continue;

		/* 逐像素步进防止高速炮弹穿墙 */
		for (step = 0; step < Shells[i].speed; step++)
		{
			if (Shells[i].dir == DIR_UP)         Shells[i].y -= 1;
			else if (Shells[i].dir == DIR_DOWN)  Shells[i].y += 1;
			else if (Shells[i].dir == DIR_LEFT)  Shells[i].x -= 1;
			else                                 Shells[i].x += 1;

			if (Shells[i].x < 0 || Shells[i].y < 0 ||
			    Shells[i].x >= WORLD_W || Shells[i].y >= WORLD_H)
			{
				Shells[i].active = 0;
				break;
			}

			if (BulletHitTile(Shells[i].x, Shells[i].y, Shells[i].dir, Shells[i].canSteel))
			{
				Shells[i].active = 0;
				if (TkState != TK_PLAY) return;
				break;
			}
		}
		if (!Shells[i].active) continue;

		/* 炮弹互相抵消 */
		for (j = i + 1; j < MAX_SHELLS; j++)
		{
			if (!Shells[j].active) continue;
			if (Shells[i].fromPlayer != Shells[j].fromPlayer &&
			    Shells[i].x >= Shells[j].x - 2 && Shells[i].x <= Shells[j].x + 2 &&
			    Shells[i].y >= Shells[j].y - 2 && Shells[i].y <= Shells[j].y + 2)
			{
				Shells[i].active = 0;
				Shells[j].active = 0;
				break;
			}
		}
		if (!Shells[i].active) continue;

		/* 玩家炮弹击中敌方坦克 */
		if (Shells[i].fromPlayer)
		{
			for (j = 0; j < MAX_ENEMIES; j++)
			{
				if (!Enemies[j].active || Enemies[j].spawnAnim > 0) continue;
				if (Shells[i].x >= Enemies[j].x - 1 && Shells[i].x <= Enemies[j].x + TANK_SZ &&
				    Shells[i].y >= Enemies[j].y - 1 && Shells[i].y <= Enemies[j].y + TANK_SZ)
				{
					Shells[i].active = 0;
					/* 击中红闪道具坦克立即刷道具! */
					if (Enemies[j].isPowerUp)
					{
						Enemies[j].isPowerUp = 0;
						SpawnPowerUp();
					}
					Enemies[j].hp--;
					AddTExpl(Enemies[j].x + 3, Enemies[j].y + 3, 0);
					if (Enemies[j].hp <= 0)
					{
						KillEnemy(j);
						if (TkState != TK_PLAY) return;
					}
					break;
				}
			}
		}
		else
		{
			/* 敌方炮弹击中玩家坦克 */
			if (PlayerShield == 0 &&
			    Shells[i].x >= PlayerX - 1 && Shells[i].x <= PlayerX + TANK_SZ &&
			    Shells[i].y >= PlayerY - 1 && Shells[i].y <= PlayerY + TANK_SZ)
			{
				Shells[i].active = 0;
				AddTExpl(PlayerX + 3, PlayerY + 3, 1);
				if (PlayerLives > 1)
				{
					PlayerLives--;
					PlayerTier = 0;
					ResetPlayerPos();
				}
				else
				{
					PlayerLives = 0;
					TkState = TK_OVER;
					return;
				}
			}
		}
	}

	/* 6. 更新爆炸动画 */
	for (i = 0; i < MAX_TEXPL; i++)
	{
		if (TExpls[i].timer > 0) TExpls[i].timer--;
	}
}

/* ================= 图形绘制 (1:1 FC 风格) ================= */
static void DrawTankSprite(int16_t sx, int16_t sy, uint8_t dir,
                           uint8_t isPlayer, uint8_t tierOrType, uint8_t flash)
{
	if (sy < -8 || sy >= VIEW_H) return;

	/* 红闪道具坦克闪烁反白 */
	if (flash && ((FrameTick >> 2) & 1))
	{
		OLED_FillRect(sx + 1, sy + 1, 5, 5, 1);
	}
	else if (isPlayer)
	{
		OLED_DrawRect(sx + 1, sy + 1, 5, 5, 1);
		OLED_DrawPixel(sx + 3, sy + 3, 1);
		if (tierOrType >= 2)
		{
			/* 2~3星强化炮塔 */
			OLED_DrawPixel(sx + 2, sy + 3, 1);
			OLED_DrawPixel(sx + 4, sy + 3, 1);
		}
	}
	else if (tierOrType == EN_ARMOR)
	{
		/* 4血重型坦克: 实心重甲 + 中央核心 */
		OLED_FillRect(sx + 1, sy + 1, 5, 5, 1);
		OLED_DrawPixel(sx + 3, sy + 3, 0);
	}
	else if (tierOrType == EN_FAST)
	{
		/* 高速装甲车: 窄身流线型 */
		OLED_DrawRect(sx + 2, sy + 1, 3, 5, 1);
	}
	else if (tierOrType == EN_POWER)
	{
		/* 快弹坦克: 十字强化炮塔 */
		OLED_DrawRect(sx + 1, sy + 1, 5, 5, 1);
		OLED_DrawPixel(sx + 3, sy + 2, 1);
		OLED_DrawPixel(sx + 3, sy + 4, 1);
	}
	else
	{
		/* 普通灰坦克 */
		OLED_DrawRect(sx + 1, sy + 1, 5, 5, 1);
	}

	/* 履带 + 炮管方向 */
	if (dir == DIR_UP || dir == DIR_DOWN)
	{
		OLED_DrawVLine(sx, sy, sy + 6, 1);
		OLED_DrawVLine(sx + 6, sy, sy + 6, 1);
		if (dir == DIR_UP)   OLED_DrawVLine(sx + 3, sy - 1, sy + 2, 1);
		else                 OLED_DrawVLine(sx + 3, sy + 4, sy + 7, 1);
	}
	else
	{
		OLED_DrawHLine(sx, sx + 6, sy, 1);
		OLED_DrawHLine(sx, sx + 6, sy + 6, 1);
		if (dir == DIR_LEFT) OLED_DrawHLine(sx - 1, sx + 2, sy + 3, 1);
		else                 OLED_DrawHLine(sx + 4, sx + 7, sy + 3, 1);
	}
}

static void DrawTileBase(uint8_t r, uint8_t c, int16_t px, int16_t py)
{
	uint8_t t = TileType[r][c];
	uint8_t m = TileMask[r][c];
	uint8_t q;

	if (t == T_EMPTY || t == T_TREES) return;
	if (py <= -TILE_SZ || py >= VIEW_H) return;

	if (t == T_BRICK)
	{
		for (q = 0; q < 4; q++)
		{
			int16_t qx, qy;
			if ((m & (1U << q)) == 0) continue;
			qx = px + ((q & 1) ? HALF_SZ : 0);
			qy = py + ((q & 2) ? HALF_SZ : 0);
			/* 4x4 砖块纹理 */
			OLED_DrawRect(qx, qy, 4, 4, 1);
			OLED_DrawPixel(qx + 2, qy + 1, 1);
			OLED_DrawPixel(qx + 1, qy + 2, 1);
		}
	}
	else if (t == T_STEEL)
	{
		for (q = 0; q < 4; q++)
		{
			int16_t qx, qy;
			if ((m & (1U << q)) == 0) continue;
			qx = px + ((q & 1) ? HALF_SZ : 0);
			qy = py + ((q & 2) ? HALF_SZ : 0);
			/* 4x4 实心钢块 (中间留1像素高光孔) */
			OLED_FillRect(qx, qy, 4, 4, 1);
			OLED_DrawPixel(qx + 1, qy + 1, 0);
		}
	}
	else if (t == T_WATER)
	{
		/* 动画水波纹 */
		uint8_t wshift = (uint8_t)((FrameTick >> 3) & 1);
		OLED_DrawHLine(px + 1 + wshift, px + 3 + wshift, py + 1, 1);
		OLED_DrawHLine(px + 4 - wshift, px + 6 - wshift, py + 3, 1);
		OLED_DrawHLine(px + 1 + wshift, px + 3 + wshift, py + 5, 1);
		OLED_DrawHLine(px + 4 - wshift, px + 6 - wshift, py + 7, 1);
	}
	else if (t == T_ICE)
	{
		/* 冰面斜纹反光 */
		OLED_DrawPixel(px + 1, py + 1, 1);
		OLED_DrawPixel(px + 2, py + 2, 1);
		OLED_DrawPixel(px + 5, py + 2, 1);
		OLED_DrawPixel(px + 6, py + 3, 1);
		OLED_DrawPixel(px + 2, py + 5, 1);
		OLED_DrawPixel(px + 3, py + 6, 1);
	}
}

static void Tank_RenderPlay(void)
{
	uint8_t r, c, i;
	int16_t px, py;

	OLED_ClearBuf();

	/* 1. 底层地图 (砖/钢/水/冰) */
	for (r = 0; r < MAP_ROWS; r++)
	{
		py = r * TILE_SZ - CamY;
		if (py <= -TILE_SZ || py >= VIEW_H) continue;
		for (c = 0; c < MAP_COLS; c++)
		{
			DrawTileBase(r, c, c * TILE_SZ, py);
		}
	}

	/* 2. 玩家坦克 + 无敌护盾框 */
	DrawTankSprite(PlayerX, PlayerY - CamY, PlayerDir, 1, PlayerTier, 0);
	if (PlayerShield > 0 && ((FrameTick >> 1) & 1))
	{
		OLED_DrawRect(PlayerX - 1, PlayerY - CamY - 1, 9, 9, 1);
	}

	/* 3. 敌方坦克 & 出生星光 */
	for (i = 0; i < MAX_ENEMIES; i++)
	{
		int16_t ey;
		if (!Enemies[i].active) continue;
		ey = Enemies[i].y - CamY;
		if (ey < -8 || ey >= VIEW_H) continue;
		if (Enemies[i].spawnAnim > 0)
		{
			/* 出生闪烁十字星 */
			if ((Enemies[i].spawnAnim >> 1) & 1)
			{
				OLED_DrawHLine(Enemies[i].x + 1, Enemies[i].x + 5, ey + 3, 1);
				OLED_DrawVLine(Enemies[i].x + 3, ey + 1, ey + 5, 1);
			}
			else
			{
				OLED_DrawPixel(Enemies[i].x + 2, ey + 2, 1);
				OLED_DrawPixel(Enemies[i].x + 4, ey + 2, 1);
				OLED_DrawPixel(Enemies[i].x + 2, ey + 4, 1);
				OLED_DrawPixel(Enemies[i].x + 4, ey + 4, 1);
			}
		}
		else
		{
			DrawTankSprite(Enemies[i].x, ey, Enemies[i].dir, 0,
			               Enemies[i].type, Enemies[i].isPowerUp);
		}
	}

	/* 4. 炮弹 */
	for (i = 0; i < MAX_SHELLS; i++)
	{
		int16_t sy;
		if (!Shells[i].active) continue;
		sy = Shells[i].y - CamY;
		if (sy >= 0 && sy < VIEW_H)
		{
			OLED_FillRect(Shells[i].x, sy, 2, 2, 1);
		}
	}

	/* 5. 顶层树林 (覆盖遮挡坦克, 1:1 FC 效果!) */
	for (r = 0; r < MAP_ROWS; r++)
	{
		py = r * TILE_SZ - CamY;
		if (py <= -TILE_SZ || py >= VIEW_H) continue;
		for (c = 0; c < MAP_COLS; c++)
		{
			if (TileType[r][c] != T_TREES) continue;
			px = c * TILE_SZ;
			/* 棋盘格浓密树叶点阵 */
			OLED_FillRect(px, py, 8, 8, 0);
			OLED_DrawPixel(px + 1, py + 0, 1); OLED_DrawPixel(px + 3, py + 0, 1);
			OLED_DrawPixel(px + 5, py + 0, 1); OLED_DrawPixel(px + 7, py + 0, 1);
			OLED_DrawPixel(px + 0, py + 2, 1); OLED_DrawPixel(px + 2, py + 2, 1);
			OLED_DrawPixel(px + 4, py + 2, 1); OLED_DrawPixel(px + 6, py + 2, 1);
			OLED_DrawPixel(px + 1, py + 4, 1); OLED_DrawPixel(px + 3, py + 4, 1);
			OLED_DrawPixel(px + 5, py + 4, 1); OLED_DrawPixel(px + 7, py + 4, 1);
			OLED_DrawPixel(px + 0, py + 6, 1); OLED_DrawPixel(px + 2, py + 6, 1);
			OLED_DrawPixel(px + 4, py + 6, 1); OLED_DrawPixel(px + 6, py + 6, 1);
		}
	}

	/* 6. 道具箱 (闪烁高亮) */
	if (PowerUp.type != PU_NONE && ((FrameTick >> 2) & 1))
	{
		int16_t uy = PowerUp.y - CamY;
		if (uy > -9 && uy < VIEW_H)
		{
			char ch = 'S';
			if (PowerUp.type == PU_HELMET) ch = 'H';
			else if (PowerUp.type == PU_TIMER) ch = 'T';
			else if (PowerUp.type == PU_GRENADE) ch = 'G';
			else if (PowerUp.type == PU_TANK) ch = '1';
			OLED_FillRect(PowerUp.x, uy, 7, 9, 1);
			OLED_DrawChar5x7(PowerUp.x + 1, uy + 1, ch, 0);
		}
	}

	/* 7. 爆炸火花 */
	for (i = 0; i < MAX_TEXPL; i++)
	{
		int16_t ey, rad;
		if (TExpls[i].timer == 0) continue;
		ey = TExpls[i].y - CamY;
		if (ey < -6 || ey > VIEW_H + 6) continue;
		rad = (int16_t)((TExpls[i].big ? 9 : 6) - TExpls[i].timer);
		OLED_DrawPixel(TExpls[i].x - rad, ey - rad, 1);
		OLED_DrawPixel(TExpls[i].x + rad, ey - rad, 1);
		OLED_DrawPixel(TExpls[i].x - rad, ey + rad, 1);
		OLED_DrawPixel(TExpls[i].x + rad, ey + rad, 1);
		if (TExpls[i].big)
		{
			OLED_DrawPixel(TExpls[i].x, ey - rad, 1);
			OLED_DrawPixel(TExpls[i].x, ey + rad, 1);
		}
	}

	/* 8. 道具拾取浮窗 */
	if (ToastTimer > 0)
	{
		OLED_FillRect(14, 2, 76, 9, 0);
		OLED_DrawRect(14, 2, 76, 9, 1);
		OLED_DrawString5x7(17, 3, ToastMsg, 1);
	}

	/* 9. 右侧 1:1 经典 FC 信息边栏 (x = 104..127) */
	OLED_FillRect(104, 0, 24, 64, 0);
	OLED_DrawVLine(104, 0, 63, 1);

	/* 顶部 20 辆待出击敌军小图标 (2列 x 10行) */
	for (i = 0; i < EnemiesLeftToSpawn; i++)
	{
		int16_t ix = (int16_t)(108 + (i & 1) * 7);
		int16_t iy = (int16_t)(2 + (i >> 1) * 3);
		OLED_FillRect(ix, iy, 4, 2, 1);
		OLED_DrawPixel(ix + 1, iy + 2, 1);
	}

	/* 玩家生命 & 星级 */
	OLED_DrawString5x7(107, 35, "P", 1);
	OLED_DrawNum5x7(114, 35, PlayerLives, 1, 1);
	OLED_DrawChar5x7(107, 44, '*', 1);
	OLED_DrawNum5x7(114, 44, PlayerTier, 1, 1);

	/* 底部经典小旗 + 关卡号 (01..20) */
	OLED_DrawVLine(107, 54, 62, 1);
	OLED_FillRect(108, 54, 4, 3, 1);
	OLED_DrawNum5x7(114, 55, (uint32_t)(CurStage + 1), 2, 1);

	ExitHold_DrawBar();
	OLED_Update();
}

static void Tank_RenderSelect(void)
{
	OLED_ClearBuf();
	OLED_DrawRect(0, 0, 128, 64, 1);
	OLED_DrawString5x7(22, 6, "TANK BATTLE", 1);
	OLED_DrawHLine(12, 115, 15, 1);

	OLED_DrawString5x7(24, 24, "< STAGE ", 1);
	OLED_DrawNum5x7(72, 24, (uint32_t)(CurStage + 1), 2, 1);
	OLED_DrawString5x7(86, 24, " >", 1);

	OLED_DrawString5x7(34, 38, "20 STAGES", 1);
	OLED_DrawString5x7(14, 51, "A:Start  1s:Menu", 1);
	ExitHold_DrawBar();
	OLED_Update();
}

static void Tank_RenderBanner(const char *title, const char *sub)
{
	OLED_ClearBuf();
	OLED_DrawRect(0, 0, 128, 64, 1);
	OLED_DrawString5x7(22, 12, title, 1);
	OLED_DrawString5x7(14, 25, sub, 1);
	OLED_DrawString5x7(22, 38, "SCORE:", 1);
	OLED_DrawNum5x7(60, 38, TkScore, 5, 1);
	OLED_DrawString5x7(14, 51, "A:Again  1s:Menu", 1);
	ExitHold_DrawBar();
	OLED_Update();
}

/* ================= 主循环 (返回 1 退出到主页) ================= */
uint8_t Tank_Loop(void)
{
	uint8_t key;

	key = Key_GetMask();

	if (ExitHold_Update(key))
	{
		return 1;
	}

	if (TkState == TK_SELECT)
	{
		Tank_RenderSelect();
		if ((key & (KEY_RIGHT | KEY_UP)) && !(PrevKey & (KEY_RIGHT | KEY_UP)))
		{
			CurStage = (uint8_t)((CurStage + 1) % MAX_STAGES);
		}
		else if ((key & (KEY_LEFT | KEY_DOWN)) && !(PrevKey & (KEY_LEFT | KEY_DOWN)))
		{
			CurStage = (uint8_t)((CurStage + MAX_STAGES - 1) % MAX_STAGES);
		}
		else if ((key & KEY_A) && !(PrevKey & KEY_A))
		{
			PlayerLives = 3;
			PlayerTier = 0;
			TkScore = 0;
			LoadStage(CurStage);
			StageTimer = 28;
			TkState = TK_INTRO;
		}
		PrevKey = key;
		Delay_ms(25);
	}
	else if (TkState == TK_INTRO)
	{
		OLED_ClearBuf();
		OLED_DrawRect(0, 0, 128, 64, 1);
		OLED_DrawString5x7(34, 26, "STAGE ", 1);
		OLED_DrawNum5x7(70, 26, (uint32_t)(CurStage + 1), 2, 1);
		ExitHold_DrawBar();
		OLED_Update();
		if (StageTimer > 0) StageTimer--;
		else TkState = TK_PLAY;
		Delay_ms(25);
	}
	else if (TkState == TK_PLAY)
	{
		Tank_UpdatePlay(key);
		Tank_RenderPlay();
		Delay_ms(22);
	}
	else if (TkState == TK_STAGE_CLR)
	{
		OLED_ClearBuf();
		OLED_DrawRect(0, 0, 128, 64, 1);
		OLED_DrawString5x7(26, 14, "STAGE CLEAR!", 1);
		OLED_DrawString5x7(22, 28, "SCORE:", 1);
		OLED_DrawNum5x7(60, 28, TkScore, 5, 1);
		OLED_DrawString5x7(26, 44, "NEXT: STAGE ", 1);
		OLED_DrawNum5x7(96, 44, (uint32_t)(CurStage + 2), 2, 1);
		ExitHold_DrawBar();
		OLED_Update();
		if (StageTimer > 0)
		{
			StageTimer--;
		}
		else
		{
			LoadStage((uint8_t)(CurStage + 1));
			StageTimer = 28;
			TkState = TK_INTRO;
		}
		Delay_ms(30);
	}
	else
	{
		if (TkState == TK_WIN)
		{
			Tank_RenderBanner("TANK VICTORY!", "ALL 20 STAGES!");
		}
		else
		{
			Tank_RenderBanner("GAME OVER!", "NO LIVES LEFT");
		}

		if ((key & KEY_A) && !(PrevKey & KEY_A))
		{
			Delay_ms(200);
			TkState = TK_SELECT;
		}
		PrevKey = key;
		Delay_ms(35);
	}

	return 0;
}
