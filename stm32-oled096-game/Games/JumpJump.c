#include "JumpJump.h"
#include "OLED.h"
#include "ADKey.h"
#include "Delay.h"
#include "GameMenu.h"

/* ================= 游戏状态 ================= */
#define JJ_IDLE		0
#define JJ_CHARGE	1
#define JJ_JUMP		2
#define JJ_SCROLL	3
#define JJ_FALL		4
#define JJ_OVER		5

/* 3D 平台造型 */
#define SHAPE_CUBE		0	/* 经典 3D 立方体 */
#define SHAPE_CYL		1	/* 3D 圆柱体台 */
#define SHAPE_BONUS		2	/* 3D 音箱/魔方加分台 (+5分) */

#define MAX_PLATS		4	/* 保留最近4个平台，展现真实3D纵深 */

typedef struct {
	int16_t wx;			/* 世界坐标 X (沿右上方 +X 轴) */
	int16_t wy;			/* 世界坐标 Y (沿左上方 +Y 轴) */
	int16_t r;			/* 平台半宽 (半径 7..13) */
	int16_t h;			/* 平台 3D 厚度 (12..18) */
	uint8_t shape;		/* 造型类型 */
	uint8_t active;
} Plat3D_t;

/* ================= 状态变量 ================= */
static uint8_t JjState;
static uint16_t JjRng;
static uint16_t JjScore;
static uint16_t JjBest;
static uint8_t JjCombo;
static uint8_t NextDir;		/* 0: 下一个平台在 +X(右上), 1: 在 +Y(左上) */

static Plat3D_t Plats[MAX_PLATS];
static uint8_t CurIdx;		/* 当前脚下平台索引 */
static uint8_t NextIdx;		/* 目标平台索引 */

static int16_t PlayerWX, PlayerWY, PlayerWZ;
static int16_t JumpStartWX, JumpStartWY;
static int16_t JumpTargetWX, JumpTargetWY;
static int16_t CamSX, CamSY;
static int16_t TargetCamSX, TargetCamSY;

static uint8_t ChargeVal;
static uint8_t JumpStep;
static uint8_t FallStep;
static uint8_t RippleTimer;
static int16_t RippleWX, RippleWY;
static uint8_t PopupTimer;
static int16_t PopupVal;
static uint8_t PopupBonus;
static uint8_t PrevKey;
static uint8_t FrameTick;

/* ================= 辅助工具 ================= */
static uint16_t JjRand(void)
{
	JjRng = (uint16_t)(JjRng * 25173U + 13849U);
	return JjRng;
}

/* 等距 3D 投影: (wx, wy, wz) -> 屏幕 (sx, sy) */
static void IsoProject(int16_t wx, int16_t wy, int16_t wz, int16_t *sx, int16_t *sy)
{
	*sx = (int16_t)(64 + (wx - wy) - CamSX);
	*sy = (int16_t)(44 - ((wx + wy) >> 1) - wz - CamSY);
}

/* 计算使当前与目标平台完美居中的镜头目标 */
static void UpdateTargetCamera(void)
{
	int16_t midX = (int16_t)((Plats[CurIdx].wx + Plats[NextIdx].wx) >> 1);
	int16_t midY = (int16_t)((Plats[CurIdx].wy + Plats[NextIdx].wy) >> 1);
	TargetCamSX = (int16_t)(midX - midY);
	TargetCamSY = (int16_t)(-((midX + midY) >> 1) + 4);
}

static void SpawnNextPlat(void)
{
	uint8_t newIdx = (uint8_t)((CurIdx + 1) % MAX_PLATS);
	int16_t nr = (int16_t)(8 + (JjRand() % 5));		/* 半径 8..12 */
	int16_t gap = (int16_t)(Plats[CurIdx].r + nr + 8 + (JjRand() % 20));
	uint8_t shRand = (uint8_t)(JjRand() % 10);

	NextDir = (uint8_t)(JjRand() & 1);
	Plats[newIdx].r = nr;
	Plats[newIdx].h = (int16_t)(13 + (JjRand() % 5));
	if (shRand < 5)      Plats[newIdx].shape = SHAPE_CUBE;
	else if (shRand < 8) Plats[newIdx].shape = SHAPE_CYL;
	else                 Plats[newIdx].shape = SHAPE_BONUS;

	if (NextDir == 0)
	{
		Plats[newIdx].wx = (int16_t)(Plats[CurIdx].wx + gap);
		Plats[newIdx].wy = Plats[CurIdx].wy;
	}
	else
	{
		Plats[newIdx].wx = Plats[CurIdx].wx;
		Plats[newIdx].wy = (int16_t)(Plats[CurIdx].wy + gap);
	}
	Plats[newIdx].active = 1;
	NextIdx = newIdx;
	UpdateTargetCamera();
}

void JumpJump_Init(void)
{
	uint8_t i;

	JjRng = (uint16_t)(TIM2->CNT ^ 0x5A3C);
	JjState = JJ_IDLE;
	JjScore = 0;
	JjCombo = 0;
	ChargeVal = 0;
	JumpStep = 0;
	FallStep = 0;
	RippleTimer = 0;
	PopupTimer = 0;
	PrevKey = 0;
	FrameTick = 0;

	for (i = 0; i < MAX_PLATS; i++) Plats[i].active = 0;

	CurIdx = 0;
	Plats[0].wx = 0;
	Plats[0].wy = 0;
	Plats[0].r = 12;
	Plats[0].h = 15;
	Plats[0].shape = SHAPE_CUBE;
	Plats[0].active = 1;

	PlayerWX = 0;
	PlayerWY = 0;
	PlayerWZ = 0;

	SpawnNextPlat();
	CamSX = TargetCamSX;
	CamSY = TargetCamSY;
}

/* ================= 3D 图形光栅化 ================= */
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
		if (x0 >= 0 && x0 < 128 && y0 >= 10 && y0 < 64)
		{
			OLED_DrawPixel(x0, y0, col);
		}
		if (x0 == x1 && y0 == y1) break;
		e2 = (int16_t)(err << 1);
		if (e2 > -dy) { err -= dy; x0 += sx; }
		if (e2 < dx)  { err += dx; y0 += sy; }
	}
}

/* 绘制 3D 等距立方体 / 加分音箱台 (含顶面高亮 + 左右双面明暗立体着色!) */
static void DrawPlat3D_Cube(int16_t cx, int16_t cy, int16_t r, int16_t h, uint8_t isBonus)
{
	int16_t rx = (int16_t)(r * 2);		/* 菱形水平半宽 */
	int16_t ry = r;						/* 菱形垂直半高 (2:1 等距比例) */
	int16_t dy, span, x, y, topY;

	/* 1. 左右两个 3D 垂直立面 (先擦黑底色实现真遮挡，再画左右差异纹理!) */
	for (x = -rx; x <= rx; x++)
	{
		int16_t sx = (int16_t)(cx + x);
		int16_t ax = (x < 0) ? (int16_t)(-x) : x;
		if (sx < 0 || sx >= 128) continue;

		/* 菱形前下边缘 Y 坐标 */
		topY = (int16_t)(cy + ry - (ax >> 1));
		for (y = topY; y <= topY + h; y++)
		{
			if (y < 10 || y >= 64) continue;
			if (x == -rx || x == 0 || x == rx || y == topY + h)
			{
				OLED_DrawPixel(sx, y, 1);		/* 清晰 3D 棱边 */
			}
			else if (x < 0)
			{
				/* 左侧受光面: 稀疏斜纹/音箱格栅 (较亮) */
				uint8_t lit = 0;
				if (isBonus)
				{
					lit = (uint8_t)((((sx + y) & 3) == 0) || (y == topY + (h >> 1)));
				}
				else
				{
					lit = (uint8_t)(((sx + y) & 3) == 0);
				}
				OLED_DrawPixel(sx, y, lit);
			}
			else
			{
				/* 右侧背光面: 深暗阴影 (仅稀疏反光点，突出强烈 3D 立体明暗对比!) */
				uint8_t lit = 0;
				if (isBonus)
				{
					lit = (uint8_t)(((sx & 1) == 0) && ((y & 1) == 0));
				}
				else
				{
					lit = (uint8_t)((((sx & 3) == 1) && ((y & 3) == 1)) ? 1 : 0);
				}
				OLED_DrawPixel(sx, y, lit);
			}
		}
	}

	/* 2. 顶面等距菱形 (实心白底 + 黑色靶心点，对比度极高!) */
	for (dy = -ry; dy <= ry; dy++)
	{
		int16_t sy = (int16_t)(cy + dy);
		int16_t ady = (dy < 0) ? (int16_t)(-dy) : dy;
		if (sy < 10 || sy >= 64) continue;
		span = (int16_t)((ry - ady) * 2);
		for (x = -span; x <= span; x++)
		{
			int16_t sx = (int16_t)(cx + x);
			if (sx < 0 || sx >= 128) continue;
			if (x == -span || x == span)
			{
				OLED_DrawPixel(sx, sy, 1);
			}
			else
			{
				OLED_DrawPixel(sx, sy, 1);
			}
		}
	}

	/* 顶面前沿加 1px 黑线勾边，让顶面与侧面界限无比锐利! */
	DrawLineClip(cx - rx + 1, cy + 1, cx, cy + ry, 0);
	DrawLineClip(cx + rx - 1, cy + 1, cx, cy + ry, 0);

	/* 中心靶心点 (加分台画双环星标) */
	if (cy >= 11 && cy < 63 && cx >= 1 && cx < 127)
	{
		OLED_DrawPixel(cx, cy, 0);
		if (isBonus)
		{
			OLED_DrawPixel(cx - 2, cy, 0);
			OLED_DrawPixel(cx + 2, cy, 0);
			OLED_DrawPixel(cx, cy - 1, 0);
			OLED_DrawPixel(cx, cy + 1, 0);
		}
	}
}

/* 绘制 3D 等距圆柱体台 */
static void DrawPlat3D_Cyl(int16_t cx, int16_t cy, int16_t r, int16_t h)
{
	int16_t rx = (int16_t)(r * 2 - 2);
	int16_t ry = (int16_t)(r - 1);
	int16_t x, y, yOff, topY;

	/* 1. 圆柱曲面身体 */
	for (x = -rx; x <= rx; x++)
	{
		int16_t sx = (int16_t)(cx + x);
		int32_t norm;
		if (sx < 0 || sx >= 128) continue;
		/* 近似椭圆下缘: yOff = ry * (1 - (x/rx)^2 * 0.85) */
		norm = ((int32_t)x * (int32_t)x * (int32_t)ry) / ((int32_t)rx * (int32_t)rx + 1);
		yOff = (int16_t)(ry - norm);
		if (yOff < 0) yOff = 0;
		topY = (int16_t)(cy + yOff);

		for (y = topY; y <= topY + h; y++)
		{
			if (y < 10 || y >= 64) continue;
			if (x == -rx || x == rx || y == topY + h)
			{
				OLED_DrawPixel(sx, y, 1);
			}
			else if (x < -(rx >> 1))
			{
				/* 左侧高光带 */
				OLED_DrawPixel(sx, y, (uint8_t)(((sx + y) & 1) == 0));
			}
			else if (x < (rx >> 2))
			{
				/* 中间过渡区 */
				OLED_DrawPixel(sx, y, (uint8_t)(((sx + y) & 3) == 0));
			}
			else
			{
				/* 右侧暗面 */
				OLED_DrawPixel(sx, y, 0);
			}
		}
	}

	/* 2. 椭圆顶面 */
	for (x = -rx; x <= rx; x++)
	{
		int16_t sx = (int16_t)(cx + x);
		int32_t norm;
		if (sx < 0 || sx >= 128) continue;
		norm = ((int32_t)x * (int32_t)x * (int32_t)ry) / ((int32_t)rx * (int32_t)rx + 1);
		yOff = (int16_t)(ry - norm);
		for (y = cy - yOff; y <= cy + yOff; y++)
		{
			if (y >= 10 && y < 64) OLED_DrawPixel(sx, y, 1);
		}
		if (cy + yOff >= 10 && cy + yOff < 64 && x > -rx && x < rx)
		{
			OLED_DrawPixel(sx, cy + yOff, 0);	/* 前缘勾黑边 */
		}
	}

	/* 中心靶心 */
	if (cy >= 10 && cy < 64 && cx >= 0 && cx < 128)
	{
		OLED_DrawPixel(cx, cy, 0);
	}
}

/* 绘制 3D 蹦一蹦棋子 (带底座阴影、蓄力压缩、空中翻转效果) */
static void DrawPawn3D(int16_t sx, int16_t sy, int16_t shadowY, uint8_t squish, uint8_t airStep)
{
	int16_t bodyH = (int16_t)(9 - squish);
	int16_t baseW = (int16_t)(3 + (squish >> 1));
	int16_t y, w;

	/* 1. 地面投影阴影 (跳起时清晰展现 3D 离地高度!) */
	if (shadowY >= 10 && shadowY < 63)
	{
		int16_t shR = (airStep > 0) ? 2 : 3;
		OLED_DrawHLine(sx - shR, sx + shR, shadowY, 0);
		OLED_DrawHLine(sx - shR + 1, sx + shR - 1, shadowY + 1, 0);
	}

	/* 2. 棋子 3D 锥形身体 (黑底白边高反差，在白色顶面上也极其清晰!) */
	for (y = 0; y < bodyH; y++)
	{
		int16_t py = (int16_t)(sy - y);
		if (py < 10 || py >= 64) continue;
		w = (int16_t)(baseW - (y * (baseW - 1)) / (bodyH + 1));
		if (w < 1) w = 1;
		OLED_DrawHLine(sx - w, sx + w, py, 0);		/* 黑色实体 */
		OLED_DrawPixel(sx - w - 1, py, 1);			/* 白色外描边 */
		OLED_DrawPixel(sx + w + 1, py, 1);
		if (y == 0) OLED_DrawHLine(sx - w, sx + w, py + 1, 1);
	}

	/* 3. 棋子圆球头部 (带白色高光点，空中跳跃时微幅前倾) */
	{
		int16_t hx = sx;
		int16_t hy = (int16_t)(sy - bodyH - 2);
		if (airStep > 2 && airStep < 12)
		{
			hx += (NextDir == 0) ? 1 : -1;
		}
		if (hy >= 12 && hy < 62)
		{
			OLED_FillRect(hx - 2, hy - 2, 5, 5, 1);	/* 白色光晕外框 */
			OLED_FillRect(hx - 1, hy - 1, 3, 3, 0);	/* 黑色圆头 */
			OLED_DrawPixel(hx - 1, hy - 1, 1);		/* 3D 高光点 */
		}
	}

	/* 4. 蓄力向心聚能粒子 */
	if (squish > 0)
	{
		int16_t pr = (int16_t)(9 - ((FrameTick * 2) % 7));
		if (sy - 2 >= 10 && sy - 2 < 64)
		{
			OLED_DrawPixel(sx - pr, sy - 2, 0);
			OLED_DrawPixel(sx + pr, sy - 2, 0);
			OLED_DrawPixel(sx, sy - 2 - (pr >> 1), 0);
		}
	}
}

/* ================= 渲染 3D 场景 ================= */
static void Render_JumpJump(void)
{
	uint8_t order[MAX_PLATS];
	int16_t depth[MAX_PLATS];
	uint8_t count = 0;
	uint8_t i, j;
	uint8_t squish = 0;
	int16_t psx, psy, shx, shy;

	if (JjState == JJ_CHARGE)
	{
		squish = (uint8_t)(ChargeVal / 9);
		if (squish > 4) squish = 4;
	}

	OLED_ClearBuf();

	/* 1. 收集活跃平台并按 3D 纵深 (wx + wy) 降序排序 (画家算法: 先画远处再画近处!) */
	for (i = 0; i < MAX_PLATS; i++)
	{
		if (Plats[i].active)
		{
			order[count] = i;
			depth[count] = (int16_t)(Plats[i].wx + Plats[i].wy);
			count++;
		}
	}
	for (i = 0; i < count; i++)
	{
		for (j = (uint8_t)(i + 1); j < count; j++)
		{
			if (depth[j] > depth[i])
			{
				int16_t td = depth[i];
				uint8_t ti = order[i];
				depth[i] = depth[j]; order[i] = order[j];
				depth[j] = td;       order[j] = ti;
			}
		}
	}

	/* 2. 依次绘制 3D 平台 */
	for (i = 0; i < count; i++)
	{
		uint8_t idx = order[i];
		int16_t sx, sy;
		int16_t platSquish = (idx == CurIdx && JjState == JJ_CHARGE) ? (int16_t)(squish >> 1) : 0;

		IsoProject(Plats[idx].wx, Plats[idx].wy, (int16_t)(-platSquish), &sx, &sy);
		if (Plats[idx].shape == SHAPE_CYL)
		{
			DrawPlat3D_Cyl(sx, sy, Plats[idx].r, (int16_t)(Plats[idx].h - platSquish));
		}
		else
		{
			DrawPlat3D_Cube(sx, sy, Plats[idx].r, (int16_t)(Plats[idx].h - platSquish),
			                (uint8_t)(Plats[idx].shape == SHAPE_BONUS));
		}
	}

	/* 3. 靶心命中扩散 3D 涟漪圈 */
	if (RippleTimer > 0)
	{
		int16_t rpx, rpy, rr;
		IsoProject(RippleWX, RippleWY, 0, &rpx, &rpy);
		rr = (int16_t)((12 - RippleTimer) * 2);
		DrawLineClip(rpx - rr, rpy, rpx, rpy - (rr >> 1), 0);
		DrawLineClip(rpx, rpy - (rr >> 1), rpx + rr, rpy, 0);
		DrawLineClip(rpx + rr, rpy, rpx, rpy + (rr >> 1), 0);
		DrawLineClip(rpx, rpy + (rr >> 1), rpx - rr, rpy, 0);
	}

	/* 4. 绘制 3D 棋子 (与地面投影) */
	{
		int16_t pSquishZ = (JjState == JJ_CHARGE) ? (int16_t)(-(squish >> 1)) : 0;
		IsoProject(PlayerWX, PlayerWY, (int16_t)(PlayerWZ + pSquishZ), &psx, &psy);
		IsoProject(PlayerWX, PlayerWY, pSquishZ, &shx, &shy);
		DrawPawn3D(psx, psy, (JjState == JJ_FALL) ? 100 : shy,
		           squish, (JjState == JJ_JUMP) ? JumpStep : 0);
	}

	/* 5. 得分漂浮提示 (+2 / +4 / BONUS) */
	if (PopupTimer > 0)
	{
		int16_t py = (int16_t)(16 - ((18 - PopupTimer) >> 2));
		if (py < 11) py = 11;
		if (PopupBonus)
		{
			OLED_DrawString5x7(78, py, "+5!", 1);
		}
		else
		{
			OLED_DrawChar5x7(86, py, '+', 1);
			OLED_DrawNum5x7(92, py, (uint32_t)PopupVal, 2, 1);
		}
	}

	/* 6. 顶部 3D HUD 状态栏 */
	OLED_FillRect(0, 0, 128, 10, 0);
	OLED_DrawHLine(0, 127, 9, 1);
	OLED_DrawString5x7(2, 1, "3D", 1);
	OLED_DrawString5x7(18, 1, "SC:", 1);
	OLED_DrawNum5x7(36, 1, JjScore, 3, 1);

	if (JjState == JJ_CHARGE)
	{
		/* 蓄力进度条放在右上角，绝不遮挡 3D 画面 */
		OLED_DrawRect(64, 1, 60, 7, 1);
		OLED_FillRect(66, 3, (int16_t)((ChargeVal * 56) / 42), 3, 1);
	}
	else if (JjCombo > 1)
	{
		OLED_DrawString5x7(64, 1, "COMBO x", 1);
		OLED_DrawNum5x7(106, 1, JjCombo, 1, 1);
	}
	else
	{
		OLED_DrawString5x7(64, 1, "HOLD:JUMP", 1);
	}

	/* 7. GAME OVER 弹窗 */
	if (JjState == JJ_OVER)
	{
		OLED_FillRect(16, 14, 96, 40, 0);
		OLED_DrawRect(16, 14, 96, 40, 1);
		OLED_DrawString5x7(34, 18, "GAME  OVER", 1);
		OLED_DrawString5x7(22, 29, "SC:", 1);
		OLED_DrawNum5x7(40, 29, JjScore, 3, 1);
		OLED_DrawString5x7(64, 29, "HI:", 1);
		OLED_DrawNum5x7(82, 29, JjBest, 3, 1);
		OLED_DrawString5x7(20, 42, "A:Retry 1s:Menu", 1);
	}

	ExitHold_DrawBar();
	OLED_Update();
}

/* ================= 主循环 ================= */
uint8_t JumpJump_Loop(void)
{
	uint8_t key;
	uint8_t holdKey;

	FrameTick++;
	key = Key_GetMask();
	if (ExitHold_Update(key))
	{
		return 1;
	}

	/* 任意方向键长按蓄力 (不与长按 A/B 退出冲突!) */
	holdKey = (key & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT)) ? 1 : 0;

	if (RippleTimer > 0) RippleTimer--;
	if (PopupTimer > 0) PopupTimer--;

	if (JjState == JJ_IDLE)
	{
		if (holdKey)
		{
			JjState = JJ_CHARGE;
			ChargeVal = 2;
		}
	}
	else if (JjState == JJ_CHARGE)
	{
		if (holdKey)
		{
			if (ChargeVal < 42) ChargeVal += 2;
		}
		else
		{
			int16_t dist = (int16_t)((ChargeVal * 3) / 2 + 6);
			JumpStartWX = PlayerWX;
			JumpStartWY = PlayerWY;
			if (NextDir == 0)
			{
				JumpTargetWX = (int16_t)(PlayerWX + dist);
				JumpTargetWY = PlayerWY;
			}
			else
			{
				JumpTargetWX = PlayerWX;
				JumpTargetWY = (int16_t)(PlayerWY + dist);
			}
			JumpStep = 0;
			JjState = JJ_JUMP;
		}
	}
	else if (JjState == JJ_JUMP)
	{
		int16_t t;
		JumpStep++;
		t = (int16_t)JumpStep;
		PlayerWX = (int16_t)(JumpStartWX + ((JumpTargetWX - JumpStartWX) * t) / 14);
		PlayerWY = (int16_t)(JumpStartWY + ((JumpTargetWY - JumpStartWY) * t) / 14);
		/* 3D 抛物线高度: 最高 24px */
		PlayerWZ = (int16_t)((t * (14 - t)) / 2);

		if (JumpStep >= 14)
		{
			int16_t dxN = PlayerWX - Plats[NextIdx].wx;
			int16_t dyN = PlayerWY - Plats[NextIdx].wy;
			int16_t dxC = PlayerWX - Plats[CurIdx].wx;
			int16_t dyC = PlayerWY - Plats[CurIdx].wy;
			int16_t rn = Plats[NextIdx].r;
			int16_t rc = Plats[CurIdx].r;

			if (dxN < 0) dxN = -dxN;
			if (dyN < 0) dyN = -dyN;
			if (dxC < 0) dxC = -dxC;
			if (dyC < 0) dyC = -dyC;

			PlayerWZ = 0;

			/* 落在目标 3D 平台上 (菱形/方形边界判定) */
			if (dxN <= rn && dyN <= rn)
			{
				int16_t addScore;
				if (dxN <= 3 && dyN <= 3)
				{
					JjCombo++;
					addScore = (int16_t)(2 * JjCombo);
					RippleWX = Plats[NextIdx].wx;
					RippleWY = Plats[NextIdx].wy;
					RippleTimer = 11;
				}
				else
				{
					JjCombo = 0;
					addScore = 1;
				}
				if (Plats[NextIdx].shape == SHAPE_BONUS)
				{
					addScore += 5;
					PopupBonus = 1;
				}
				else
				{
					PopupBonus = 0;
				}
				JjScore += (uint16_t)addScore;
				if (JjScore > JjBest) JjBest = JjScore;
				PopupVal = addScore;
				PopupTimer = 18;

				CurIdx = NextIdx;
				SpawnNextPlat();
				JjState = JJ_SCROLL;
			}
			else if (dxC <= rc && dyC <= rc)
			{
				/* 跳得太短，还在原平台上 */
				JjState = JJ_IDLE;
			}
			else
			{
				/* 踩空! 触发 3D 下坠动画 */
				FallStep = 0;
				JjState = JJ_FALL;
			}
		}
	}
	else if (JjState == JJ_SCROLL)
	{
		uint8_t done = 1;
		if (CamSX < TargetCamSX)
		{
			CamSX += 3;
			if (CamSX > TargetCamSX) CamSX = TargetCamSX;
			done = 0;
		}
		else if (CamSX > TargetCamSX)
		{
			CamSX -= 3;
			if (CamSX < TargetCamSX) CamSX = TargetCamSX;
			done = 0;
		}
		if (CamSY < TargetCamSY)
		{
			CamSY += 2;
			if (CamSY > TargetCamSY) CamSY = TargetCamSY;
			done = 0;
		}
		else if (CamSY > TargetCamSY)
		{
			CamSY -= 2;
			if (CamSY < TargetCamSY) CamSY = TargetCamSY;
			done = 0;
		}
		if (done)
		{
			JjState = JJ_IDLE;
		}
	}
	else if (JjState == JJ_FALL)
	{
		FallStep++;
		PlayerWZ -= (int16_t)(2 + (FallStep >> 1));
		if (FallStep >= 10)
		{
			JjState = JJ_OVER;
		}
	}
	else if (JjState == JJ_OVER)
	{
		if ((key & KEY_A) && !(PrevKey & KEY_A))
		{
			Delay_ms(150);
			JumpJump_Init();
		}
	}

	PrevKey = key;
	Render_JumpJump();
	Delay_ms(26);
	return 0;
}
