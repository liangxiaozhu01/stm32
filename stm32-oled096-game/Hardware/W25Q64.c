#include "W25Q64.h"

#define W25Q64_CMD_WRITE_ENABLE		0x06
#define W25Q64_CMD_READ_STATUS_1	0x05
#define W25Q64_CMD_READ_DATA		0x03
#define W25Q64_CMD_PAGE_PROGRAM		0x02
#define W25Q64_CMD_SECTOR_ERASE_4K	0x20
#define W25Q64_CMD_BLOCK_ERASE_64K	0xD8
#define W25Q64_CMD_JEDEC_ID			0x9F
#define W25Q64_CMD_RELEASE_PD		0xAB

#define W25Q64_SPI_TIMEOUT			50000U
#define W25Q64_BUSY_TIMEOUT			2000000U

#define W25Q64_CS_L()	(W25Q64_CS_PORT->BRR  = W25Q64_CS_PIN)
#define W25Q64_CS_H()	(W25Q64_CS_PORT->BSRR = W25Q64_CS_PIN)

static uint8_t W25Q64_SwapByte(uint8_t txByte)
{
	uint32_t timeout;

	timeout = W25Q64_SPI_TIMEOUT;
	while (SPI_I2S_GetFlagStatus(SPI1, SPI_I2S_FLAG_TXE) == RESET)
	{
		if (--timeout == 0)
		{
			return 0xFF;
		}
	}
	SPI_I2S_SendData(SPI1, txByte);

	timeout = W25Q64_SPI_TIMEOUT;
	while (SPI_I2S_GetFlagStatus(SPI1, SPI_I2S_FLAG_RXNE) == RESET)
	{
		if (--timeout == 0)
		{
			return 0xFF;
		}
	}
	return (uint8_t)SPI_I2S_ReceiveData(SPI1);
}

static uint8_t W25Q64_WaitBusy(void)
{
	uint32_t timeout = W25Q64_BUSY_TIMEOUT;
	uint8_t status;

	W25Q64_CS_L();
	W25Q64_SwapByte(W25Q64_CMD_READ_STATUS_1);
	do
	{
		status = W25Q64_SwapByte(0xFF);
		/* 未接芯片时 MISO 浮空或拉高/拉低保护：0xFF 视作故障立即退出 */
		if (status == 0xFF || --timeout == 0)
		{
			W25Q64_CS_H();
			return 0;
		}
	} while ((status & 0x01) != 0);
	W25Q64_CS_H();
	return 1;
}

static void W25Q64_WriteEnable(void)
{
	W25Q64_CS_L();
	W25Q64_SwapByte(W25Q64_CMD_WRITE_ENABLE);
	W25Q64_CS_H();
}

void W25Q64_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	SPI_InitTypeDef SPI_InitStructure;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_SPI1, ENABLE);

	/* PA4: CS 推挽输出，默认拉高不选中 */
	GPIO_InitStructure.GPIO_Pin = W25Q64_CS_PIN;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(W25Q64_CS_PORT, &GPIO_InitStructure);
	W25Q64_CS_H();

	/* PA5: SCK, PA7: MOSI 复用推挽输出 */
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_5 | GPIO_Pin_7;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	/* PA6: MISO 上拉输入（未接模块时稳定读回 0xFF，避免浮空误判） */
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_6;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	/* SPI1 Mode 0，72MHz / 4 = 18MHz */
	SPI_InitStructure.SPI_Direction = SPI_Direction_2Lines_FullDuplex;
	SPI_InitStructure.SPI_Mode = SPI_Mode_Master;
	SPI_InitStructure.SPI_DataSize = SPI_DataSize_8b;
	SPI_InitStructure.SPI_CPOL = SPI_CPOL_Low;
	SPI_InitStructure.SPI_CPHA = SPI_CPHA_1Edge;
	SPI_InitStructure.SPI_NSS = SPI_NSS_Soft;
	SPI_InitStructure.SPI_BaudRatePrescaler = SPI_BaudRatePrescaler_4;
	SPI_InitStructure.SPI_FirstBit = SPI_FirstBit_MSB;
	SPI_InitStructure.SPI_CRCPolynomial = 7;
	SPI_Init(SPI1, &SPI_InitStructure);

	SPI_Cmd(SPI1, ENABLE);

	/* 发送唤醒指令，防止芯片处于掉电休眠状态 */
	W25Q64_CS_L();
	W25Q64_SwapByte(W25Q64_CMD_RELEASE_PD);
	W25Q64_CS_H();
}

uint32_t W25Q64_ReadJEDECID(void)
{
	uint32_t id = 0;

	W25Q64_CS_L();
	W25Q64_SwapByte(W25Q64_CMD_JEDEC_ID);
	id  = ((uint32_t)W25Q64_SwapByte(0xFF)) << 16;
	id |= ((uint32_t)W25Q64_SwapByte(0xFF)) << 8;
	id |= ((uint32_t)W25Q64_SwapByte(0xFF));
	W25Q64_CS_H();

	return id;
}

uint32_t W25Q64_GetCapacityBytes(void)
{
	uint32_t id = W25Q64_ReadJEDECID();
	uint8_t mfg = (uint8_t)((id >> 16) & 0xFF);
	uint8_t cap = (uint8_t)(id & 0xFF);

	/* 兼容所有常见 SPI Flash (W25Q10~W25Q256 / GD25Q / P25Q / BY25Q / XM25Q 等)
	 * JEDEC 容量码 cap：0x11=128KB, 0x12=256KB, 0x13=512KB, 0x14=1MB,
	 *                   0x15=2MB, 0x16=4MB, 0x17=8MB, 0x18=16MB, 0x19=32MB(3字节地址用前16MB)
	 */
	if (id == 0x000000UL || id == 0xFFFFFFUL || mfg == 0x00 || mfg == 0xFF)
	{
		return 0UL;
	}
	if (cap >= 0x11 && cap <= 0x18)
	{
		return (1UL << cap);
	}
	if (cap >= 0x19 && cap <= 0x20)
	{
		/* 32MB 及以上芯片在 3 字节地址模式下安全使用前 16MB */
		return 0x01000000UL;
	}
	return 0UL;
}

uint8_t W25Q64_IsPresent(void)
{
	return (W25Q64_GetCapacityBytes() > 0UL) ? 1U : 0U;
}

uint8_t W25Q64_ReadData(uint32_t addr, uint8_t *buf, uint32_t len)
{
	uint32_t i;

	if (buf == 0 || len == 0)
	{
		return 1;
	}

	W25Q64_CS_L();
	W25Q64_SwapByte(W25Q64_CMD_READ_DATA);
	W25Q64_SwapByte((uint8_t)(addr >> 16));
	W25Q64_SwapByte((uint8_t)(addr >> 8));
	W25Q64_SwapByte((uint8_t)(addr));
	for (i = 0; i < len; i++)
	{
		buf[i] = W25Q64_SwapByte(0xFF);
	}
	W25Q64_CS_H();
	return 1;
}

uint8_t W25Q64_SectorErase4K(uint32_t addr)
{
	W25Q64_WriteEnable();
	W25Q64_CS_L();
	W25Q64_SwapByte(W25Q64_CMD_SECTOR_ERASE_4K);
	W25Q64_SwapByte((uint8_t)(addr >> 16));
	W25Q64_SwapByte((uint8_t)(addr >> 8));
	W25Q64_SwapByte((uint8_t)(addr));
	W25Q64_CS_H();
	return W25Q64_WaitBusy();
}

uint8_t W25Q64_BlockErase64K(uint32_t addr)
{
	W25Q64_WriteEnable();
	W25Q64_CS_L();
	W25Q64_SwapByte(W25Q64_CMD_BLOCK_ERASE_64K);
	W25Q64_SwapByte((uint8_t)(addr >> 16));
	W25Q64_SwapByte((uint8_t)(addr >> 8));
	W25Q64_SwapByte((uint8_t)(addr));
	W25Q64_CS_H();
	return W25Q64_WaitBusy();
}

uint8_t W25Q64_PageProgram(uint32_t addr, const uint8_t *buf, uint16_t len)
{
	uint16_t i;

	if (buf == 0 || len == 0 || len > W25Q64_PAGE_SIZE)
	{
		return 0;
	}

	W25Q64_WriteEnable();
	W25Q64_CS_L();
	W25Q64_SwapByte(W25Q64_CMD_PAGE_PROGRAM);
	W25Q64_SwapByte((uint8_t)(addr >> 16));
	W25Q64_SwapByte((uint8_t)(addr >> 8));
	W25Q64_SwapByte((uint8_t)(addr));
	for (i = 0; i < len; i++)
	{
		W25Q64_SwapByte(buf[i]);
	}
	W25Q64_CS_H();
	return W25Q64_WaitBusy();
}

uint8_t W25Q64_WriteBuffer(uint32_t addr, const uint8_t *buf, uint32_t len)
{
	uint16_t pageRemain;
	uint16_t chunk;

	while (len > 0)
	{
		pageRemain = (uint16_t)(W25Q64_PAGE_SIZE - (addr & (W25Q64_PAGE_SIZE - 1U)));
		chunk = (len < (uint32_t)pageRemain) ? (uint16_t)len : pageRemain;
		if (!W25Q64_PageProgram(addr, buf, chunk))
		{
			return 0;
		}
		addr += chunk;
		buf += chunk;
		len -= chunk;
	}
	return 1;
}
