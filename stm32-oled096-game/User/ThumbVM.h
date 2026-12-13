#ifndef __THUMBVM_H
#define __THUMBVM_H

#include "stm32f10x.h"
#include "OS_API.h"

#define VM_OK				0
#define VM_ERR_BAD_INSTR	1
#define VM_ERR_MEM_FAULT	2

/*
 * ARMv6-M (Cortex-M0 Thumb-1) 软件虚拟机
 * 直接通过 8KB 软件缓存 (0x20001000~0x20002FFF) 从 W25Q64 懒加载执行任意体积代码/常量，
 * 游戏变量与栈运行在 8KB SRAM (0x20003000~0x20004FFF)，零内部 Flash 擦写。
 */
uint8_t ThumbVM_Run(const OS_API_t *api,
					uint32_t slotAddr,
					uint32_t codeFlashAddr,
					uint32_t codeSize);

#endif
