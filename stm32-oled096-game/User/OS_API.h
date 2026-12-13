#ifndef __OS_API_H
#define __OS_API_H

#include "stm32f10x.h"

/*
 * STM32F103C8T6 内存与内部 Flash 分区（全部 72MHz 原生满速运行）：
 *   内部 Flash (64KB):
 *     0x08000000 ~ 0x08003FFF (16KB) : MCU OS 内核（屏保 + 主菜单 + 设置 + 加载器）
 *     0x08004000 ~ 0x0800FFFF (48KB) : 超大代码加速缓存槽（仅当单款游戏 > 16KB 时使用）
 *   内部 SRAM (20KB):
 *     0x20000000 ~ 0x20000FFF ( 4KB) : MCU OS 内核 + OLED 显存 + 栈
 *     0x20001000 ~ 0x20004FFF (16KB) :
 *       - 模式 1 (<=16KB, GAME_FLAG_SRAM_NATIVE): 直接加载游戏 Code+RW+ZI 运行（零内部 Flash 擦写）
 *       - 模式 2 (16~48KB, GAME_FLAG_FLASH_SLOT): 全部 16KB 留给超大游戏作 RW+ZI 变量区
 */
#define GAME_RAM_BASE		0x20001000UL
#define GAME_RAM_SIZE		0x00004000UL	/* 16KB */

#define GAME_FLASH_BASE		0x08004000UL
#define GAME_FLASH_SIZE		0x0000C000UL	/* 48KB (48 x 1KB 内部 Flash 页) */
#define GAME_FLASH_PAGE		0x00000400UL	/* STM32F103C8 内部 Flash 页大小 = 1KB */

/*
 * 无固定分区设计：按 W25Qxx 最小擦除单位 4KB 扇区紧凑存放，自动适配 W25Q10~W25Q256 全部容量
 */
#define GAME_STORE_BASE		0x00001000UL	/* 起始偏移 4KB */
#define GAME_UNIT_SIZE		0x00001000UL	/* 4KB 扇区对齐 */
#define GAME_MAX_LIST		64U				/* 菜单最多索引 64 款游戏 */

#define GAME_PKG_MAGIC		0x454D4147UL	/* "GAME" 小端 */
#define GAME_PKG_VERSION	1U
#define OS_API_VERSION		1U

/* GamePkgHeader_t.flags 标志位 */
#define GAME_FLAG_SRAM_NATIVE	0x0000U		/* <=16KB：直接加载进 16KB SRAM 72MHz 运行（零内部 Flash 擦写） */
#define GAME_FLAG_FLASH_SLOT	0x0002U		/* 16~48KB：加载进 48KB 内部 Flash 缓存槽 72MHz 加速运行 */

#define GAME_TITLE_MAX_W	96U
#define GAME_TITLE_MAX_H	12U
#define GAME_TITLE_STRIDE	12U				/* 96 / 8 = 12 字节/行 */
#define GAME_TITLE_BMP_SIZE	144U			/* 12 * 12 = 144 字节 */

/* 256 字节游戏包头（代码 + 初始数据 + 标题字模 + 专属素材统一打包） */
typedef struct {
	uint32_t magic;							/* +0   : GAME_PKG_MAGIC ("GAME") */
	uint16_t version;						/* +4   : 格式版本 */
	uint16_t flags;							/* +6   : GAME_FLAG_SRAM_NATIVE / GAME_FLAG_FLASH_SLOT */
	uint32_t code_offset;					/* +8   : 代码段在包内的偏移 (默认 256) */
	uint32_t code_size;						/* +12  : 代码字节数 (SRAM<=16KB, FLASH<=48KB) */
	uint32_t code_crc32;					/* +16  : 代码段 CRC32 校验 */
	uint32_t asset_offset;					/* +20  : 专属素材(贴图/关卡/字库)偏移 (W25Qxx 懒加载) */
	uint32_t asset_size;					/* +24  : 专属素材字节数 */
	char     name_ascii[16];				/* +28  : ASCII 备用名 */
	uint8_t  title_w;						/* +44  : 菜单标题点阵宽度 (<= 96) */
	uint8_t  title_h;						/* +45  : 菜单标题点阵高度 (<= 12) */
	uint8_t  reserved[2];					/* +46  : 对齐保留 */
	uint8_t  title_bmp[GAME_TITLE_BMP_SIZE];/* +48  : 菜单标题点阵 (行优先, LSB 在左) */
	uint32_t rw_offset;						/* +192 : FLASH_SLOT 模式初始 RW 数据偏移 */
	uint32_t rw_size;						/* +196 : FLASH_SLOT 模式初始 RW 数据字节数 (<= 16KB) */
	uint8_t  pad[56];						/* +200 : 补齐至 256 字节 */
} GamePkgHeader_t;

/* MCU OS 暴露给外部游戏的系统调用表（函数指针表，72MHz 直接调用） */
typedef struct {
	uint32_t api_version;

	/* OLED 帧缓冲绘图 API */
	void (*OLED_ClearBuf)(void);
	void (*OLED_Update)(void);
	void (*OLED_DrawPixel)(int16_t x, int16_t y, uint8_t color);
	void (*OLED_DrawVLine)(int16_t x, int16_t y0, int16_t y1, uint8_t color);
	void (*OLED_DrawVLinePattern)(int16_t x, int16_t y0, int16_t y1, uint8_t shade);
	void (*OLED_DrawHLine)(int16_t x0, int16_t x1, int16_t y, uint8_t color);
	void (*OLED_DrawRect)(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color);
	void (*OLED_FillRect)(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color);
	void (*OLED_DrawChar5x7)(int16_t x, int16_t y, char ch, uint8_t color);
	void (*OLED_DrawString5x7)(int16_t x, int16_t y, const char *str, uint8_t color);
	void (*OLED_DrawNum5x7)(int16_t x, int16_t y, uint32_t num, uint8_t len, uint8_t color);

	/* 按键 API */
	uint8_t  (*Key_GetMask)(void);
	uint8_t  (*Key_IsPressed)(uint8_t mask);
	uint16_t (*ADKey_GetADC)(void);
	uint8_t  (*ADKey_ParseKey)(uint16_t KeyMask);
	uint8_t  (*ADKey_GetNum)(void);

	/* 编码器 API */
	int32_t (*Encoder_GetCount)(void);
	uint8_t (*Encoder_IsButtonPressed)(void);
	uint8_t (*Encoder_CheckButtonClick)(void);

	/* 延时 API */
	void (*Delay_us)(uint32_t xus);
	void (*Delay_ms)(uint32_t xms);
	void (*Delay_s)(uint32_t xs);

	/* 通用长按退出 API */
	void    (*ExitHold_Reset)(void);
	uint8_t (*ExitHold_Update)(uint8_t key);
	void    (*ExitHold_DrawBar)(void);

	/* W25Qxx 素材懒加载读取 API（游戏按需读取贴图/关卡/字库） */
	uint8_t (*Flash_Read)(uint32_t addr, uint8_t *buf, uint32_t len);
} OS_API_t;

/* 外部游戏统一入口原型（位于 GAME_RAM_BASE 或 GAME_FLASH_BASE） */
typedef void (*GameEntry_t)(const OS_API_t *api, uint32_t pkgBaseAddr);

#endif
