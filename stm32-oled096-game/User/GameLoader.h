#ifndef __GAMELOADER_H
#define __GAMELOADER_H

#include "stm32f10x.h"
#include "OS_API.h"

#define GAME_LOAD_OK			0
#define GAME_LOAD_ERR_NOFLASH	1
#define GAME_LOAD_ERR_HEADER	2
#define GAME_LOAD_ERR_SIZE		3
#define GAME_LOAD_ERR_CRC		4

void GameLoader_Init(void);
uint8_t GameLoader_Scan(void);

uint8_t GameLoader_IsFlashOk(void);
uint32_t GameLoader_GetFlashID(void);
uint32_t GameLoader_GetFlashSizeKB(void);
uint32_t GameLoader_GetUsedKB(void);
uint32_t GameLoader_GetFreeKB(void);
uint8_t GameLoader_GetCount(void);
uint16_t GameLoader_GetSectorIndex(uint8_t gameIdx);
uint8_t GameLoader_IsFlashBoost(uint8_t gameIdx);

/* 懒加载绘制某款游戏的菜单标题（直接从 W25Q64 读出 144B 点阵绘制，不常驻 RAM） */
void GameLoader_DrawTitle(uint8_t gameIdx, int16_t x, int16_t y, uint8_t color);

/* 加载游戏代码到 SRAM 并运行，游戏退出后返回错误码 (GAME_LOAD_OK 表示正常退出) */
uint8_t GameLoader_Run(uint8_t gameIdx);

/* 卸载指定游戏（擦除对应 4KB 扇区并重新扫描） */
uint8_t GameLoader_Uninstall(uint8_t gameIdx);

/* 清空 W25Qxx 中所有已安装的旧游戏 */
uint8_t GameLoader_ClearAll(void);

#endif
