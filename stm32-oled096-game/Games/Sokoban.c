#include "Sokoban.h"
#include "OLED.h"
#include "ADKey.h"
#include "Delay.h"
#include "GameMenu.h"

#define PB_N			5
#define PB_MAX_ROOMS	3
#define PB_LEVELS		20
#define PB_MAX_DEPTH	10

#define PB_FLOOR_EMPTY	0
#define PB_FLOOR_WALL	1
#define PB_FLOOR_GOAL	2

#define OBJ_EMPTY		0
#define OBJ_PLAYER		1
#define OBJ_BOX			2
#define OBJ_ROOM_BASE	10	/* 10 + roomId 表示嵌套箱子 (可指向自身!) */

#define SK_SELECT		0
#define SK_PLAY			1
#define SK_WIN_ALL		2

#define ANIM_NONE		0
#define ANIM_ZOOM_IN	1	/* 进入嵌套箱子: 放大动画 */
#define ANIM_ZOOM_OUT	2	/* 退出嵌套箱子: 缩小动画 */
#define ANIM_PULSE		3	/* 推入/推出箱子: 波纹缩放反馈 */
#define ANIM_STEPS		6

typedef struct {
	uint8_t roomCount;
	const char *rooms[PB_MAX_ROOMS][PB_N];
} RecBoxLevel_t;

/*
 * 20 关递归/嵌套推箱子 (全部 20 关均经精确 BFS 验证必可解)
 * 符号: '#' 墙, '.' 目标点, '@' 玩家, '$' 普通箱子, '0'/'1'/'2' 嵌套箱子(对应房间 0/1/2)
 */
static const RecBoxLevel_t PbLevels[PB_LEVELS] = {
	/* LV 01 (最优5步): 自我递归入门 */
	{ 1, { { "#####", "#.# #", "  # #", "#@$0#", "#####" },
	       { "#####", "#####", "#####", "#####", "#####" },
	       { "#####", "#####", "#####", "#####", "#####" } } },
	/* LV 02 (最优6步): 初入箱中 */
	{ 2, { { "#####", "#   #", "#@$1#", "#   #", "#####" },
	       { "#####", "# . #", "    #", "#   #", "#####" },
	       { "#####", "#####", "#####", "#####", "#####" } } },
	/* LV 03 (最优8步): 双向穿越 */
	{ 2, { { "#####", "#.#.#", "#@1$#", "#   #", "#####" },
	       { "#####", "#   #", "     ", "#   #", "#####" },
	       { "#####", "#####", "#####", "#####", "#####" } } },
	/* LV 04 (最优8步): 双目标初试 */
	{ 2, { { "#####", "# . #", "#@$1#", "#   #", "#####" },
	       { "#####", "# . #", "  $ #", "#   #", "#####" },
	       { "#####", "#####", "#####", "#####", "#####" } } },
	/* LV 05 (最优9步): 上下门洞 */
	{ 2, { { "#####", "#@  #", "# $ #", "# 1.#", "#####" },
	       { "## ##", "#   #", "# . #", "#   #", "## ##" },
	       { "#####", "#####", "#####", "#####", "#####" } } },
	/* LV 06 (最优10步): 隔空取物 */
	{ 2, { { "#####", "#.$ #", "#@ 1#", "#  .#", "#####" },
	       { "## ##", "#   #", "  $ #", "#   #", "#####" },
	       { "#####", "#####", "#####", "#####", "#####" } } },
	/* LV 07 (最优11步): 巧移门箱 */
	{ 2, { { "#####", "#   #", "#@$1#", "#  .#", "#####" },
	       { "#####", "# . #", "    #", "#   #", "#####" },
	       { "#####", "#####", "#####", "#####", "#####" } } },
	/* LV 08 (最优11步): 穿墙借道 */
	{ 2, { { "#####", "#.# #", "# 1 #", "#@$ #", "#####" },
	       { "## ##", "#   #", "     ", "#   #", "## ##" },
	       { "#####", "#####", "#####", "#####", "#####" } } },
	/* LV 09 (最优11步): 互嵌初体验 */
	{ 3, { { "#####", "# $ #", "#@1 #", "#  .#", "#####" },
	       { "#####", "# . #", "  2 #", "#   #", "#####" },
	       { "#####", "#   #", "  1 #", "#   #", "#####" } } },
	/* LV 10 (最优12步): 隔墙送箱 */
	{ 1, { { "#####", "#.# #", "  # #", "#@ 0#", "# $ #" },
	       { "#####", "#####", "#####", "#####", "#####" },
	       { "#####", "#####", "#####", "#####", "#####" } } },
	/* LV 11 (最优13步): 无穷悖论 */
	{ 2, { { "#####", "#.# #", "  # #", "#@10#", "#####" },
	       { "#####", "# . #", "  $ #", "#   #", "#####" },
	       { "#####", "#####", "#####", "#####", "#####" } } },
	/* LV 12 (最优13步): 十字通廊 */
	{ 2, { { "#####", "# . #", "#@1 #", "# . #", "#####" },
	       { "## ##", "#   #", "  $ #", "#   #", "## ##" },
	       { "#####", "#####", "#####", "#####", "#####" } } },
	/* LV 13 (最优13步): 三重悖论 */
	{ 3, { { "#####", "#.# #", "  # #", "#@10#", "#####" },
	       { "#####", "#   #", "  2 #", "# . #", "#####" },
	       { "#####", "#   #", "  $ #", "#   #", "#####" } } },
	/* LV 14 (最优14步): 借腹生子 */
	{ 3, { { "#####", "#@  #", "# $2#", "#  1#", "#####" },
	       { "## ##", "# . #", "    #", "#   #", "#####" },
	       { "#####", "# . #", "    #", "#   #", "#####" } } },
	/* LV 15 (最优18步): 探囊取物 */
	{ 2, { { "#####", "#.  #", "#@ 1#", "#  .#", "#####" },
	       { "#####", "#   #", "  $ #", "#   #", "#####" },
	       { "#####", "#####", "#####", "#####", "#####" } } },
	/* LV 16 (最优19步): 三重归位 */
	{ 3, { { "#####", "#  .#", "#@ 1#", "#   #", "#####" },
	       { "#####", "#  .#", "  2 #", "#   #", "#####" },
	       { "#####", "# . #", "  $ #", "#   #", "#####" } } },
	/* LV 17 (最优22步): 箱中有箱 */
	{ 3, { { "#####", "#   #", "#@ 1#", "#  .#", "#####" },
	       { "#####", "#.  #", "   2#", "#   #", "#####" },
	       { "#####", "#   #", "  $ #", "#   #", "#####" } } },
	/* LV 18 (最优26步): 双箱齐驱 */
	{ 3, { { "#####", "# 1 #", "#@  #", "# 2 #", "#####" },
	       { "#####", "#.  #", "  $ #", "#   #", "#####" },
	       { "#####", "#  .#", "# $  ", "#   #", "#####" } } },
	/* LV 19 (最优32步): 移花接木 */
	{ 3, { { "#####", "#.# #", "#@1 #", "#   #", "#####" },
	       { "#####", "#   #", "  2 #", "# . #", "#####" },
	       { "## ##", "# $ #", "    #", "#   #", "#####" } } },
	/* LV 20 (最优34步): 终极互为内外 */
	{ 3, { { "#####", "# $ #", "#@1 #", "# . #", "#####" },
	       { "#####", "# . #", "  2 #", "#   #", "#####" },
	       { "#####", "#   #", "  1 #", "#   #", "#####" } } }
};

static uint8_t SkState;
static uint8_t SkLevel;
static uint8_t RoomCount;
static uint8_t Floor[PB_MAX_ROOMS][PB_N][PB_N];
static uint8_t Obj[PB_MAX_ROOMS][PB_N][PB_N];
static uint8_t SnapStack[PB_MAX_DEPTH + 1][PB_MAX_ROOMS][PB_N][PB_N];
static uint8_t PlayerRoom;
static int8_t  Px, Py;
static uint16_t Steps;
static uint8_t PrevKey;
static uint8_t ClearTimer;
static uint8_t AnimType;
static uint8_t AnimFrame;
static uint8_t AnimSubRoom;
static int16_t AnimBoxX, AnimBoxY;

static void CopyObj(uint8_t dst[PB_MAX_ROOMS][PB_N][PB_N],
                    uint8_t src[PB_MAX_ROOMS][PB_N][PB_N])
{
	uint8_t r, y, x;
	for (r = 0; r < RoomCount; r++)
	{
		for (y = 0; y < PB_N; y++)
		{
			for (x = 0; x < PB_N; x++)
			{
				dst[r][y][x] = src[r][y][x];
			}
		}
	}
}

static uint8_t FindPlayer(void)
{
	uint8_t r, y, x;
	for (r = 0; r < RoomCount; r++)
	{
		for (y = 0; y < PB_N; y++)
		{
			for (x = 0; x < PB_N; x++)
			{
				if (Obj[r][y][x] == OBJ_PLAYER)
				{
					PlayerRoom = r;
					Px = (int8_t)x;
					Py = (int8_t)y;
					return 1;
				}
			}
		}
	}
	return 0;
}

static uint8_t FindRoomParent(uint8_t targetRoom, uint8_t *pr, int8_t *px, int8_t *py)
{
	uint8_t r, y, x;
	uint8_t code = (uint8_t)(OBJ_ROOM_BASE + targetRoom);

	for (r = 0; r < RoomCount; r++)
	{
		for (y = 0; y < PB_N; y++)
		{
			for (x = 0; x < PB_N; x++)
			{
				if (Obj[r][y][x] == code)
				{
					*pr = r;
					*px = (int8_t)x;
					*py = (int8_t)y;
					return 1;
				}
			}
		}
	}
	return 0;
}

static void LoadSokoLevel(uint8_t lv)
{
	uint8_t r, y, x;
	char ch;

	SkLevel = lv;
	RoomCount = PbLevels[lv].roomCount;
	Steps = 0;
	ClearTimer = 0;
	AnimType = ANIM_NONE;
	AnimFrame = 0;

	for (r = 0; r < RoomCount; r++)
	{
		for (y = 0; y < PB_N; y++)
		{
			for (x = 0; x < PB_N; x++)
			{
				ch = PbLevels[lv].rooms[r][y][x];
				Floor[r][y][x] = PB_FLOOR_EMPTY;
				Obj[r][y][x] = OBJ_EMPTY;

				if (ch == '#')
				{
					Floor[r][y][x] = PB_FLOOR_WALL;
				}
				else if (ch == '.')
				{
					Floor[r][y][x] = PB_FLOOR_GOAL;
				}
				else if (ch == '@')
				{
					Obj[r][y][x] = OBJ_PLAYER;
				}
				else if (ch == '$')
				{
					Obj[r][y][x] = OBJ_BOX;
				}
				else if (ch >= '0' && ch <= '2')
				{
					Obj[r][y][x] = (uint8_t)(OBJ_ROOM_BASE + (ch - '0'));
				}
			}
		}
	}
	FindPlayer();
}

void Sokoban_Init(void)
{
	SkState = SK_SELECT;
	SkLevel = 0;
	PrevKey = 0;
	LoadSokoLevel(0);
}

static uint8_t CheckSokoWin(void)
{
	uint8_t r, y, x;
	for (r = 0; r < RoomCount; r++)
	{
		for (y = 0; y < PB_N; y++)
		{
			for (x = 0; x < PB_N; x++)
			{
				if (Floor[r][y][x] == PB_FLOOR_GOAL && Obj[r][y][x] < OBJ_BOX)
				{
					return 0;
				}
			}
		}
	}
	return 1;
}

static uint8_t TryPush(uint8_t r, int8_t x, int8_t y, int8_t dx, int8_t dy, uint8_t depth);

static uint8_t MoveInto(uint8_t sr, int8_t sx, int8_t sy,
                        uint8_t tr, int8_t tx, int8_t ty,
                        int8_t dx, int8_t dy, uint8_t depth)
{
	uint8_t target, pr, sub;
	int8_t px, py, ex, ey;

	if (depth >= PB_MAX_DEPTH)
	{
		return 0;
	}

	/* 越界: 尝试从当前房间穿出到父箱子所在的外部空间 */
	if (tx < 0 || tx >= PB_N || ty < 0 || ty >= PB_N)
	{
		if (!FindRoomParent(tr, &pr, &px, &py))
		{
			return 0;
		}
		if (MoveInto(sr, sx, sy, pr, (int8_t)(px + dx), (int8_t)(py + dy),
		             dx, dy, (uint8_t)(depth + 1)))
		{
			if (sr == PlayerRoom && sx == Px && sy == Py)
			{
				AnimType = ANIM_ZOOM_OUT;
				AnimFrame = 1;
				AnimSubRoom = tr;
				AnimBoxX = (int16_t)(2 + (int16_t)px * 12);
				AnimBoxY = (int16_t)(2 + (int16_t)py * 12);
			}
			else if (AnimType == ANIM_NONE && pr == PlayerRoom)
			{
				AnimType = ANIM_PULSE;
				AnimFrame = 1;
				AnimBoxX = (int16_t)(2 + (int16_t)px * 12);
				AnimBoxY = (int16_t)(2 + (int16_t)py * 12);
			}
			return 1;
		}
		return 0;
	}

	if (Floor[tr][ty][tx] == PB_FLOOR_WALL)
	{
		return 0;
	}

	target = Obj[tr][ty][tx];
	if (target == OBJ_EMPTY)
	{
		Obj[tr][ty][tx] = Obj[sr][sy][sx];
		Obj[sr][sy][sx] = OBJ_EMPTY;
		return 1;
	}

	/* 1. 优先尝试普通推动前方物体 */
	CopyObj(SnapStack[depth], Obj);
	if (TryPush(tr, tx, ty, dx, dy, (uint8_t)(depth + 1)))
	{
		if (Obj[tr][ty][tx] == OBJ_EMPTY)
		{
			Obj[tr][ty][tx] = Obj[sr][sy][sx];
			Obj[sr][sy][sx] = OBJ_EMPTY;
			return 1;
		}
	}
	CopyObj(Obj, SnapStack[depth]);

	/* 2. 推不动且前方是嵌套箱子: 尝试钻入该箱子内部! */
	if (target >= OBJ_ROOM_BASE)
	{
		sub = (uint8_t)(target - OBJ_ROOM_BASE);
		if (dx > 0)      { ex = 0; ey = 2; }
		else if (dx < 0) { ex = 4; ey = 2; }
		else if (dy > 0) { ex = 2; ey = 0; }
		else             { ex = 2; ey = 4; }

		if (MoveInto(sr, sx, sy, sub, ex, ey, dx, dy, (uint8_t)(depth + 1)))
		{
			if (sr == PlayerRoom && sx == Px && sy == Py)
			{
				AnimType = ANIM_ZOOM_IN;
				AnimFrame = 1;
				AnimSubRoom = sub;
				AnimBoxX = (int16_t)(2 + (int16_t)tx * 12);
				AnimBoxY = (int16_t)(2 + (int16_t)ty * 12);
			}
			else if (AnimType == ANIM_NONE && tr == PlayerRoom)
			{
				AnimType = ANIM_PULSE;
				AnimFrame = 1;
				AnimBoxX = (int16_t)(2 + (int16_t)tx * 12);
				AnimBoxY = (int16_t)(2 + (int16_t)ty * 12);
			}
			return 1;
		}
	}

	return 0;
}

static uint8_t TryPush(uint8_t r, int8_t x, int8_t y, int8_t dx, int8_t dy, uint8_t depth)
{
	uint8_t pr;
	int8_t px, py;
	int8_t nx = (int8_t)(x + dx);
	int8_t ny = (int8_t)(y + dy);

	if (depth >= PB_MAX_DEPTH)
	{
		return 0;
	}

	if (nx < 0 || nx >= PB_N || ny < 0 || ny >= PB_N)
	{
		if (!FindRoomParent(r, &pr, &px, &py))
		{
			return 0;
		}
		if (MoveInto(r, x, y, pr, (int8_t)(px + dx), (int8_t)(py + dy),
		             dx, dy, (uint8_t)(depth + 1)))
		{
			if (r == PlayerRoom && x == Px && y == Py)
			{
				AnimType = ANIM_ZOOM_OUT;
				AnimFrame = 1;
				AnimSubRoom = r;
				AnimBoxX = (int16_t)(2 + (int16_t)px * 12);
				AnimBoxY = (int16_t)(2 + (int16_t)py * 12);
			}
			else if (AnimType == ANIM_NONE && pr == PlayerRoom)
			{
				AnimType = ANIM_PULSE;
				AnimFrame = 1;
				AnimBoxX = (int16_t)(2 + (int16_t)px * 12);
				AnimBoxY = (int16_t)(2 + (int16_t)py * 12);
			}
			return 1;
		}
		return 0;
	}

	return MoveInto(r, x, y, r, nx, ny, dx, dy, (uint8_t)(depth + 1));
}

static void TryMove(int8_t dx, int8_t dy)
{
	AnimType = ANIM_NONE;
	AnimFrame = 0;
	if (TryPush(PlayerRoom, Px, Py, dx, dy, 0))
	{
		FindPlayer();
		if (Steps < 999) Steps++;
		if (CheckSokoWin())
		{
			ClearTimer = 25;
		}
	}
}

/* 在 12x12 格子内绘制嵌套箱子及其 5x5 实时缩略预览 */
static void DrawPortalBox(int16_t x, int16_t y, uint8_t subRoom, uint8_t onGoal)
{
	uint8_t mx, my;
	int16_t px, py;

	/* 外框 (对应有开口的一侧留出 4px 门洞提示) */
	OLED_DrawRect(x, y, 12, 12, 1);
	if (Floor[subRoom][2][0] != PB_FLOOR_WALL) OLED_DrawVLine(x, y + 4, y + 7, 0);
	if (Floor[subRoom][2][4] != PB_FLOOR_WALL) OLED_DrawVLine(x + 11, y + 4, y + 7, 0);
	if (Floor[subRoom][0][2] != PB_FLOOR_WALL) OLED_DrawHLine(x + 4, x + 7, y, 0);
	if (Floor[subRoom][4][2] != PB_FLOOR_WALL) OLED_DrawHLine(x + 4, x + 7, y + 11, 0);

	/* 内部 5x5 实时微缩画面 (每格 2x2) */
	for (my = 0; my < PB_N; my++)
	{
		for (mx = 0; mx < PB_N; mx++)
		{
			px = x + 1 + (int16_t)mx * 2;
			py = y + 1 + (int16_t)my * 2;

			if (Obj[subRoom][my][mx] >= OBJ_BOX)
			{
				OLED_FillRect(px, py, 2, 2, 1);
			}
			else if (Obj[subRoom][my][mx] == OBJ_PLAYER)
			{
				OLED_DrawPixel(px, py, 1);
				OLED_DrawPixel(px + 1, py + 1, 1);
			}
			else if (Floor[subRoom][my][mx] == PB_FLOOR_WALL)
			{
				/* 仅绘制内墙，避免与外框粘连 */
				if (mx > 0 && mx < 4 && my > 0 && my < 4)
				{
					OLED_FillRect(px, py, 2, 2, 1);
				}
			}
			else if (Floor[subRoom][my][mx] == PB_FLOOR_GOAL)
			{
				OLED_DrawPixel(px, py, 1);
			}
		}
	}

	/* 若嵌套箱子正压在目标点上，四角加粗提示 */
	if (onGoal)
	{
		OLED_DrawPixel(x + 1, y + 1, 1);
		OLED_DrawPixel(x + 10, y + 1, 1);
		OLED_DrawPixel(x + 1, y + 10, 1);
		OLED_DrawPixel(x + 10, y + 10, 1);
	}
}

/* 将指定房间按任意矩形 (rx, ry, rw, rh) 缩放绘制，用于进出箱子缩放动画 */
static void RenderScaledRoom(uint8_t room, int16_t rx, int16_t ry, int16_t rw, int16_t rh)
{
	uint8_t r, c, fl, obj;
	int16_t x0, x1, y0, y1, cw, ch;

	OLED_FillRect(rx, ry, rw, rh, 0);
	for (r = 0; r < PB_N; r++)
	{
		y0 = (int16_t)(ry + ((int16_t)r * rh) / PB_N);
		y1 = (int16_t)(ry + ((int16_t)(r + 1) * rh) / PB_N);
		ch = (int16_t)(y1 - y0);
		if (ch < 1) ch = 1;

		for (c = 0; c < PB_N; c++)
		{
			x0 = (int16_t)(rx + ((int16_t)c * rw) / PB_N);
			x1 = (int16_t)(rx + ((int16_t)(c + 1) * rw) / PB_N);
			cw = (int16_t)(x1 - x0);
			if (cw < 1) cw = 1;

			fl = Floor[room][r][c];
			obj = Obj[room][r][c];

			if (fl == PB_FLOOR_WALL)
			{
				OLED_FillRect(x0, y0, cw, ch, 1);
			}
			else if (obj >= OBJ_BOX)
			{
				if (cw >= 5 && ch >= 5)
				{
					OLED_DrawRect(x0 + 1, y0 + 1, cw - 2, ch - 2, 1);
				}
				else
				{
					OLED_FillRect(x0, y0, cw, ch, 1);
				}
			}
			else if (obj == OBJ_PLAYER)
			{
				OLED_FillRect(x0 + (cw >> 2), y0 + (ch >> 2),
				              (cw >> 1) + 1, (ch >> 1) + 1, 1);
			}
			else if (fl == PB_FLOOR_GOAL)
			{
				OLED_DrawPixel(x0 + (cw >> 1), y0 + (ch >> 1), 1);
			}
		}
	}
	OLED_DrawRect(rx, ry, rw, rh, 1);
}

static void RenderRoomFull(void)
{
	uint8_t r, c, obj, fl;
	int16_t ox = 2;
	int16_t oy = 2;
	int16_t x, y;

	/* 左侧 5x5 当前房间 (每格 12x12 = 60x60) */
	for (r = 0; r < PB_N; r++)
	{
		for (c = 0; c < PB_N; c++)
		{
			x = ox + (int16_t)c * 12;
			y = oy + (int16_t)r * 12;
			fl = Floor[PlayerRoom][r][c];
			obj = Obj[PlayerRoom][r][c];

			if (fl == PB_FLOOR_WALL)
			{
				OLED_FillRect(x, y, 12, 12, 1);
				OLED_DrawHLine(x + 1, x + 10, y + 5, 0);
				OLED_DrawVLine(x + 5, y + 1, y + 4, 0);
				OLED_DrawVLine(x + 8, y + 6, y + 10, 0);
			}
			else if (obj == OBJ_BOX)
			{
				if (fl == PB_FLOOR_GOAL)
				{
					OLED_FillRect(x + 1, y + 1, 10, 10, 1);
					OLED_FillRect(x + 4, y + 4, 4, 4, 0);
				}
				else
				{
					OLED_DrawRect(x + 1, y + 1, 10, 10, 1);
					OLED_DrawRect(x + 3, y + 3, 6, 6, 1);
				}
			}
			else if (obj >= OBJ_ROOM_BASE)
			{
				DrawPortalBox(x, y, (uint8_t)(obj - OBJ_ROOM_BASE),
				              (fl == PB_FLOOR_GOAL) ? 1 : 0);
			}
			else if (obj == OBJ_PLAYER)
			{
				/* 若脚下是目标点，保留四角提示 */
				if (fl == PB_FLOOR_GOAL)
				{
					OLED_DrawPixel(x + 1, y + 1, 1);
					OLED_DrawPixel(x + 10, y + 1, 1);
					OLED_DrawPixel(x + 1, y + 10, 1);
					OLED_DrawPixel(x + 10, y + 10, 1);
				}
				/* 玩家小人 */
				OLED_FillRect(x + 4, y + 2, 4, 3, 1);
				OLED_DrawHLine(x + 2, x + 9, y + 6, 1);
				OLED_FillRect(x + 4, y + 5, 4, 3, 1);
				OLED_DrawVLine(x + 4, y + 8, y + 10, 1);
				OLED_DrawVLine(x + 7, y + 8, y + 10, 1);
			}
			else if (fl == PB_FLOOR_GOAL)
			{
				/* 空目标点: 十字准星 + 四角点 */
				OLED_DrawHLine(x + 4, x + 7, y + 5, 1);
				OLED_DrawHLine(x + 4, x + 7, y + 6, 1);
				OLED_DrawVLine(x + 5, y + 4, y + 7, 1);
				OLED_DrawVLine(x + 6, y + 4, y + 7, 1);
				OLED_DrawPixel(x + 2, y + 2, 1);
				OLED_DrawPixel(x + 9, y + 2, 1);
				OLED_DrawPixel(x + 2, y + 9, 1);
				OLED_DrawPixel(x + 9, y + 9, 1);
			}
		}
	}
}

static void Render_Sokoban(void)
{
	int16_t rx, ry, rw, rh, t, pad;

	OLED_ClearBuf();

	if (AnimType == ANIM_ZOOM_IN)
	{
		t = (int16_t)AnimFrame;
		rx = (int16_t)(AnimBoxX + ((2 - AnimBoxX) * t) / ANIM_STEPS);
		ry = (int16_t)(AnimBoxY + ((2 - AnimBoxY) * t) / ANIM_STEPS);
		rw = (int16_t)(12 + (48 * t) / ANIM_STEPS);
		rh = (int16_t)(12 + (48 * t) / ANIM_STEPS);
		RenderScaledRoom(PlayerRoom, rx, ry, rw, rh);
	}
	else if (AnimType == ANIM_ZOOM_OUT)
	{
		RenderRoomFull();
		t = (int16_t)AnimFrame;
		rx = (int16_t)(2 + ((AnimBoxX - 2) * t) / ANIM_STEPS);
		ry = (int16_t)(2 + ((AnimBoxY - 2) * t) / ANIM_STEPS);
		rw = (int16_t)(60 - (48 * t) / ANIM_STEPS);
		rh = (int16_t)(60 - (48 * t) / ANIM_STEPS);
		RenderScaledRoom(AnimSubRoom, rx, ry, rw, rh);
	}
	else
	{
		RenderRoomFull();
		if (AnimType == ANIM_PULSE)
		{
			pad = (AnimFrame <= 3) ? (int16_t)AnimFrame : (int16_t)(ANIM_STEPS + 1 - AnimFrame);
			OLED_DrawRect(AnimBoxX - pad, AnimBoxY - pad,
			              12 + pad * 2, 12 + pad * 2, 1);
		}
	}

	/* 右侧信息栏 */
	OLED_DrawVLine(64, 0, 63, 1);
	OLED_DrawString5x7(68, 3, "SOKOBAN", 1);
	OLED_DrawHLine(68, 124, 12, 1);

	OLED_DrawString5x7(68, 16, "LV:", 1);
	OLED_DrawNum5x7(86, 16, (uint32_t)(SkLevel + 1), 2, 1);
	OLED_DrawString5x7(99, 16, "/20", 1);

	if (PlayerRoom == 0)
	{
		OLED_DrawString5x7(68, 26, "RM:OUT", 1);
	}
	else if (PlayerRoom == 1)
	{
		OLED_DrawString5x7(68, 26, "RM:BOX1", 1);
	}
	else
	{
		OLED_DrawString5x7(68, 26, "RM:BOX2", 1);
	}

	OLED_DrawString5x7(68, 36, "ST:", 1);
	OLED_DrawNum5x7(88, 36, Steps, 3, 1);

	if (ClearTimer > 0)
	{
		OLED_DrawString5x7(68, 48, "CLEAR!", 1);
	}
	else
	{
		OLED_DrawString5x7(68, 46, "A:Reset", 1);
		OLED_DrawString5x7(68, 55, "1s:Menu", 1);
	}

	ExitHold_DrawBar();
	OLED_Update();
}

static void Render_SokoSelect(void)
{
	OLED_ClearBuf();
	OLED_DrawRect(0, 0, 128, 64, 1);
	OLED_DrawString5x7(20, 6, "SOKOBAN  20", 1);
	OLED_DrawHLine(12, 115, 15, 1);

	OLED_DrawString5x7(22, 24, "< LEVEL ", 1);
	OLED_DrawNum5x7(70, 24, (uint32_t)(SkLevel + 1), 2, 1);
	OLED_DrawString5x7(84, 24, " >", 1);

	OLED_DrawString5x7(24, 38, "20 PUZZLES", 1);
	OLED_DrawString5x7(14, 51, "A:Play   1s:Menu", 1);
	ExitHold_DrawBar();
	OLED_Update();
}

uint8_t Sokoban_Loop(void)
{
	uint8_t key;

	key = ADKey_ParseKey(ADKey_GetADC());
	if (ExitHold_Update(key))
	{
		return 1;
	}

	if (SkState == SK_SELECT)
	{
		Render_SokoSelect();
		if (key != PrevKey)
		{
			if (key == 4 || key == 2)
			{
				SkLevel = (uint8_t)((SkLevel + 1) % PB_LEVELS);
			}
			else if (key == 1 || key == 3)
			{
				SkLevel = (uint8_t)((SkLevel + PB_LEVELS - 1) % PB_LEVELS);
			}
			else if (key == 5)
			{
				LoadSokoLevel(SkLevel);
				SkState = SK_PLAY;
			}
		}
		PrevKey = key;
		Delay_ms(25);
	}
	else if (SkState == SK_PLAY)
	{
		if (AnimType != ANIM_NONE)
		{
			Render_Sokoban();
			AnimFrame++;
			if (AnimFrame > ANIM_STEPS)
			{
				AnimType = ANIM_NONE;
				AnimFrame = 0;
			}
			PrevKey = key;
			Delay_ms(22);
			return 0;
		}
		else if (ClearTimer > 0)
		{
			ClearTimer--;
			if (ClearTimer == 0)
			{
				if (SkLevel + 1 < PB_LEVELS)
				{
					LoadSokoLevel((uint8_t)(SkLevel + 1));
				}
				else
				{
					SkState = SK_WIN_ALL;
				}
			}
		}
		else if (key != PrevKey)
		{
			if (key == 1)      TryMove(-1, 0);
			else if (key == 4) TryMove(1, 0);
			else if (key == 2) TryMove(0, -1);
			else if (key == 3) TryMove(0, 1);
			else if (key == 5) LoadSokoLevel(SkLevel);
			if (AnimType != ANIM_NONE)
			{
				PrevKey = key;
				return 0;
			}
		}
		PrevKey = key;
		Render_Sokoban();
		Delay_ms(30);
	}
	else
	{
		OLED_ClearBuf();
		OLED_DrawRect(0, 0, 128, 64, 1);
		OLED_DrawString5x7(16, 14, "ALL 20 LEVELS", 1);
		OLED_DrawString5x7(30, 28, "CLEARED!", 1);
		OLED_DrawString5x7(14, 48, "A:Select 1s:Menu", 1);
		ExitHold_DrawBar();
		OLED_Update();

		if (key == 5 && PrevKey == 0)
		{
			Delay_ms(200);
			SkState = SK_SELECT;
		}
		PrevKey = key;
		Delay_ms(40);
	}

	return 0;
}
