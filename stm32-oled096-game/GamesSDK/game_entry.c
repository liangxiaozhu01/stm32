#include "OS_API.h"
#include "OLED.h"
#include "ADKey.h"
#include "Encoder.h"
#include "Delay.h"
#include "GameMenu.h"

/* 由编译宏 -DGAME_INIT=xxx -DGAME_LOOP=yyy 指定具体游戏入口 */
extern void GAME_INIT(void);
extern uint8_t GAME_LOOP(void);

const OS_API_t *g_os = 0;
uint32_t g_slot_base = 0;

/* 必须放在 .game_entry 段最开头，保证位于 GAME_RAM_BASE (0x20001000) */
__attribute__((section(".game_entry")))
void GameApp_Entry(const OS_API_t *api, uint32_t slotBase)
{
	g_os = api;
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

/* ================= OS_API 转发桩（游戏无需自带任何外设驱动） ================= */
void OLED_ClearBuf(void) { g_os->OLED_ClearBuf(); }
void OLED_Update(void) { g_os->OLED_Update(); }
void OLED_DrawPixel(int16_t x, int16_t y, uint8_t color) { g_os->OLED_DrawPixel(x, y, color); }
void OLED_DrawVLine(int16_t x, int16_t y0, int16_t y1, uint8_t color) { g_os->OLED_DrawVLine(x, y0, y1, color); }
void OLED_DrawVLinePattern(int16_t x, int16_t y0, int16_t y1, uint8_t shade) { g_os->OLED_DrawVLinePattern(x, y0, y1, shade); }
void OLED_DrawHLine(int16_t x0, int16_t x1, int16_t y, uint8_t color) { g_os->OLED_DrawHLine(x0, x1, y, color); }
void OLED_DrawRect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color) { g_os->OLED_DrawRect(x, y, w, h, color); }
void OLED_FillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color) { g_os->OLED_FillRect(x, y, w, h, color); }
void OLED_DrawChar5x7(int16_t x, int16_t y, char ch, uint8_t color) { g_os->OLED_DrawChar5x7(x, y, ch, color); }
void OLED_DrawString5x7(int16_t x, int16_t y, const char *str, uint8_t color) { g_os->OLED_DrawString5x7(x, y, str, color); }
void OLED_DrawNum5x7(int16_t x, int16_t y, uint32_t num, uint8_t len, uint8_t color) { g_os->OLED_DrawNum5x7(x, y, num, len, color); }

uint8_t  Key_GetMask(void) { return g_os->Key_GetMask(); }
uint8_t  Key_IsPressed(uint8_t mask) { return g_os->Key_IsPressed(mask); }
uint16_t ADKey_GetADC(void) { return g_os->ADKey_GetADC(); }
uint8_t  ADKey_ParseKey(uint16_t KeyMask) { return g_os->ADKey_ParseKey(KeyMask); }
uint8_t  ADKey_GetNum(void) { return g_os->ADKey_GetNum(); }

int32_t Encoder_GetCount(void) { return g_os->Encoder_GetCount(); }
uint8_t Encoder_IsButtonPressed(void) { return g_os->Encoder_IsButtonPressed(); }
uint8_t Encoder_CheckButtonClick(void) { return g_os->Encoder_CheckButtonClick(); }

void Delay_us(uint32_t xus) { g_os->Delay_us(xus); }
void Delay_ms(uint32_t xms) { g_os->Delay_ms(xms); }
void Delay_s(uint32_t xs) { g_os->Delay_s(xs); }

void    ExitHold_Reset(void) { g_os->ExitHold_Reset(); }
uint8_t ExitHold_Update(uint8_t key) { return g_os->ExitHold_Update(key); }
void    ExitHold_DrawBar(void) { g_os->ExitHold_DrawBar(); }
