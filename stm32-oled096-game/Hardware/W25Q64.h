#ifndef __W25Q64_H
#define __W25Q64_H

#include "stm32f10x.h"

/* W25Q64 硬件 SPI1 引脚定义（避开 6 按键 PA0~PA3/PB0~PB1、OLED PB8/PB9、编码器 PB12~PB14）
 * CS  -> PA4 (软件控制片选)
 * CLK -> PA5 (SPI1_SCK)
 * DO  -> PA6 (SPI1_MISO)
 * DI  -> PA7 (SPI1_MOSI)
 */
#define W25Q64_CS_PORT		GPIOA
#define W25Q64_CS_PIN		GPIO_Pin_4

#define W25Q64_PAGE_SIZE	256U
#define W25Q64_SECTOR_SIZE	4096U
#define W25Q64_BLOCK_SIZE	65536U

void W25Q64_Init(void);
uint32_t W25Q64_ReadJEDECID(void);
uint8_t W25Q64_IsPresent(void);
uint32_t W25Q64_GetCapacityBytes(void);

uint8_t W25Q64_ReadData(uint32_t addr, uint8_t *buf, uint32_t len);
uint8_t W25Q64_SectorErase4K(uint32_t addr);
uint8_t W25Q64_BlockErase64K(uint32_t addr);
uint8_t W25Q64_PageProgram(uint32_t addr, const uint8_t *buf, uint16_t len);
uint8_t W25Q64_WriteBuffer(uint32_t addr, const uint8_t *buf, uint32_t len);

#endif
