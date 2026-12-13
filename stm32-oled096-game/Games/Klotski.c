#include "Klotski.h"
#include "OLED.h"
#include "ADKey.h"
#include "Delay.h"
#include "GameMenu.h"

#define KL_W		4
#define KL_H		5
#define KL_MAX_BLK	10

typedef struct {
	int8_t x, y;
	uint8_t w, h;
} KlBlock_t;

/* 经典华容道: 横刀立马 (0号为曹操2x2, 目标移至 (1,3) 底部出口) */
static const KlBlock_t KlInitBlocks[KL_MAX_BLK] = {
	{1, 0, 2, 2},	/* 0: 曹操 (2x2) */
	{0, 0, 1, 2},	/* 1: 张飞 */
	{3, 0, 1, 2},	/* 2: 赵云 */
	{0, 2, 1, 2},	/* 3: 马超 */
	{3, 2, 1, 2},	/* 4: 黄忠 */
	{1, 2, 2, 1},	/* 5: 关羽 */
	{1, 3, 1, 1},	/* 6: 兵 */
	{2, 3, 1, 1},	/* 7: 兵 */
	{0, 4, 1, 1},	/* 8: 兵 */
	{3, 4, 1, 1}	/* 9: 兵 */
};

static KlBlock_t KlBlk[KL_MAX_BLK];
static uint8_t KlGrid[KL_H][KL_W];	/* 0xFF=空, 0..9=块编号 */
static int8_t  KlCurX, KlCurY;
static int8_t  KlSel;				/* -1=选块模式, >=0=已抓取块编号 */
static uint16_t KlSteps;
static uint8_t KlWin;
static uint8_t KlPrevKey;
static uint8_t KlTick;

static void RebuildGrid(void)
{
	uint8_t r, c, i, dy, dx;
	for (r = 0; r < KL_H; r++)
	{
		for (c = 0; c < KL_W; c++)
		{
			KlGrid[r][c] = 0xFF;
		}
	}
	for (i = 0; i < KL_MAX_BLK; i++)
	{
		for (dy = 0; dy < KlBlk[i].h; dy++)
		{
			for (dx = 0; dx < KlBlk[i].w; dx++)
			{
				KlGrid[KlBlk[i].y + dy][KlBlk[i].x + dx] = i;
			}
		}
	}
}

void Klotski_Init(void)
{
	uint8_t i;
	for (i = 0; i < KL_MAX_BLK; i++)
	{
		KlBlk[i] = KlInitBlocks[i];
	}
	RebuildGrid();
	KlCurX = 1;
	KlCurY = 3;
	KlSel = -1;
	KlSteps = 0;
	KlWin = 0;
	KlPrevKey = 0;
	KlTick = 0;
}

static uint8_t TrySlide(uint8_t id, int8_t dx, int8_t dy)
{
	int8_t nx = (int8_t)(KlBlk[id].x + dx);
	int8_t ny = (int8_t)(KlBlk[id].y + dy);
	uint8_t r, c;

	if (nx < 0 || ny < 0 || nx + KlBlk[id].w > KL_W || ny + KlBlk[id].h > KL_H)
	{
		return 0;
	}

	for (r = 0; r < KlBlk[id].h; r++)
	{
		for (c = 0; c < KlBlk[id].w; c++)
		{
			uint8_t occ = KlGrid[ny + r][nx + c];
			if (occ != 0xFF && occ != id)
			{
				return 0;
			}
		}
	}

	KlBlk[id].x = nx;
	KlBlk[id].y = ny;
	RebuildGrid();
	if (KlSteps < 999) KlSteps++;
	if (KlBlk[0].x == 1 && KlBlk[0].y == 3)
	{
		KlWin = 1;
	}
	return 1;
}

static void Render_Klotski(void)
{
	uint8_t i;
	int16_t ox = 8, oy = 1;
	int16_t x, y, w, h;

	OLED_ClearBuf();

	/* 外框与底部曹操出口缺口 */
	OLED_DrawRect(ox - 1, oy - 1, KL_W * 12 + 2, KL_H * 12 + 2, 1);
	OLED_DrawHLine(ox + 12, ox + 35, oy + KL_H * 12, 0);

	/* 绘制 10 个三国滑块 */
	for (i = 0; i < KL_MAX_BLK; i++)
	{
		x = ox + (int16_t)KlBlk[i].x * 12;
		y = oy + (int16_t)KlBlk[i].y * 12;
		w = (int16_t)KlBlk[i].w * 12 - 2;
		h = (int16_t)KlBlk[i].h * 12 - 2;

		if ((int8_t)i == KlSel)
		{
			OLED_FillRect(x + 1, y + 1, w, h, 1);
			if (i == 0)
			{
				OLED_DrawRect(x + 4, y + 4, w - 6, h - 6, 0);
			}
		}
		else
		{
			OLED_DrawRect(x + 1, y + 1, w, h, 1);
			if (i == 0)
			{
				/* 曹操主块: 双框+实心徽记 */
				OLED_DrawRect(x + 3, y + 3, w - 4, h - 4, 1);
				OLED_FillRect(x + 8, y + 8, 6, 6, 1);
			}
			else
			{
				OLED_DrawPixel(x + (w >> 1) + 1, y + (h >> 1) + 1, 1);
			}
		}
	}

	/* 选块光标 */
	if (KlSel < 0 && !KlWin && (KlTick & 4))
	{
		x = ox + (int16_t)KlCurX * 12;
		y = oy + (int16_t)KlCurY * 12;
		OLED_DrawRect(x + 3, y + 3, 6, 6, 1);
	}

	/* 右侧信息栏 */
	OLED_DrawVLine(64, 0, 63, 1);
	OLED_DrawString5x7(68, 3, "KLOTSKI", 1);
	OLED_DrawHLine(68, 124, 12, 1);

	OLED_DrawString5x7(68, 16, "ST:", 1);
	OLED_DrawNum5x7(88, 16, KlSteps, 3, 1);

	if (KlWin)
	{
		OLED_DrawString5x7(68, 30, "ESCAPED!", 1);
		OLED_DrawString5x7(68, 44, "A:Again", 1);
	}
	else if (KlSel >= 0)
	{
		OLED_DrawString5x7(68, 28, "MOVING", 1);
		OLED_DrawString5x7(68, 40, "A:Drop", 1);
		OLED_DrawString5x7(68, 52, "1s:Menu", 1);
	}
	else
	{
		OLED_DrawString5x7(68, 28, "SELECT", 1);
		OLED_DrawString5x7(68, 40, "A:Grab", 1);
		OLED_DrawString5x7(68, 52, "1s:Menu", 1);
	}

	ExitHold_DrawBar();
	OLED_Update();
}

uint8_t Klotski_Loop(void)
{
	uint8_t key;

	key = ADKey_ParseKey(ADKey_GetADC());
	if (ExitHold_Update(key))
	{
		return 1;
	}

	KlTick++;
	if (key != KlPrevKey && key != 0)
	{
		if (KlWin)
		{
			if (key == 5)
			{
				Delay_ms(150);
				Klotski_Init();
			}
		}
		else if (KlSel < 0)
		{
			if (key == 1 && KlCurX > 0) KlCurX--;
			else if (key == 4 && KlCurX < KL_W - 1) KlCurX++;
			else if (key == 2 && KlCurY > 0) KlCurY--;
			else if (key == 3 && KlCurY < KL_H - 1) KlCurY++;
			else if (key == 5)
			{
				uint8_t id = KlGrid[KlCurY][KlCurX];
				if (id != 0xFF) KlSel = (int8_t)id;
			}
		}
		else
		{
			if (key == 1)      TrySlide((uint8_t)KlSel, -1, 0);
			else if (key == 4) TrySlide((uint8_t)KlSel, 1, 0);
			else if (key == 2) TrySlide((uint8_t)KlSel, 0, -1);
			else if (key == 3) TrySlide((uint8_t)KlSel, 0, 1);
			else if (key == 5)
			{
				KlCurX = KlBlk[KlSel].x;
				KlCurY = KlBlk[KlSel].y;
				KlSel = -1;
			}
		}
	}

	KlPrevKey = key;
	Render_Klotski();
	Delay_ms(30);
	return 0;
}
