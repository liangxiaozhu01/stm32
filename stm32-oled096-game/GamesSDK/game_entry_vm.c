#include "OS_API.h"
#include "OLED.h"
#include "ADKey.h"
#include "Delay.h"
#include "GameMenu.h"

extern void GAME_INIT(void);
extern uint8_t GAME_LOOP(void);

uint32_t g_slot_base = 0;

/* 必须放在 .game_entry 段最开头，保证位于 VM_CODE_BASE (0x10000000) */
__attribute__((section(".game_entry")))
void GameApp_Entry(uint32_t slotBase)
{
	g_slot_base = slotBase;

	GAME_INIT();
	while (1)
	{
		if (GAME_LOOP())
		{
			break;
		}
	}
}

/* ================= SVC 系统调用桩（2 条指令，零栈帧，完美保留 R0~R3 与 [SP]） ================= */
__asm void OLED_ClearBuf(void)
{
	SVC #0
	BX LR
}
__asm void OLED_Update(void)
{
	SVC #1
	BX LR
}
__asm void OLED_DrawPixel(int16_t x, int16_t y, uint8_t color)
{
	SVC #2
	BX LR
}
__asm void OLED_DrawVLine(int16_t x, int16_t y0, int16_t y1, uint8_t color)
{
	SVC #3
	BX LR
}
__asm void OLED_DrawVLinePattern(int16_t x, int16_t y0, int16_t y1, uint8_t shade)
{
	SVC #4
	BX LR
}
__asm void OLED_DrawHLine(int16_t x0, int16_t x1, int16_t y, uint8_t color)
{
	SVC #5
	BX LR
}
__asm void OLED_DrawRect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color)
{
	SVC #6
	BX LR
}
__asm void OLED_FillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color)
{
	SVC #7
	BX LR
}
__asm void OLED_DrawChar5x7(int16_t x, int16_t y, char ch, uint8_t color)
{
	SVC #8
	BX LR
}
__asm void OLED_DrawString5x7(int16_t x, int16_t y, const char *str, uint8_t color)
{
	SVC #9
	BX LR
}
__asm void OLED_DrawNum5x7(int16_t x, int16_t y, uint32_t num, uint8_t len, uint8_t color)
{
	SVC #10
	BX LR
}
__asm uint8_t Key_GetMask(void)
{
	SVC #11
	BX LR
}
__asm uint8_t Key_IsPressed(uint8_t mask)
{
	SVC #12
	BX LR
}
__asm uint16_t ADKey_GetADC(void)
{
	SVC #13
	BX LR
}
__asm uint8_t ADKey_ParseKey(uint16_t KeyMask)
{
	SVC #14
	BX LR
}
__asm uint8_t ADKey_GetNum(void)
{
	SVC #15
	BX LR
}
__asm void Delay_us(uint32_t xus)
{
	SVC #19
	BX LR
}
__asm void Delay_ms(uint32_t xms)
{
	SVC #20
	BX LR
}
__asm void Delay_s(uint32_t xs)
{
	SVC #21
	BX LR
}
__asm void ExitHold_Reset(void)
{
	SVC #22
	BX LR
}
__asm uint8_t ExitHold_Update(uint8_t key)
{
	SVC #23
	BX LR
}
__asm void ExitHold_DrawBar(void)
{
	SVC #24
	BX LR
}
__asm uint8_t VM_Flash_Read(uint32_t addr, uint8_t *buf, uint32_t len)
{
	SVC #25
	BX LR
}
