#include "GameLoader.h"
#include "W25Q64.h"
#include "OLED.h"
#include "ADKey.h"
#include "Encoder.h"
#include "Delay.h"
#include "GameMenu.h"

static uint8_t  s_flashOk = 0;
static uint32_t s_flashId = 0;
static uint32_t s_flashCapBytes = 0;
static uint32_t s_usedBytes = 0;
static uint8_t  s_gameCount = 0;
static uint16_t s_gameSector[GAME_MAX_LIST];	/* 4KB 扇区号 */
static uint8_t  s_gameBoostMask[(GAME_MAX_LIST + 7U) / 8U]; /* 位图: 1=需内部Flash加速 */

/* 12x12 中文字模：超 大 代 码 加 载 进 内 部 速（用于超大代码加载提示） */
static const uint16_t kBoostCN12[10][12] = {
	{ 0x008, 0x7C8, 0x49E, 0x488, 0x648, 0x03F, 0x7C8, 0x44A, 0x47A, 0x7CA, 0x00E, 0x7F9 }, /* 0: 超 */
	{ 0x020, 0x020, 0x020, 0x020, 0x7FF, 0x020, 0x050, 0x050, 0x088, 0x088, 0x104, 0x603 }, /* 1: 大 */
	{ 0x148, 0x248, 0x044, 0x744, 0x0F6, 0x045, 0x044, 0x044, 0x484, 0x504, 0x604, 0x404 }, /* 2: 代 */
	{ 0x3F0, 0x20F, 0x224, 0x224, 0x222, 0x7EE, 0x40B, 0x40A, 0x5FA, 0x40E, 0x40A, 0x300 }, /* 3: 码 */
	{ 0x004, 0x004, 0x784, 0x4BF, 0x4A4, 0x4A4, 0x4A4, 0x4A4, 0x4A4, 0x4A2, 0x7A2, 0x499 }, /* 4: 加 */
	{ 0x288, 0x4BE, 0x088, 0x7FF, 0x084, 0x2BF, 0x28A, 0x2BE, 0x108, 0x538, 0x68F, 0x448 }, /* 5: 载 */
	{ 0x122, 0x124, 0x3F0, 0x120, 0x127, 0x124, 0x7FC, 0x124, 0x124, 0x114, 0x00A, 0x7F1 }, /* 6: 进 */
	{ 0x020, 0x020, 0x3FE, 0x222, 0x222, 0x252, 0x292, 0x28A, 0x202, 0x202, 0x202, 0x382 }, /* 7: 内 */
	{ 0x008, 0x7BE, 0x480, 0x4A2, 0x294, 0x2FF, 0x480, 0x4BE, 0x4A2, 0x3A2, 0x0BE, 0x0A2 }, /* 8: 部 */
	{ 0x041, 0x7FA, 0x040, 0x3F8, 0x24B, 0x24A, 0x3FA, 0x0E2, 0x152, 0x24A, 0x042, 0x7FD }  /* 9: 速 */
};

static const OS_API_t g_OsApi = {
	OS_API_VERSION,

	OLED_ClearBuf,
	OLED_Update,
	OLED_DrawPixel,
	OLED_DrawVLine,
	OLED_DrawVLinePattern,
	OLED_DrawHLine,
	OLED_DrawRect,
	OLED_FillRect,
	OLED_DrawChar5x7,
	OLED_DrawString5x7,
	OLED_DrawNum5x7,

	Key_GetMask,
	Key_IsPressed,
	ADKey_GetADC,
	ADKey_ParseKey,
	ADKey_GetNum,

	Encoder_GetCount,
	Encoder_IsButtonPressed,
	Encoder_CheckButtonClick,

	Delay_us,
	Delay_ms,
	Delay_s,

	ExitHold_Reset,
	ExitHold_Update,
	ExitHold_DrawBar,

	W25Q64_ReadData
};

static void DrawBoostCN12(int16_t x, int16_t y, uint8_t idx)
{
	uint8_t r, c;
	uint16_t bits;

	for (r = 0; r < 12; r++)
	{
		bits = kBoostCN12[idx][r];
		for (c = 0; c < 12; c++)
		{
			if ((bits >> c) & 1U)
			{
				OLED_DrawPixel((int16_t)(x + c), (int16_t)(y + r), 1);
			}
		}
	}
}

/* 超大代码（16KB~48KB）加载前展示 1 秒提示：超大代码 / 加载进内部FLASH加速 */
static void ShowLargeCodeSplash(void)
{
	OLED_ClearBuf();
	OLED_DrawRect(0, 0, 128, 64, 1);

	/* 第一行：超 大 代 码 */
	DrawBoostCN12(38, 12, 0);
	DrawBoostCN12(51, 12, 1);
	DrawBoostCN12(64, 12, 2);
	DrawBoostCN12(77, 12, 3);

	/* 第二行：加 载 进 内 部 FLASH 加 速 */
	DrawBoostCN12(12, 32, 4);
	DrawBoostCN12(25, 32, 5);
	DrawBoostCN12(38, 32, 6);
	DrawBoostCN12(51, 32, 7);
	DrawBoostCN12(64, 32, 8);
	OLED_DrawString5x7(78, 35, "FLASH", 1);

	/* 第三行：72MHz BOOST */
	OLED_DrawString5x7(28, 50, "72MHz BOOST...", 1);
	OLED_Update();
	Delay_ms(1000);
}

static uint32_t CRC32_Update(uint32_t crc, const uint8_t *data, uint32_t len)
{
	uint32_t i;
	uint8_t bit;

	for (i = 0; i < len; i++)
	{
		crc ^= (uint32_t)data[i];
		for (bit = 0; bit < 8; bit++)
		{
			if (crc & 1UL)
			{
				crc = (crc >> 1) ^ 0xEDB88320UL;
			}
			else
			{
				crc >>= 1;
			}
		}
	}
	return crc;
}

static uint32_t ReadU32LE(const uint8_t *p)
{
	return ((uint32_t)p[0]) |
		   ((uint32_t)p[1] << 8) |
		   ((uint32_t)p[2] << 16) |
		   ((uint32_t)p[3] << 24);
}

static uint16_t ReadU16LE(const uint8_t *p)
{
	return (uint16_t)(((uint16_t)p[0]) | ((uint16_t)p[1] << 8));
}

static uint32_t SectorToAddr(uint16_t sector)
{
	return ((uint32_t)sector) * GAME_UNIT_SIZE;
}

static uint16_t CalcPkgSectors(uint32_t codeOffset, uint32_t codeSize,
							   uint32_t assetOffset, uint32_t assetSize)
{
	uint32_t end1 = codeOffset + codeSize;
	uint32_t end2 = assetOffset + assetSize;
	uint32_t totalEnd = (end2 > end1) ? end2 : end1;
	uint32_t sectors = (totalEnd + GAME_UNIT_SIZE - 1U) / GAME_UNIT_SIZE;
	if (sectors == 0U) sectors = 1U;
	if (sectors > 4096U) sectors = 4096U;
	return (uint16_t)sectors;
}

/* 将 W25Qxx 中的超大代码 (16~48KB) 写入闲置内部 Flash 缓存槽 0x08004000~0x0800FFFF */
static uint8_t ProgramInternalFlashSlot(uint32_t w25qAddr, uint32_t codeSize)
{
	uint8_t pageBuf[256];
	uint32_t dstAddr;
	uint32_t endAddr;
	uint32_t off;
	uint32_t chunk;
	uint32_t i;
	uint32_t wordVal;
	FLASH_Status st;

	if (codeSize == 0U || codeSize > GAME_FLASH_SIZE)
	{
		return 0;
	}

	/* 严格限定擦写范围在 0x08004000 ~ 0x0800FFFF，绝不触碰 0x08000000~0x08003FFF 的 OS 内核 */
	dstAddr = GAME_FLASH_BASE;
	endAddr = GAME_FLASH_BASE + codeSize;

	FLASH_Unlock();
	FLASH_ClearFlag(FLASH_FLAG_EOP | FLASH_FLAG_PGERR | FLASH_FLAG_WRPRTERR);

	for (off = dstAddr; off < endAddr; off += GAME_FLASH_PAGE)
	{
		st = FLASH_ErasePage(off);
		if (st != FLASH_COMPLETE)
		{
			FLASH_Lock();
			return 0;
		}
	}

	off = 0U;
	while (off < codeSize)
	{
		chunk = ((codeSize - off) > sizeof(pageBuf)) ? sizeof(pageBuf) : (codeSize - off);
		if (!W25Q64_ReadData(w25qAddr + off, pageBuf, chunk))
		{
			FLASH_Lock();
			return 0;
		}
		for (i = 0U; i < chunk; i += 4U)
		{
			wordVal = 0xFFFFFFFFUL;
			if ((i + 0U) < chunk) wordVal = (wordVal & 0xFFFFFF00UL) | ((uint32_t)pageBuf[i + 0U]);
			if ((i + 1U) < chunk) wordVal = (wordVal & 0xFFFF00FFUL) | ((uint32_t)pageBuf[i + 1U] << 8);
			if ((i + 2U) < chunk) wordVal = (wordVal & 0xFF00FFFFUL) | ((uint32_t)pageBuf[i + 2U] << 16);
			if ((i + 3U) < chunk) wordVal = (wordVal & 0x00FFFFFFUL) | ((uint32_t)pageBuf[i + 3U] << 24);

			st = FLASH_ProgramWord(dstAddr + off + i, wordVal);
			if (st != FLASH_COMPLETE)
			{
				FLASH_Lock();
				return 0;
			}
		}
		off += chunk;
	}

	FLASH_Lock();
	return 1;
}

void GameLoader_Init(void)
{
	W25Q64_Init();
	GameLoader_Scan();
}

/* 自适应所有 W25Qxx 容量：按 4KB 扇区从 GAME_STORE_BASE 扫描至芯片实际容量 */
uint8_t GameLoader_Scan(void)
{
	uint32_t totalSectors;
	uint32_t sec;
	uint8_t hdrPrefix[28];
	uint32_t magic;
	uint16_t ver;
	uint16_t flags;
	uint32_t codeOffset;
	uint32_t codeSize;
	uint32_t assetOffset;
	uint32_t assetSize;
	uint16_t usedSectors;
	uint8_t i;

	s_gameCount = 0;
	s_usedBytes = 0;
	for (i = 0; i < sizeof(s_gameBoostMask); i++)
	{
		s_gameBoostMask[i] = 0U;
	}
	s_flashId = W25Q64_ReadJEDECID();
	s_flashCapBytes = W25Q64_GetCapacityBytes();
	s_flashOk = (s_flashCapBytes >= (GAME_STORE_BASE + GAME_UNIT_SIZE)) ? 1U : 0U;

	if (!s_flashOk)
	{
		return 0;
	}

	s_usedBytes = GAME_STORE_BASE;
	totalSectors = s_flashCapBytes / GAME_UNIT_SIZE;
	sec = GAME_STORE_BASE / GAME_UNIT_SIZE;

	while (sec < totalSectors && s_gameCount < GAME_MAX_LIST)
	{
		if (!W25Q64_ReadData(SectorToAddr((uint16_t)sec), hdrPrefix, sizeof(hdrPrefix)))
		{
			s_flashOk = 0;
			s_flashCapBytes = 0;
			s_usedBytes = 0;
			s_gameCount = 0;
			return 0;
		}

		magic       = ReadU32LE(&hdrPrefix[0]);
		ver         = ReadU16LE(&hdrPrefix[4]);
		flags       = ReadU16LE(&hdrPrefix[6]);
		codeOffset  = ReadU32LE(&hdrPrefix[8]);
		codeSize    = ReadU32LE(&hdrPrefix[12]);
		assetOffset = ReadU32LE(&hdrPrefix[20]);
		assetSize   = ReadU32LE(&hdrPrefix[24]);

		if (magic == GAME_PKG_MAGIC &&
			ver == GAME_PKG_VERSION &&
			codeOffset >= sizeof(GamePkgHeader_t) &&
			codeSize > 0U &&
			(((flags & GAME_FLAG_FLASH_SLOT) == 0U && codeSize <= GAME_RAM_SIZE) ||
			 ((flags & GAME_FLAG_FLASH_SLOT) != 0U && codeSize <= GAME_FLASH_SIZE)))
		{
			if ((flags & GAME_FLAG_FLASH_SLOT) != 0U)
			{
				s_gameBoostMask[s_gameCount >> 3] |= (uint8_t)(1U << (s_gameCount & 7U));
			}
			s_gameSector[s_gameCount++] = (uint16_t)sec;
			usedSectors = CalcPkgSectors(codeOffset, codeSize, assetOffset, assetSize);
			s_usedBytes += ((uint32_t)usedSectors) * GAME_UNIT_SIZE;
			sec += usedSectors;
		}
		else
		{
			sec++;
		}
	}

	return s_gameCount;
}

uint8_t GameLoader_IsFlashOk(void)
{
	return s_flashOk;
}

uint32_t GameLoader_GetFlashID(void)
{
	return s_flashId;
}

uint32_t GameLoader_GetFlashSizeKB(void)
{
	return s_flashCapBytes >> 10;
}

uint32_t GameLoader_GetUsedKB(void)
{
	return s_usedBytes >> 10;
}

uint32_t GameLoader_GetFreeKB(void)
{
	if (!s_flashOk || s_usedBytes >= s_flashCapBytes)
	{
		return 0UL;
	}
	return (s_flashCapBytes - s_usedBytes) >> 10;
}

uint8_t GameLoader_GetCount(void)
{
	return s_gameCount;
}

uint16_t GameLoader_GetSectorIndex(uint8_t gameIdx)
{
	if (gameIdx >= s_gameCount)
	{
		return 0xFFFFU;
	}
	return s_gameSector[gameIdx];
}

uint8_t GameLoader_IsFlashBoost(uint8_t gameIdx)
{
	if (gameIdx >= s_gameCount)
	{
		return 0U;
	}
	return (s_gameBoostMask[gameIdx >> 3] & (uint8_t)(1U << (gameIdx & 7U))) ? 1U : 0U;
}

void GameLoader_DrawTitle(uint8_t gameIdx, int16_t x, int16_t y, uint8_t color)
{
	GamePkgHeader_t hdr;
	uint8_t row, col;
	uint8_t byteVal;
	uint32_t addr;

	if (!s_flashOk || gameIdx >= s_gameCount)
	{
		return;
	}

	addr = SectorToAddr(s_gameSector[gameIdx]);
	if (!W25Q64_ReadData(addr, (uint8_t *)&hdr, sizeof(GamePkgHeader_t)))
	{
		return;
	}

	if (hdr.magic != GAME_PKG_MAGIC)
	{
		return;
	}

	if (hdr.title_w > 0 && hdr.title_h > 0 &&
		hdr.title_w <= GAME_TITLE_MAX_W && hdr.title_h <= GAME_TITLE_MAX_H)
	{
		for (row = 0; row < hdr.title_h; row++)
		{
			for (col = 0; col < hdr.title_w; col++)
			{
				byteVal = hdr.title_bmp[(uint16_t)row * GAME_TITLE_STRIDE + (col >> 3)];
				if ((byteVal >> (col & 7U)) & 1U)
				{
					OLED_DrawPixel((int16_t)(x + col), (int16_t)(y + row), color);
				}
			}
		}
	}
	else
	{
		hdr.name_ascii[15] = '\0';
		OLED_DrawString5x7(x, (int16_t)(y + 3), hdr.name_ascii, color);
	}
}

uint8_t GameLoader_Run(uint8_t gameIdx)
{
	uint8_t hdrBuf[28];
	uint8_t rwBuf[8];
	uint32_t magic;
	uint16_t version;
	uint16_t flags;
	uint32_t codeOffset;
	uint32_t codeSize;
	uint32_t codeCrc;
	uint32_t rwOffset;
	uint32_t rwSize;
	uint32_t pkgAddr;
	uint32_t i;
	uint8_t *ramPtr;
	GameEntry_t entry;

	if (!W25Q64_IsPresent())
	{
		s_flashOk = 0;
		s_flashCapBytes = 0;
		s_gameCount = 0;
		return GAME_LOAD_ERR_NOFLASH;
	}

	if (gameIdx >= s_gameCount)
	{
		return GAME_LOAD_ERR_HEADER;
	}

	pkgAddr = SectorToAddr(s_gameSector[gameIdx]);
	if (!W25Q64_ReadData(pkgAddr, hdrBuf, sizeof(hdrBuf)))
	{
		return GAME_LOAD_ERR_NOFLASH;
	}

	magic      = ReadU32LE(&hdrBuf[0]);
	version    = ReadU16LE(&hdrBuf[4]);
	flags      = ReadU16LE(&hdrBuf[6]);
	codeOffset = ReadU32LE(&hdrBuf[8]);
	codeSize   = ReadU32LE(&hdrBuf[12]);
	codeCrc    = ReadU32LE(&hdrBuf[16]);

	if (magic != GAME_PKG_MAGIC ||
		version != GAME_PKG_VERSION ||
		codeOffset < sizeof(GamePkgHeader_t))
	{
		return GAME_LOAD_ERR_HEADER;
	}

	/* ================= 模式 2：超大代码 (16KB~48KB) 内部 Flash 加速槽 72MHz 满速运行 ================= */
	if ((flags & GAME_FLAG_FLASH_SLOT) != 0U)
	{
		if (codeSize == 0U || codeSize > GAME_FLASH_SIZE)
		{
			return GAME_LOAD_ERR_SIZE;
		}

		if (!W25Q64_ReadData(pkgAddr + 192U, rwBuf, sizeof(rwBuf)))
		{
			return GAME_LOAD_ERR_NOFLASH;
		}
		rwOffset = ReadU32LE(&rwBuf[0]);
		rwSize   = ReadU32LE(&rwBuf[4]);
		if (rwSize > GAME_RAM_SIZE)
		{
			return GAME_LOAD_ERR_SIZE;
		}

		/* 先展示 1 秒提示：超大代码，加载进内部 Flash 加速 */
		ShowLargeCodeSplash();

		/* 若内部 Flash 槽已缓存同一款游戏（CRC32 一致），直接跳过擦写零损耗！ */
		if ((~CRC32_Update(0xFFFFFFFFUL, (const uint8_t *)GAME_FLASH_BASE, codeSize)) != codeCrc)
		{
			if (!ProgramInternalFlashSlot(pkgAddr + codeOffset, codeSize))
			{
				return GAME_LOAD_ERR_NOFLASH;
			}
			if ((~CRC32_Update(0xFFFFFFFFUL, (const uint8_t *)GAME_FLASH_BASE, codeSize)) != codeCrc)
			{
				return GAME_LOAD_ERR_CRC;
			}
		}

		/* 全部 16KB SRAM 留给超大游戏做变量区 */
		ramPtr = (uint8_t *)GAME_RAM_BASE;
		for (i = 0; i < GAME_RAM_SIZE; i++)
		{
			ramPtr[i] = 0;
		}
		if (rwSize > 0U)
		{
			if (!W25Q64_ReadData(pkgAddr + rwOffset, ramPtr, rwSize))
			{
				return GAME_LOAD_ERR_NOFLASH;
			}
		}

		ExitHold_Reset();
		entry = (GameEntry_t)(GAME_FLASH_BASE | 1U);
		entry(&g_OsApi, pkgAddr);
		return GAME_LOAD_OK;
	}

	/* ================= 模式 1：常规游戏 (<=16KB) 直接加载进 SRAM 72MHz 满速运行（零内部 Flash 擦写） ================= */
	if (codeSize == 0U || codeSize > GAME_RAM_SIZE)
	{
		return GAME_LOAD_ERR_SIZE;
	}

	ramPtr = (uint8_t *)GAME_RAM_BASE;
	for (i = 0; i < GAME_RAM_SIZE; i++)
	{
		ramPtr[i] = 0;
	}

	if (!W25Q64_ReadData(pkgAddr + codeOffset, ramPtr, codeSize))
	{
		return GAME_LOAD_ERR_NOFLASH;
	}

	if ((~CRC32_Update(0xFFFFFFFFUL, ramPtr, codeSize)) != codeCrc)
	{
		return GAME_LOAD_ERR_CRC;
	}

	ExitHold_Reset();
	entry = (GameEntry_t)(GAME_RAM_BASE | 1U);
	entry(&g_OsApi, pkgAddr);

	return GAME_LOAD_OK;
}

uint8_t GameLoader_Uninstall(uint8_t gameIdx)
{
	uint8_t hdrBuf[28];
	uint32_t pkgAddr;
	uint16_t sectors;
	uint16_t s;

	if (!W25Q64_IsPresent() || gameIdx >= s_gameCount)
	{
		return 0;
	}

	pkgAddr = SectorToAddr(s_gameSector[gameIdx]);
	sectors = 1;
	if (W25Q64_ReadData(pkgAddr, hdrBuf, sizeof(hdrBuf)))
	{
		if (ReadU32LE(&hdrBuf[0]) == GAME_PKG_MAGIC)
		{
			sectors = CalcPkgSectors(ReadU32LE(&hdrBuf[8]),
									 ReadU32LE(&hdrBuf[12]),
									 ReadU32LE(&hdrBuf[20]),
									 ReadU32LE(&hdrBuf[24]));
		}
	}

	for (s = 0; s < sectors; s++)
	{
		if (!W25Q64_SectorErase4K(pkgAddr + ((uint32_t)s * GAME_UNIT_SIZE)))
		{
			return 0;
		}
	}

	GameLoader_Scan();
	return 1;
}

uint8_t GameLoader_ClearAll(void)
{
	uint8_t i;
	uint8_t hdrBuf[28];
	uint32_t pkgAddr;
	uint16_t sectors;
	uint16_t s;

	if (!W25Q64_IsPresent())
	{
		return 0;
	}

	GameLoader_Scan();
	for (i = 0; i < s_gameCount; i++)
	{
		pkgAddr = SectorToAddr(s_gameSector[i]);
		sectors = 1;
		if (W25Q64_ReadData(pkgAddr, hdrBuf, sizeof(hdrBuf)) &&
			ReadU32LE(&hdrBuf[0]) == GAME_PKG_MAGIC)
		{
			sectors = CalcPkgSectors(ReadU32LE(&hdrBuf[8]),
									 ReadU32LE(&hdrBuf[12]),
									 ReadU32LE(&hdrBuf[20]),
									 ReadU32LE(&hdrBuf[24]));
		}
		for (s = 0; s < sectors; s++)
		{
			if (!W25Q64_SectorErase4K(pkgAddr + ((uint32_t)s * GAME_UNIT_SIZE)))
			{
				return 0;
			}
		}
	}

	GameLoader_Scan();
	return 1;
}
