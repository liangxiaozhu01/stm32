#ifndef __STM32F10X_VM_H
#define __STM32F10X_VM_H

#include <stdint.h>

#define __IO volatile

typedef struct {
	__IO uint16_t CR1;     uint16_t RESERVED0;
	__IO uint16_t CR2;     uint16_t RESERVED1;
	__IO uint16_t SMCR;    uint16_t RESERVED2;
	__IO uint16_t DIER;    uint16_t RESERVED3;
	__IO uint16_t SR;      uint16_t RESERVED4;
	__IO uint16_t EGR;     uint16_t RESERVED5;
	__IO uint16_t CCMR1;   uint16_t RESERVED6;
	__IO uint16_t CCMR2;   uint16_t RESERVED7;
	__IO uint16_t CCER;    uint16_t RESERVED8;
	__IO uint16_t CNT;     uint16_t RESERVED9;
	__IO uint16_t PSC;     uint16_t RESERVED10;
	__IO uint16_t ARR;     uint16_t RESERVED11;
} TIM_TypeDef;

#define TIM2_BASE	((uint32_t)0x40000000UL)
#define TIM2		((TIM_TypeDef *)TIM2_BASE)

#endif
