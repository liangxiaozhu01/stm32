#include "GameMenu.h"
#include "OLED.h"
#include "ADKey.h"
#include "Encoder.h"
#include "Delay.h"
#include "Screensaver.h"
#include "GameLoader.h"
#include "W25Q64.h"

#define APP_SCREENSAVER		0
#define APP_HOME			1
#define APP_GAME_LIST		2
#define APP_SETTINGS		3
#define APP_SWD_BRIDGE		4
#define APP_STORAGE			5

#define HOME_ITEM_COUNT		2		/* 0: 游戏, 1: 设置 */
#define VISIBLE_ROWS		3
#define SETTINGS_COUNT		5
#define SETTINGS_VIS_ROWS	4

/* SWD -> W25Qxx 共享 SRAM 邮箱协议（位于游戏运行区 0x20001000，不占 OS RAM） */
#define SWD_MBOX_ADDR		0x20001000UL
#define SWD_DATA_ADDR		0x20001020UL
#define SWD_DATA_MAX_LEN	8192U
#define SWD_MAGIC_READY		0x53574431UL	/* "SWD1" */
#define SWD_CMD_IDLE		0UL
#define SWD_CMD_WRITE		1UL
#define SWD_CMD_FINISH		2UL
#define SWD_CMD_CLEAR_ALL	3UL
#define SWD_CMD_SCAN_LIST	4UL
#define SWD_CMD_ERASE_RANGE	5UL
#define SWD_STATUS_IDLE		0UL
#define SWD_STATUS_BUSY		1UL
#define SWD_STATUS_OK		2UL
#define SWD_STATUS_ERR		3UL

typedef struct {
	volatile uint32_t magic;
	volatile uint32_t cmd;
	volatile uint32_t status;
	volatile uint32_t flashAddr;
	volatile uint32_t dataLen;
	volatile uint32_t totalBytes;
	volatile uint32_t doneBytes;
	volatile uint32_t flashCap;
} SwdMailbox_t;

/* TIM2 运行在 2000Hz (0.5ms / tick): 1秒 = 2000 ticks */
#define EXIT_HOLD_TICKS		2000
#define EXIT_SHOW_TICKS		400		/* 按住超过 0.2 秒才显示退出进度条 */

/* 屏保超时档位（单位：TIM2 ticks，0 表示关闭自动屏保） */
static const uint16_t kSaverTimeouts[4] = { 10000U, 30000U, 60000U, 0U };
static const char *const kSaverLabels[4] = { "5S", "15S", "30S", "OFF" };

/* 16x16 图标点阵：手柄（游戏）与 齿轮（设置），行优先 bit0 在左 */
static const uint16_t kIconGame[16] = {
	0x0000, 0x0000, 0x0FF0, 0x3FFC,
	0x7FFE, 0x7FFE, 0xF77F, 0xE23F,
	0xF73F, 0xFFFF, 0x7E7E, 0x7C3E,
	0x381C, 0x0000, 0x0000, 0x0000
};

static const uint16_t kIconSettings[16] = {
	0x0180, 0x0180, 0x1BD8, 0x3FFC,
	0x1FF8, 0x3C3C, 0xF81F, 0xF81F,
	0x3C3C, 0x1FF8, 0x3FFC, 0x1BD8,
	0x0180, 0x0180, 0x0000, 0x0000
};

static uint8_t CurrentApp;
static uint8_t HomeIdx;				/* 0 = GAMES, 1 = SETTINGS */
static uint8_t SelectedIdx;			/* 游戏菜单当前选中项 */
static uint8_t ScrollTop;			/* 游戏菜单滚动顶行 */
static uint8_t SettingsIdx;			/* 设置菜单当前选中项 */
static uint8_t SettingsTop;			/* 设置菜单滚动顶行 */
static uint8_t SaverMode;			/* 0:5S, 1:15S, 2:30S, 3:OFF */
static uint8_t Rotate180;			/* 1: 180度旋转(默认), 0: 0度正常 */
static uint8_t SaverReturnApp;		/* 进入屏保前的页面，退出屏保时原路返回 */

static uint8_t PrevMenuKey;
static uint8_t MenuWaitRelease;
static uint16_t IdleStartCnt;
static int32_t LastEncCount;

/* 长按退出状态 */
static uint8_t ExitHolding;
static uint16_t ExitStartCnt;
static uint16_t ExitElapsed;

/* 初始化 TIM2 为自由运行 2kHz 计数器 (无需中断，与 Delay 的 SysTick 互不冲突) */
static void Timer2_Init(void)
{
	TIM_TimeBaseInitTypeDef TIM_InitStructure;

	RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE);

	TIM_InitStructure.TIM_Prescaler = 36000 - 1;	/* 72MHz / 36000 = 2000Hz (0.5ms) */
	TIM_InitStructure.TIM_CounterMode = TIM_CounterMode_Up;
	TIM_InitStructure.TIM_Period = 0xFFFF;
	TIM_InitStructure.TIM_ClockDivision = TIM_CKD_DIV1;
	TIM_InitStructure.TIM_RepetitionCounter = 0;
	TIM_TimeBaseInit(TIM2, &TIM_InitStructure);

	TIM_Cmd(TIM2, ENABLE);
}

void ExitHold_Reset(void)
{
	ExitHolding = 0;
	ExitElapsed = 0;
}

uint8_t ExitHold_Update(uint8_t key)
{
	uint8_t mask = Key_GetMask();
	(void)key;

	/* 仅单独长按 B 键 1 秒返回游戏菜单（组合按方向+动作或长按 A 键均不会误触退出） */
	if (mask == KEY_B)
	{
		if (!ExitHolding)
		{
			ExitHolding = 1;
			ExitStartCnt = TIM2->CNT;
			ExitElapsed = 0;
		}
		else
		{
			ExitElapsed = (uint16_t)(TIM2->CNT - ExitStartCnt);
			if (ExitElapsed >= EXIT_HOLD_TICKS)
			{
				ExitHolding = 0;
				ExitElapsed = 0;
				return 1;
			}
		}
	}
	else
	{
		ExitHolding = 0;
		ExitElapsed = 0;
	}
	return 0;
}

void ExitHold_DrawBar(void)
{
	int16_t fillW;
	if (!ExitHolding || ExitElapsed < EXIT_SHOW_TICKS)
	{
		return;
	}

	fillW = (int16_t)(((uint32_t)ExitElapsed * 52) / EXIT_HOLD_TICKS);
	if (fillW > 52) fillW = 52;

	OLED_FillRect(18, 0, 92, 11, 0);
	OLED_DrawRect(18, 0, 92, 11, 1);
	OLED_DrawString5x7(21, 2, "EXIT", 1);
	OLED_DrawRect(48, 2, 56, 7, 1);
	if (fillW > 0)
	{
		OLED_FillRect(50, 4, fillW, 3, 1);
	}
}

static void DrawIcon16x2(int16_t x, int16_t y, const uint16_t *icon, uint8_t color)
{
	uint8_t r, c;
	uint16_t bits;

	for (r = 0; r < 16; r++)
	{
		bits = icon[r];
		for (c = 0; c < 16; c++)
		{
			if ((bits >> c) & 1U)
			{
				OLED_FillRect((int16_t)(x + c * 2), (int16_t)(y + r * 2), 2, 2, color);
			}
		}
	}
}

static void DrawHex24(int16_t x, int16_t y, uint32_t val, uint8_t color)
{
	static const char kHex[] = "0123456789ABCDEF";
	char buf[7];
	uint8_t i;

	for (i = 0; i < 6; i++)
	{
		buf[5 - i] = kHex[val & 0x0FU];
		val >>= 4;
	}
	buf[6] = '\0';
	OLED_DrawString5x7(x, y, buf, color);
}

/* 动态位宽无符号十进制绘制：0 显示 "0"，有多少位显示多少位，返回绘制后的新 X 坐标 */
static int16_t DrawUInt5x7(int16_t x, int16_t y, uint32_t val, uint8_t color)
{
	char rev[11];
	char buf[11];
	uint8_t n = 0;
	uint8_t i;

	if (val == 0U)
	{
		OLED_DrawChar5x7(x, y, '0', color);
		return (int16_t)(x + 6);
	}

	while (val > 0U && n < 10U)
	{
		rev[n++] = (char)('0' + (val % 10U));
		val /= 10U;
	}
	for (i = 0; i < n; i++)
	{
		buf[i] = rev[n - 1U - i];
	}
	buf[n] = '\0';
	OLED_DrawString5x7(x, y, buf, color);
	return (int16_t)(x + (int16_t)n * 6);
}

static void WaitInputRelease(void)
{
	while (Key_GetMask() != KEY_NONE || Encoder_IsButtonPressed())
	{
		Delay_ms(10);
	}
	LastEncCount = Encoder_GetCount();
	(void)Encoder_CheckButtonClick();
	PrevMenuKey = 0;
	IdleStartCnt = TIM2->CNT;
}

static void SwitchToPage(uint8_t app)
{
	ExitHold_Reset();
	PrevMenuKey = ADKey_ParseKey(Key_GetMask());
	MenuWaitRelease = (Key_GetMask() != KEY_NONE || Encoder_IsButtonPressed()) ? 1 : 0;
	LastEncCount = Encoder_GetCount();
	(void)Encoder_CheckButtonClick();
	IdleStartCnt = TIM2->CNT;
	CurrentApp = app;
}

/* ================= 一级主菜单：极简无边框（大图标 + 名字 + 左右提示） ================= */
static void Render_Home(void)
{
	OLED_ClearBuf();

	if (HomeIdx == 0)
	{
		DrawIcon16x2(48, 8, kIconGame, 1);
		OLED_DrawString5x7(49, 48, "GAMES", 1);
	}
	else
	{
		DrawIcon16x2(48, 8, kIconSettings, 1);
		OLED_DrawString5x7(40, 48, "SETTINGS", 1);
	}

	/* 左右切换箭头提示 */
	if (HomeIdx > 0)
	{
		OLED_DrawChar5x7(10, 28, '<', 1);
	}
	if (HomeIdx + 1 < HOME_ITEM_COUNT)
	{
		OLED_DrawChar5x7(112, 28, '>', 1);
	}

	OLED_Update();
}

/* ================= 游戏菜单：从 W25Q64 动态加载列表 ================= */
static void DrawBoostIcon(int16_t x, int16_t y, uint8_t color);

static void Render_GameList(void)
{
	uint8_t count = GameLoader_GetCount();
	uint8_t row, idx, textColor;
	int16_t y;

	OLED_ClearBuf();
	OLED_DrawRect(0, 0, 128, 64, 1);

	/* 顶部栏 */
	OLED_FillRect(1, 1, 126, 10, 1);
	OLED_DrawString5x7(6, 2, "GAMES", 0);
	if (GameLoader_IsFlashOk())
	{
		OLED_DrawNum5x7(108, 2, count, 2, 0);
	}

	if (!GameLoader_IsFlashOk())
	{
		OLED_DrawString5x7(16, 22, "W25QXX NOT FOUND", 1);
		OLED_DrawString5x7(22, 35, "SPI1: PA4-PA7", 1);
		OLED_DrawString5x7(28, 50, "B/SW: BACK", 1);
		OLED_Update();
		return;
	}

	if (count == 0)
	{
		OLED_DrawString5x7(22, 22, "W25QXX READY", 1);
		OLED_DrawString5x7(16, 35, "NO GAMES FOUND", 1);
		OLED_DrawString5x7(28, 50, "B/SW: BACK", 1);
		OLED_Update();
		return;
	}

	if (SelectedIdx >= count)
	{
		SelectedIdx = (uint8_t)(count - 1);
	}
	if (SelectedIdx < ScrollTop)
	{
		ScrollTop = SelectedIdx;
	}
	else if (SelectedIdx >= ScrollTop + VISIBLE_ROWS)
	{
		ScrollTop = (uint8_t)(SelectedIdx - VISIBLE_ROWS + 1);
	}

	for (row = 0; row < VISIBLE_ROWS; row++)
	{
		idx = (uint8_t)(ScrollTop + row);
		if (idx >= count) break;
		y = 14 + (int16_t)row * 16;

		if (SelectedIdx == idx)
		{
			OLED_FillRect(4, y, 114, 14, 1);
			OLED_DrawChar5x7(6, y + 4, '>', 0);
			textColor = 0;
		}
		else
		{
			textColor = 1;
		}

		/* 序号 + 从 W25Q64 懒加载绘制游戏标题点阵 */
		OLED_DrawNum5x7(13, y + 4, (uint32_t)(idx + 1U), 2, textColor);
		OLED_DrawChar5x7(25, y + 4, '.', textColor);
		GameLoader_DrawTitle(idx, 32, (int16_t)(y + 1), textColor);
		if (GameLoader_IsFlashBoost(idx))
		{
			DrawBoostIcon(108, (int16_t)(y + 2), textColor);
		}
	}

	if (ScrollTop > 0)
	{
		OLED_DrawChar5x7(120, 16, '^', 1);
	}
	if (ScrollTop + VISIBLE_ROWS < count)
	{
		OLED_DrawChar5x7(120, 51, 'v', 1);
	}

	OLED_Update();
}

/* 7x10 闪电加速标识 (仅在需要内部 FLASH 加速的超大游戏行末尾显示) */
static void DrawBoostIcon(int16_t x, int16_t y, uint8_t color)
{
	static const uint8_t kBolt[10] = {
		0x1E, /* ..####. */
		0x38, /* .###... */
		0x60, /* ##..... */
		0x7E, /* ######. */
		0x1C, /* ..###.. */
		0x1C, /* ..###.. */
		0x38, /* .###... */
		0x60, /* ##..... */
		0x40, /* #...... */
		0x00
	};
	uint8_t r, c;
	for (r = 0; r < 9; r++)
	{
		for (c = 0; c < 7; c++)
		{
			if (kBolt[r] & (uint8_t)(0x40U >> c))
			{
				OLED_DrawPixel((int16_t)(x + c), (int16_t)(y + r), color);
			}
		}
	}
}

static void ShowLoadError(uint8_t err)
{
	OLED_ClearBuf();
	OLED_DrawRect(0, 0, 128, 64, 1);
	OLED_FillRect(1, 1, 126, 10, 1);
	OLED_DrawString5x7(28, 2, "LOAD ERROR", 0);

	if (err == GAME_LOAD_ERR_NOFLASH)
	{
		OLED_DrawString5x7(16, 26, "W25QXX REMOVED!", 1);
	}
	else if (err == GAME_LOAD_ERR_CRC)
	{
		OLED_DrawString5x7(19, 26, "CRC CHECK FAIL", 1);
	}
	else if (err == GAME_LOAD_ERR_SIZE)
	{
		OLED_DrawString5x7(19, 26, "CODE TOO LARGE", 1);
	}
	else
	{
		OLED_DrawString5x7(19, 26, "INVALID HEADER", 1);
	}
	OLED_DrawString5x7(28, 46, "RETURNING...", 1);
	OLED_Update();
	Delay_ms(900);
}

/* ================= SWD -> W25Qxx 桥接烧录页面 ================= */
static void Render_Settings(void);

static void Render_SwdBridge(const char *stateText)
{
	SwdMailbox_t *mbox = (SwdMailbox_t *)SWD_MBOX_ADDR;
	uint32_t doneKB = mbox->doneBytes >> 10;
	uint32_t totKB = mbox->totalBytes >> 10;
	int16_t fillW = 0;
	int16_t cx;

	if (mbox->totalBytes > 0U)
	{
		fillW = (int16_t)((mbox->doneBytes * 100UL) / mbox->totalBytes);
		if (fillW > 100) fillW = 100;
	}

	OLED_ClearBuf();
	OLED_DrawRect(0, 0, 128, 64, 1);
	OLED_FillRect(1, 1, 126, 10, 1);
	OLED_DrawString5x7(14, 2, "SWD -> W25QXX", 0);

	OLED_DrawString5x7(10, 16, stateText, 1);

	OLED_DrawRect(12, 29, 104, 10, 1);
	if (fillW > 0)
	{
		OLED_FillRect(14, 31, fillW, 6, 1);
	}

	cx = DrawUInt5x7(12, 43, doneKB, 1);
	OLED_DrawChar5x7(cx, 43, '/', 1);
	cx = DrawUInt5x7((int16_t)(cx + 6), 43, totKB, 1);
	OLED_DrawString5x7(cx, 43, "KB", 1);

	OLED_DrawString5x7(12, 53, "B/SW: OFF & EXIT", 1);
	OLED_Update();
}

static void Enter_SwdBridge(void)
{
	SwdMailbox_t *mbox = (SwdMailbox_t *)SWD_MBOX_ADDR;
	uint32_t cap = W25Q64_GetCapacityBytes();

	if (cap == 0UL)
	{
		OLED_ClearBuf();
		OLED_DrawRect(0, 0, 128, 64, 1);
		OLED_FillRect(1, 1, 126, 10, 1);
		OLED_DrawString5x7(14, 2, "SWD -> W25QXX", 0);
		OLED_DrawString5x7(16, 28, "NO W25QXX FOUND!", 1);
		OLED_Update();
		Delay_ms(900);
		return;
	}

	mbox->cmd = SWD_CMD_IDLE;
	mbox->status = SWD_STATUS_IDLE;
	mbox->flashAddr = 0;
	mbox->dataLen = 0;
	mbox->totalBytes = 0;
	mbox->doneBytes = 0;
	mbox->flashCap = cap;
	mbox->magic = SWD_MAGIC_READY;

	SwitchToPage(APP_SWD_BRIDGE);
	Render_SwdBridge("READY (WAIT PC)");
}

static void Exit_SwdBridge(void)
{
	SwdMailbox_t *mbox = (SwdMailbox_t *)SWD_MBOX_ADDR;
	mbox->magic = 0UL;
	mbox->cmd = SWD_CMD_IDLE;
	GameLoader_Scan();
	SwitchToPage(APP_SETTINGS);
	Render_Settings();
}

static uint8_t SwdBridge_WriteChunk(uint32_t addr, uint32_t len, uint32_t cap)
{
	uint32_t secStart;
	uint32_t secEnd;
	uint32_t sec;
	uint8_t verifyBuf[64];
	const uint8_t *src = (const uint8_t *)SWD_DATA_ADDR;
	uint32_t off;
	uint32_t chunk;
	uint32_t i;

	/* 保护第 0 扇区 (0x000000~0x000FFF 系统设置区)，禁止 SWD 写入覆盖 */
	if (addr < GAME_STORE_BASE || len == 0U || len > SWD_DATA_MAX_LEN || (addr + len) > cap)
	{
		return 0;
	}
	/* 强制 4KB 扇区起始对齐，防止异常地址误擦除相邻数据 */
	if ((addr & (W25Q64_SECTOR_SIZE - 1U)) != 0U)
	{
		return 0;
	}

	secStart = addr;
	secEnd = (addr + len - 1U) & ~((uint32_t)(W25Q64_SECTOR_SIZE - 1U));
	for (sec = secStart; sec <= secEnd; sec += W25Q64_SECTOR_SIZE)
	{
		if (!W25Q64_SectorErase4K(sec))
		{
			return 0;
		}
	}

	if (!W25Q64_WriteBuffer(addr, src, len))
	{
		return 0;
	}

	/* 写入后逐段回读校验，确保 W25Qxx 数据 100% 落盘无误 */
	off = 0U;
	while (off < len)
	{
		chunk = ((len - off) > sizeof(verifyBuf)) ? sizeof(verifyBuf) : (len - off);
		if (!W25Q64_ReadData(addr + off, verifyBuf, chunk))
		{
			return 0;
		}
		for (i = 0U; i < chunk; i++)
		{
			if (verifyBuf[i] != src[off + i])
			{
				return 0;
			}
		}
		off += chunk;
	}

	return 1;
}

static uint8_t SwdBridge_EraseRange(uint32_t addr, uint32_t len, uint32_t cap)
{
	uint32_t secStart;
	uint32_t secEnd;
	uint32_t sec;

	/* 保护第 0 扇区 (0x000000~0x000FFF 系统设置区)，禁止 SWD 擦除 */
	if (addr < GAME_STORE_BASE || len == 0U || (addr + len) > cap || (addr & (W25Q64_SECTOR_SIZE - 1U)) != 0U)
	{
		return 0;
	}
	secStart = addr;
	secEnd = (addr + len - 1U) & ~((uint32_t)(W25Q64_SECTOR_SIZE - 1U));
	for (sec = secStart; sec <= secEnd; sec += W25Q64_SECTOR_SIZE)
	{
		if (!W25Q64_SectorErase4K(sec))
		{
			return 0;
		}
	}
	return 1;
}

static uint32_t SwdBridge_ScanToBuf(void)
{
	uint8_t *dst = (uint8_t *)SWD_DATA_ADDR;
	uint32_t *hdr32 = (uint32_t *)SWD_DATA_ADDR;
	uint8_t count;
	uint8_t i, k;
	uint32_t pos = 16U;

	count = GameLoader_Scan();
	hdr32[0] = GameLoader_GetFlashID();
	hdr32[1] = W25Q64_GetCapacityBytes();
	hdr32[2] = GameLoader_GetUsedKB() << 10;
	hdr32[3] = (uint32_t)count;

	for (i = 0; i < count; i++)
	{
		GamePkgHeader_t pkg;
		uint16_t sec = GameLoader_GetSectorIndex(i);
		uint32_t end1, end2, totalEnd, usedSec;
		uint8_t *ent = &dst[pos];

		if (!W25Q64_ReadData(((uint32_t)sec) * GAME_UNIT_SIZE, (uint8_t *)&pkg, sizeof(GamePkgHeader_t)))
		{
			break;
		}
		end1 = pkg.code_offset + pkg.code_size;
		end2 = pkg.asset_offset + pkg.asset_size;
		totalEnd = (end2 > end1) ? end2 : end1;
		usedSec = (totalEnd + GAME_UNIT_SIZE - 1U) / GAME_UNIT_SIZE;
		if (usedSec == 0U) usedSec = 1U;

		ent[0] = (uint8_t)(sec & 0xFFU);
		ent[1] = (uint8_t)((sec >> 8) & 0xFFU);
		ent[2] = (uint8_t)(usedSec & 0xFFU);
		ent[3] = (uint8_t)((usedSec >> 8) & 0xFFU);
		ent[4] = (uint8_t)(pkg.flags & 0xFFU);
		ent[5] = (uint8_t)((pkg.flags >> 8) & 0xFFU);
		ent[6] = 0;
		ent[7] = 0;
		ent[8]  = (uint8_t)(pkg.code_size & 0xFFU);
		ent[9]  = (uint8_t)((pkg.code_size >> 8) & 0xFFU);
		ent[10] = (uint8_t)((pkg.code_size >> 16) & 0xFFU);
		ent[11] = (uint8_t)((pkg.code_size >> 24) & 0xFFU);
		ent[12] = (uint8_t)(pkg.code_crc32 & 0xFFU);
		ent[13] = (uint8_t)((pkg.code_crc32 >> 8) & 0xFFU);
		ent[14] = (uint8_t)((pkg.code_crc32 >> 16) & 0xFFU);
		ent[15] = (uint8_t)((pkg.code_crc32 >> 24) & 0xFFU);
		for (k = 0; k < 16; k++) ent[16 + k] = (uint8_t)pkg.name_ascii[k];
		pos += 32U;
	}
	return pos;
}

/* ================= W25Qxx 存储详情页面 ================= */
static void Render_StorageInfo(void)
{
	uint32_t totalKB;
	uint32_t usedKB;
	uint32_t freeKB;
	int16_t fillW;
	int16_t cx;

	OLED_ClearBuf();
	OLED_DrawRect(0, 0, 128, 64, 1);
	OLED_FillRect(1, 1, 126, 10, 1);
	OLED_DrawString5x7(16, 2, "W25QXX STORAGE", 0);

	if (!GameLoader_IsFlashOk())
	{
		OLED_DrawString5x7(16, 22, "W25QXX NOT FOUND", 1);
		OLED_DrawString5x7(22, 35, "SPI1: PA4-PA7", 1);
		OLED_DrawString5x7(28, 50, "B/SW: BACK", 1);
		OLED_Update();
		return;
	}

	totalKB = GameLoader_GetFlashSizeKB();
	usedKB = GameLoader_GetUsedKB();
	freeKB = GameLoader_GetFreeKB();

	/* 行 1: ID + 已装游戏数 */
	OLED_DrawString5x7(6, 15, "ID:0x", 1);
	DrawHex24(36, 15, GameLoader_GetFlashID(), 1);
	OLED_DrawString5x7(80, 15, "APP:", 1);
	(void)DrawUInt5x7(104, 15, GameLoader_GetCount(), 1);

	/* 行 2: 已用 / 总容量 (KB) */
	OLED_DrawString5x7(6, 26, "USE:", 1);
	cx = DrawUInt5x7(30, 26, usedKB, 1);
	OLED_DrawChar5x7(cx, 26, '/', 1);
	cx = DrawUInt5x7((int16_t)(cx + 6), 26, totalKB, 1);
	OLED_DrawString5x7(cx, 26, "KB", 1);

	/* 行 3: 剩余可用 (KB) */
	OLED_DrawString5x7(6, 37, "FREE:", 1);
	cx = DrawUInt5x7(36, 37, freeKB, 1);
	OLED_DrawString5x7(cx, 37, "KB", 1);

	/* 底部容量进度条 */
	OLED_DrawRect(6, 49, 116, 9, 1);
	if (totalKB > 0U && usedKB > 0U)
	{
		fillW = (int16_t)((usedKB * 112UL) / totalKB);
		if (fillW < 2) fillW = 2;
		if (fillW > 112) fillW = 112;
		OLED_FillRect(8, 51, fillW, 5, 1);
	}

	OLED_Update();
}

/* ================= 设置页面 ================= */
static void Render_Settings(void)
{
	uint8_t row, idx, textColor;
	int16_t y;

	if (SettingsIdx < SettingsTop)
	{
		SettingsTop = SettingsIdx;
	}
	else if (SettingsIdx >= SettingsTop + SETTINGS_VIS_ROWS)
	{
		SettingsTop = (uint8_t)(SettingsIdx - SETTINGS_VIS_ROWS + 1);
	}

	OLED_ClearBuf();
	OLED_DrawRect(0, 0, 128, 64, 1);

	OLED_FillRect(1, 1, 126, 10, 1);
	OLED_DrawString5x7(38, 2, "SETTINGS", 0);

	for (row = 0; row < SETTINGS_VIS_ROWS; row++)
	{
		idx = (uint8_t)(SettingsTop + row);
		if (idx >= SETTINGS_COUNT) break;
		y = 14 + (int16_t)row * 12;
		if (SettingsIdx == idx)
		{
			OLED_FillRect(4, y, 120, 11, 1);
			textColor = 0;
		}
		else
		{
			textColor = 1;
		}

		if (idx == 0)
		{
			OLED_DrawString5x7(8, y + 2, "STORAGE:", textColor);
			if (GameLoader_IsFlashOk())
			{
				uint32_t sizeKB = GameLoader_GetFlashSizeKB();
				int16_t cx;
				if (sizeKB >= 1024U)
				{
					cx = DrawUInt5x7(58, y + 2, sizeKB >> 10, textColor);
					OLED_DrawString5x7(cx, y + 2, "MB >", textColor);
				}
				else
				{
					cx = DrawUInt5x7(58, y + 2, sizeKB, textColor);
					OLED_DrawString5x7(cx, y + 2, "K >", textColor);
				}
			}
			else
			{
				OLED_DrawString5x7(58, y + 2, "NONE >", textColor);
			}
		}
		else if (idx == 1)
		{
			OLED_DrawString5x7(8, y + 2, "SAVER:", textColor);
			OLED_DrawString5x7(50, y + 2, kSaverLabels[SaverMode], textColor);
		}
		else if (idx == 2)
		{
			OLED_DrawString5x7(8, y + 2, Rotate180 ? "ROTATE 180:ON" : "ROTATE 180:OFF", textColor);
		}
		else if (idx == 3)
		{
			OLED_DrawString5x7(8, y + 2, "SWD->W25Q:OFF", textColor);
		}
		else
		{
			OLED_DrawString5x7(8, y + 2, "< BACK TO HOME", textColor);
		}
	}

	OLED_Update();
}

/* ================= 非易失系统设置存储 (外部 W25Qxx 第 0 扇区 0x000000~0x000FFF, 4KB 磨损均衡追加写) =================
 * 注: 永不写入 STM32 内部 Flash；若 W25Qxx 掉线/未接入，则不保存并自动使用默认配置。
 */
#define W25Q_CFG_BASE_ADDR	0x000000UL
#define W25Q_CFG_SECTOR_SZ	4096U			/* 第 0 扇区 4KB 专用于系统设置 (游戏从 0x001000 起存放) */
#define W25Q_CFG_MAGIC_MASK	0xFFFFFF00UL
#define W25Q_CFG_MAGIC_V2	0x53434700UL	/* "SCG": bit0..1=SaverMode, bit2=Rotate180 */

static void Settings_LoadAll(void)
{
	uint8_t buf[64];
	uint32_t off;
	uint8_t k;

	SaverMode = 0U;		/* 默认 5S */
	Rotate180 = 1U;		/* 默认 180 度旋转 */

	if (!W25Q64_IsPresent())
	{
		return;
	}

	for (off = 0U; off < W25Q_CFG_SECTOR_SZ; off += sizeof(buf))
	{
		if (!W25Q64_ReadData(W25Q_CFG_BASE_ADDR + off, buf, sizeof(buf)))
		{
			return;
		}
		for (k = 0U; k < sizeof(buf); k += 4U)
		{
			uint32_t v = ((uint32_t)buf[k]) |
						 ((uint32_t)buf[k + 1U] << 8) |
						 ((uint32_t)buf[k + 2U] << 16) |
						 ((uint32_t)buf[k + 3U] << 24);
			if (v == 0xFFFFFFFFUL)
			{
				return;
			}
			if ((v & W25Q_CFG_MAGIC_MASK) == W25Q_CFG_MAGIC_V2)
			{
				SaverMode = (uint8_t)(v & 0x03U);
				Rotate180 = (uint8_t)((v >> 2) & 0x01U);
			}
		}
	}
}

static void Settings_SaveAll(void)
{
	uint8_t buf[64];
	uint8_t rec[4];
	uint32_t off;
	uint32_t freeOff = W25Q_CFG_SECTOR_SZ;
	uint8_t k;
	uint32_t wordVal;

	if (!W25Q64_IsPresent())
	{
		return;
	}

	for (off = 0U; off < W25Q_CFG_SECTOR_SZ && freeOff == W25Q_CFG_SECTOR_SZ; off += sizeof(buf))
	{
		if (!W25Q64_ReadData(W25Q_CFG_BASE_ADDR + off, buf, sizeof(buf)))
		{
			return;
		}
		for (k = 0U; k < sizeof(buf); k += 4U)
		{
			if (buf[k] == 0xFFU && buf[k + 1U] == 0xFFU &&
				buf[k + 2U] == 0xFFU && buf[k + 3U] == 0xFFU)
			{
				freeOff = off + (uint32_t)k;
				break;
			}
		}
	}

	if (freeOff >= W25Q_CFG_SECTOR_SZ)
	{
		if (!W25Q64_SectorErase4K(W25Q_CFG_BASE_ADDR))
		{
			return;
		}
		freeOff = 0U;
	}

	wordVal = W25Q_CFG_MAGIC_V2 | ((uint32_t)(SaverMode & 0x03U)) | (((uint32_t)(Rotate180 ? 1U : 0U)) << 2);
	rec[0] = (uint8_t)(wordVal & 0xFFU);
	rec[1] = (uint8_t)((wordVal >> 8) & 0xFFU);
	rec[2] = (uint8_t)((wordVal >> 16) & 0xFFU);
	rec[3] = (uint8_t)((wordVal >> 24) & 0xFFU);
	(void)W25Q64_PageProgram(W25Q_CFG_BASE_ADDR + freeOff, rec, 4U);
}

void GameMenu_Init(void)
{
	SwdMailbox_t *mbox = (SwdMailbox_t *)SWD_MBOX_ADDR;

	Timer2_Init();
	/* 每次上电强制关闭 SWD->W25Q 桥接模式 */
	mbox->magic = 0UL;
	mbox->cmd = SWD_CMD_IDLE;

	HomeIdx = 0;
	SelectedIdx = 0;
	ScrollTop = 0;
	SettingsIdx = 0;
	SettingsTop = 0;
	Settings_LoadAll();
	OLED_SetRotate180(Rotate180);
	SaverReturnApp = APP_HOME;
	PrevMenuKey = 0;
	MenuWaitRelease = 0;
	LastEncCount = Encoder_GetCount();
	(void)Encoder_CheckButtonClick();
	IdleStartCnt = TIM2->CNT;
	ExitHold_Reset();
	if (SaverMode == 3U)
	{
		CurrentApp = APP_HOME;
		Render_Home();
	}
	else
	{
		Screensaver_Init();
		CurrentApp = APP_SCREENSAVER;
	}
}

void GameMenu_Loop(void)
{
	uint16_t keyMask;
	uint8_t key;
	int32_t encCount;
	int32_t encDelta;
	int32_t nextIdx;
	uint8_t encClick;
	uint8_t loadErr;
	uint8_t count;

	if (CurrentApp == APP_SCREENSAVER)
	{
		if (Screensaver_Loop())
		{
			SwitchToPage(SaverReturnApp);
			if (SaverReturnApp == APP_GAME_LIST) Render_GameList();
			else if (SaverReturnApp == APP_SETTINGS) Render_Settings();
			else if (SaverReturnApp == APP_STORAGE) Render_StorageInfo();
			else Render_Home();
		}
		return;
	}

	/* ================= SWD -> W25Qxx 桥接烧录模式（不触发屏保） ================= */
	if (CurrentApp == APP_SWD_BRIDGE)
	{
		SwdMailbox_t *mbox = (SwdMailbox_t *)SWD_MBOX_ADDR;
		uint32_t cmd;

		keyMask = ADKey_GetADC();
		key = ADKey_ParseKey(keyMask);
		encClick = Encoder_CheckButtonClick();

		if (MenuWaitRelease)
		{
			if (keyMask == KEY_NONE && !Encoder_IsButtonPressed())
			{
				MenuWaitRelease = 0;
				PrevMenuKey = 0;
			}
			Delay_ms(10);
			return;
		}

		if (encClick || (key != PrevMenuKey && key == 6))
		{
			WaitInputRelease();
			Exit_SwdBridge();
			return;
		}
		PrevMenuKey = key;

		cmd = mbox->cmd;
		if (cmd == SWD_CMD_WRITE)
		{
			mbox->status = SWD_STATUS_BUSY;
			if (SwdBridge_WriteChunk(mbox->flashAddr, mbox->dataLen, mbox->flashCap))
			{
				mbox->doneBytes += mbox->dataLen;
				mbox->status = SWD_STATUS_OK;
				mbox->cmd = SWD_CMD_IDLE;
				Render_SwdBridge("WRITING W25QXX..");
			}
			else
			{
				mbox->status = SWD_STATUS_ERR;
				mbox->cmd = SWD_CMD_IDLE;
				Render_SwdBridge("WRITE ERROR!");
			}
		}
		else if (cmd == SWD_CMD_CLEAR_ALL)
		{
			mbox->status = SWD_STATUS_BUSY;
			Render_SwdBridge("CLEARING OLD...");
			if (GameLoader_ClearAll())
			{
				mbox->doneBytes = 0;
				mbox->status = SWD_STATUS_OK;
				mbox->cmd = SWD_CMD_IDLE;
				Render_SwdBridge("READY (CLEARED)");
			}
			else
			{
				mbox->status = SWD_STATUS_ERR;
				mbox->cmd = SWD_CMD_IDLE;
				Render_SwdBridge("CLEAR ERROR!");
			}
		}
		else if (cmd == SWD_CMD_SCAN_LIST)
		{
			mbox->status = SWD_STATUS_BUSY;
			Render_SwdBridge("SCANNING CHIP...");
			mbox->dataLen = SwdBridge_ScanToBuf();
			mbox->status = SWD_STATUS_OK;
			mbox->cmd = SWD_CMD_IDLE;
			Render_SwdBridge("READY (SCANNED)");
		}
		else if (cmd == SWD_CMD_ERASE_RANGE)
		{
			mbox->status = SWD_STATUS_BUSY;
			Render_SwdBridge("DELETING GAME...");
			if (SwdBridge_EraseRange(mbox->flashAddr, mbox->dataLen, mbox->flashCap))
			{
				GameLoader_Scan();
				mbox->status = SWD_STATUS_OK;
				mbox->cmd = SWD_CMD_IDLE;
				Render_SwdBridge("READY (DELETED)");
			}
			else
			{
				mbox->status = SWD_STATUS_ERR;
				mbox->cmd = SWD_CMD_IDLE;
				Render_SwdBridge("ERASE ERROR!");
			}
		}
		else if (cmd == SWD_CMD_FINISH)
		{
			mbox->status = SWD_STATUS_OK;
			mbox->cmd = SWD_CMD_IDLE;
			Render_SwdBridge("FLASH DONE! OK");
			Delay_ms(800);
			Exit_SwdBridge();
		}
		else
		{
			Delay_ms(5);
		}
		return;
	}

	keyMask = ADKey_GetADC();
	key = ADKey_ParseKey(keyMask);
	encCount = Encoder_GetCount();
	encDelta = encCount - LastEncCount;
	encClick = Encoder_CheckButtonClick();

	/* 刚切换页面或屏保唤醒时，等待未松开的按键释放，避免误触 */
	if (MenuWaitRelease)
	{
		IdleStartCnt = TIM2->CNT;
		LastEncCount = encCount;
		if (keyMask == KEY_NONE && !Encoder_IsButtonPressed())
		{
			MenuWaitRelease = 0;
			PrevMenuKey = 0;
		}
		if (CurrentApp == APP_HOME)           Render_Home();
		else if (CurrentApp == APP_GAME_LIST) Render_GameList();
		else if (CurrentApp == APP_STORAGE)   Render_StorageInfo();
		else                                  Render_Settings();
		Delay_ms(30);
		return;
	}

	/* 空闲超时检测（在主菜单/设置页/游戏列表均可触发自动屏保） */
	if (key != 0 || encDelta != 0 || encClick || Encoder_IsButtonPressed())
	{
		IdleStartCnt = TIM2->CNT;
	}
	else if (kSaverTimeouts[SaverMode] > 0U &&
			 (uint16_t)(TIM2->CNT - IdleStartCnt) >= kSaverTimeouts[SaverMode])
	{
		SaverReturnApp = CurrentApp;
		Screensaver_Init();
		CurrentApp = APP_SCREENSAVER;
		return;
	}

	/* ================= 一级主菜单逻辑 ================= */
	if (CurrentApp == APP_HOME)
	{
		if (encDelta != 0)
		{
			LastEncCount = encCount;
			if (encDelta > 0 && HomeIdx + 1 < HOME_ITEM_COUNT) HomeIdx++;
			else if (encDelta < 0 && HomeIdx > 0) HomeIdx--;
		}

		if (encClick || (key != PrevMenuKey && key == 5))
		{
			WaitInputRelease();
			if (HomeIdx == 0)
			{
				GameLoader_Scan();
				SelectedIdx = 0;
				ScrollTop = 0;
				SwitchToPage(APP_GAME_LIST);
				Render_GameList();
			}
			else
			{
				GameLoader_Scan();
				SettingsIdx = 0;
				SettingsTop = 0;
				SwitchToPage(APP_SETTINGS);
				Render_Settings();
			}
			return;
		}

		if (key != PrevMenuKey)
		{
			if (key == 1 && HomeIdx > 0) HomeIdx--;						/* 左键 */
			else if (key == 4 && HomeIdx + 1 < HOME_ITEM_COUNT) HomeIdx++;	/* 右键 */
			PrevMenuKey = key;
		}

		Render_Home();
		Delay_ms(30);
	}
	/* ================= 游戏列表逻辑 ================= */
	else if (CurrentApp == APP_GAME_LIST)
	{
		count = GameLoader_GetCount();

		/* 短按 B 键返回一级主菜单 */
		if (key != PrevMenuKey && key == 6)
		{
			WaitInputRelease();
			SwitchToPage(APP_HOME);
			Render_Home();
			return;
		}

		/* 无 Flash 或无游戏时，按编码器 SW 或 A 键也可返回主菜单 */
		if (!GameLoader_IsFlashOk() || count == 0)
		{
			if (encClick || (key != PrevMenuKey && key == 5))
			{
				WaitInputRelease();
				SwitchToPage(APP_HOME);
				Render_Home();
				return;
			}
			LastEncCount = encCount;
			PrevMenuKey = key;
			Render_GameList();
			Delay_ms(30);
			return;
		}

		/* 旋转编码器上下滚动游戏列表 */
		if (encDelta != 0)
		{
			LastEncCount = encCount;
			nextIdx = ((int32_t)SelectedIdx + encDelta) % (int32_t)count;
			if (nextIdx < 0)
			{
				nextIdx += (int32_t)count;
			}
			SelectedIdx = (uint8_t)nextIdx;
		}

		/* 点击进入选中的游戏（从 W25Q64 加载到 SRAM 执行） */
		if (encClick || (key != PrevMenuKey && key == 5))
		{
			WaitInputRelease();
			loadErr = GameLoader_Run(SelectedIdx);
			if (loadErr != GAME_LOAD_OK)
			{
				ShowLoadError(loadErr);
				GameLoader_Scan();
			}
			SwitchToPage(APP_GAME_LIST);
			Render_GameList();
			return;
		}

		if (key != PrevMenuKey)
		{
			if (key == 2)		/* 上移 */
			{
				SelectedIdx = (SelectedIdx == 0) ? (uint8_t)(count - 1) : (uint8_t)(SelectedIdx - 1);
			}
			else if (key == 3)	/* 下移 */
			{
				SelectedIdx = (uint8_t)((SelectedIdx + 1) % count);
			}
			PrevMenuKey = key;
		}

		Render_GameList();
		Delay_ms(30);
	}
	/* ================= 设置菜单逻辑 ================= */
	else if (CurrentApp == APP_SETTINGS)
	{
		if (encDelta != 0)
		{
			LastEncCount = encCount;
			nextIdx = ((int32_t)SettingsIdx + encDelta) % SETTINGS_COUNT;
			if (nextIdx < 0)
			{
				nextIdx += SETTINGS_COUNT;
			}
			SettingsIdx = (uint8_t)nextIdx;
		}

		if (key != PrevMenuKey && key == 6)
		{
			WaitInputRelease();
			SwitchToPage(APP_HOME);
			Render_Home();
			return;
		}

		if (encClick || (key != PrevMenuKey && key == 5))
		{
			WaitInputRelease();
			if (SettingsIdx == 0)
			{
				GameLoader_Scan();
				SwitchToPage(APP_STORAGE);
				Render_StorageInfo();
				return;
			}
			else if (SettingsIdx == 1)
			{
				SaverMode = (uint8_t)((SaverMode + 1) & 0x03U);
				Settings_SaveAll();
			}
			else if (SettingsIdx == 2)
			{
				Rotate180 = Rotate180 ? 0U : 1U;
				OLED_SetRotate180(Rotate180);
				Settings_SaveAll();
			}
			else if (SettingsIdx == 3)
			{
				Enter_SwdBridge();
				return;
			}
			else
			{
				SwitchToPage(APP_HOME);
				Render_Home();
				return;
			}
		}

		if (key != PrevMenuKey)
		{
			if (key == 2)
			{
				SettingsIdx = (SettingsIdx == 0) ? (SETTINGS_COUNT - 1) : (uint8_t)(SettingsIdx - 1);
			}
			else if (key == 3)
			{
				SettingsIdx = (uint8_t)((SettingsIdx + 1) % SETTINGS_COUNT);
			}
			PrevMenuKey = key;
		}

		Render_Settings();
		Delay_ms(30);
	}
	/* ================= W25Qxx 存储详情页逻辑 ================= */
	else if (CurrentApp == APP_STORAGE)
	{
		if (encClick || (key != PrevMenuKey && key == 6))
		{
			WaitInputRelease();
			SwitchToPage(APP_SETTINGS);
			Render_Settings();
			return;
		}
		if (key != PrevMenuKey && key == 5)
		{
			WaitInputRelease();
			GameLoader_Scan();
		}
		LastEncCount = encCount;
		PrevMenuKey = key;
		Render_StorageInfo();
		Delay_ms(30);
	}
}
