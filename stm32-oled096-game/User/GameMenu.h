#ifndef __GAMEMENU_H
#define __GAMEMENU_H

#include "stm32f10x.h"

void GameMenu_Init(void);
void GameMenu_Loop(void);

/* 通用 5 秒长按 SW5 退出检测与进度条绘制 (供所有游戏调用) */
void ExitHold_Reset(void);
uint8_t ExitHold_Update(uint8_t key);
void ExitHold_DrawBar(void);

#endif
