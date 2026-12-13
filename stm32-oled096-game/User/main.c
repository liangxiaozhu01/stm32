#include "stm32f10x.h"   // Device header
#include "OLED.h"
#include "ADKey.h"
#include "Encoder.h"
#include "GameLoader.h"
#include "GameMenu.h"

int main(void)
{
	OLED_Init();
	ADKey_Init();
	Encoder_Init();
	GameLoader_Init();
	GameMenu_Init();

	while (1)
	{
		GameMenu_Loop();
	}
}
