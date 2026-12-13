#include "ThumbVM.h"

#define VM_EXIT_LR		0xFFFFFFFDUL
#define VM_PERIPH_BASE	0x40000000UL
#define VM_PERIPH_END	0x40030000UL

typedef struct {
	uint32_t R[16];
	uint8_t  N;
	uint8_t  Z;
	uint8_t  C;
	uint8_t  V;
	uint8_t  fault;

	const OS_API_t *api;
	uint32_t slotAddr;
	uint32_t codeFlashAddr;
	uint32_t codeSize;

	/* 32 行 x 256B 直接映射缓存标签，缓存实体固定位于 VM_CACHE_BASE (0x20001000) */
	uint32_t cacheTag[VM_CACHE_LINES];
} ThumbVM_t;

/* 静态放在 OS RAM 中 (仅 ~220 字节)，避免占用栈空间 */
static ThumbVM_t s_vm;

static uint8_t *VM_CacheLine(uint32_t vaddr)
{
	uint32_t lineAddr = vaddr & ~((uint32_t)(VM_CACHE_LINE_SIZE - 1U));
	uint32_t idx = (lineAddr >> 8) & (VM_CACHE_LINES - 1U);
	uint8_t *linePtr = (uint8_t *)(VM_CACHE_BASE + (idx << 8));

	if (s_vm.cacheTag[idx] != lineAddr)
	{
		uint32_t flashOff = lineAddr - VM_CODE_BASE;
		if (!s_vm.api->Flash_Read(s_vm.codeFlashAddr + flashOff, linePtr, VM_CACHE_LINE_SIZE))
		{
			s_vm.fault = VM_ERR_MEM_FAULT;
			return linePtr;
		}
		s_vm.cacheTag[idx] = lineAddr;
	}
	return linePtr;
}

static uint8_t VM_Read8(uint32_t addr)
{
	if (addr >= VM_RAM_BASE && addr < (VM_RAM_BASE + VM_RAM_SIZE))
	{
		return *(volatile uint8_t *)addr;
	}
	if (addr >= VM_CODE_BASE && addr < (VM_CODE_BASE + s_vm.codeSize))
	{
		return VM_CacheLine(addr)[addr & (VM_CACHE_LINE_SIZE - 1U)];
	}
	if (addr >= VM_PERIPH_BASE && addr < VM_PERIPH_END)
	{
		return *(volatile uint8_t *)addr;
	}
	return 0;
}

static uint16_t VM_Read16(uint32_t addr)
{
	if (addr >= VM_RAM_BASE && (addr + 1U) < (VM_RAM_BASE + VM_RAM_SIZE))
	{
		return *(volatile uint16_t *)addr;
	}
	if (addr >= VM_CODE_BASE && (addr + 1U) < (VM_CODE_BASE + s_vm.codeSize))
	{
		uint32_t off = addr & (VM_CACHE_LINE_SIZE - 1U);
		if (off <= (VM_CACHE_LINE_SIZE - 2U))
		{
			uint8_t *p = VM_CacheLine(addr) + off;
			return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
		}
		return (uint16_t)((uint16_t)VM_Read8(addr) | ((uint16_t)VM_Read8(addr + 1U) << 8));
	}
	if (addr >= VM_PERIPH_BASE && (addr + 1U) < VM_PERIPH_END)
	{
		return *(volatile uint16_t *)addr;
	}
	return 0;
}

static uint32_t VM_Read32(uint32_t addr)
{
	if (addr >= VM_RAM_BASE && (addr + 3U) < (VM_RAM_BASE + VM_RAM_SIZE))
	{
		return *(volatile uint32_t *)addr;
	}
	if (addr >= VM_CODE_BASE && (addr + 3U) < (VM_CODE_BASE + s_vm.codeSize))
	{
		uint32_t off = addr & (VM_CACHE_LINE_SIZE - 1U);
		if (off <= (VM_CACHE_LINE_SIZE - 4U))
		{
			uint8_t *p = VM_CacheLine(addr) + off;
			return ((uint32_t)p[0]) |
				   ((uint32_t)p[1] << 8) |
				   ((uint32_t)p[2] << 16) |
				   ((uint32_t)p[3] << 24);
		}
		return ((uint32_t)VM_Read8(addr)) |
			   ((uint32_t)VM_Read8(addr + 1U) << 8) |
			   ((uint32_t)VM_Read8(addr + 2U) << 16) |
			   ((uint32_t)VM_Read8(addr + 3U) << 24);
	}
	if (addr >= VM_PERIPH_BASE && (addr + 3U) < VM_PERIPH_END)
	{
		return *(volatile uint32_t *)addr;
	}
	return 0;
}

static void VM_Write8(uint32_t addr, uint8_t val)
{
	if (addr >= VM_RAM_BASE && addr < (VM_RAM_BASE + VM_RAM_SIZE))
	{
		*(volatile uint8_t *)addr = val;
	}
	else if (addr >= VM_PERIPH_BASE && addr < VM_PERIPH_END)
	{
		*(volatile uint8_t *)addr = val;
	}
}

static void VM_Write16(uint32_t addr, uint16_t val)
{
	if (addr >= VM_RAM_BASE && (addr + 1U) < (VM_RAM_BASE + VM_RAM_SIZE))
	{
		*(volatile uint16_t *)addr = val;
	}
	else if (addr >= VM_PERIPH_BASE && (addr + 1U) < VM_PERIPH_END)
	{
		*(volatile uint16_t *)addr = val;
	}
}

static void VM_Write32(uint32_t addr, uint32_t val)
{
	if (addr >= VM_RAM_BASE && (addr + 3U) < (VM_RAM_BASE + VM_RAM_SIZE))
	{
		*(volatile uint32_t *)addr = val;
	}
	else if (addr >= VM_PERIPH_BASE && (addr + 3U) < VM_PERIPH_END)
	{
		*(volatile uint32_t *)addr = val;
	}
}

static void VM_SetNZ(uint32_t res)
{
	s_vm.N = (uint8_t)((res >> 31) & 1U);
	s_vm.Z = (res == 0U) ? 1U : 0U;
}

static uint32_t VM_AddWithCarry(uint32_t a, uint32_t b, uint32_t cin)
{
	uint32_t sum = a + b;
	uint32_t res = sum + cin;
	uint8_t carry1 = (sum < a) ? 1U : 0U;
	uint8_t carry2 = (res < sum) ? 1U : 0U;

	s_vm.C = (uint8_t)(carry1 | carry2);
	s_vm.V = (uint8_t)((((a ^ res) & (b ^ res)) >> 31) & 1U);
	VM_SetNZ(res);
	return res;
}

static uint8_t VM_CheckCond(uint8_t cond)
{
	switch (cond)
	{
		case 0x0: return s_vm.Z;									/* EQ */
		case 0x1: return (uint8_t)(!s_vm.Z);						/* NE */
		case 0x2: return s_vm.C;									/* CS/HS */
		case 0x3: return (uint8_t)(!s_vm.C);						/* CC/LO */
		case 0x4: return s_vm.N;									/* MI */
		case 0x5: return (uint8_t)(!s_vm.N);						/* PL */
		case 0x6: return s_vm.V;									/* VS */
		case 0x7: return (uint8_t)(!s_vm.V);						/* VC */
		case 0x8: return (uint8_t)(s_vm.C && !s_vm.Z);				/* HI */
		case 0x9: return (uint8_t)(!s_vm.C || s_vm.Z);				/* LS */
		case 0xA: return (uint8_t)(s_vm.N == s_vm.V);				/* GE */
		case 0xB: return (uint8_t)(s_vm.N != s_vm.V);				/* LT */
		case 0xC: return (uint8_t)(!s_vm.Z && (s_vm.N == s_vm.V));	/* GT */
		case 0xD: return (uint8_t)(s_vm.Z || (s_vm.N != s_vm.V));	/* LE */
		default:  return 1U;
	}
}

static void VM_HandleSVC(uint8_t svcNum)
{
	const OS_API_t *api = s_vm.api;
	uint32_t r0 = s_vm.R[0];
	uint32_t r1 = s_vm.R[1];
	uint32_t r2 = s_vm.R[2];
	uint32_t r3 = s_vm.R[3];
	uint32_t arg4;
	char strBuf[40];
	uint8_t i;

	switch (svcNum)
	{
		case SVC_OLED_CLEARBUF:
			api->OLED_ClearBuf();
			break;
		case SVC_OLED_UPDATE:
			api->OLED_Update();
			break;
		case SVC_OLED_DRAWPIXEL:
			api->OLED_DrawPixel((int16_t)r0, (int16_t)r1, (uint8_t)r2);
			break;
		case SVC_OLED_DRAWVLINE:
			api->OLED_DrawVLine((int16_t)r0, (int16_t)r1, (int16_t)r2, (uint8_t)r3);
			break;
		case SVC_OLED_DRAWVLINEPATTERN:
			api->OLED_DrawVLinePattern((int16_t)r0, (int16_t)r1, (int16_t)r2, (uint8_t)r3);
			break;
		case SVC_OLED_DRAWHLINE:
			api->OLED_DrawHLine((int16_t)r0, (int16_t)r1, (int16_t)r2, (uint8_t)r3);
			break;
		case SVC_OLED_DRAWRECT:
			arg4 = VM_Read32(s_vm.R[13]);
			api->OLED_DrawRect((int16_t)r0, (int16_t)r1, (int16_t)r2, (int16_t)r3, (uint8_t)arg4);
			break;
		case SVC_OLED_FILLRECT:
			arg4 = VM_Read32(s_vm.R[13]);
			api->OLED_FillRect((int16_t)r0, (int16_t)r1, (int16_t)r2, (int16_t)r3, (uint8_t)arg4);
			break;
		case SVC_OLED_DRAWCHAR5X7:
			api->OLED_DrawChar5x7((int16_t)r0, (int16_t)r1, (char)r2, (uint8_t)r3);
			break;
		case SVC_OLED_DRAWSTRING5X7:
			/* 字符串可能位于 W25Q64 虚拟地址 (0x1000xxxx)，拷贝到栈缓冲区再传给 OLED */
			for (i = 0; i < (sizeof(strBuf) - 1U); i++)
			{
				strBuf[i] = (char)VM_Read8(r2 + i);
				if (strBuf[i] == '\0') break;
			}
			strBuf[sizeof(strBuf) - 1U] = '\0';
			api->OLED_DrawString5x7((int16_t)r0, (int16_t)r1, strBuf, (uint8_t)r3);
			break;
		case SVC_OLED_DRAWNUM5X7:
			arg4 = VM_Read32(s_vm.R[13]);
			api->OLED_DrawNum5x7((int16_t)r0, (int16_t)r1, r2, (uint8_t)r3, (uint8_t)arg4);
			break;
		case SVC_KEY_GETMASK:
			s_vm.R[0] = api->Key_GetMask();
			break;
		case SVC_KEY_ISPRESSED:
			s_vm.R[0] = api->Key_IsPressed((uint8_t)r0);
			break;
		case SVC_ADKEY_GETADC:
			s_vm.R[0] = api->ADKey_GetADC();
			break;
		case SVC_ADKEY_PARSEKEY:
			s_vm.R[0] = api->ADKey_ParseKey((uint16_t)r0);
			break;
		case SVC_ADKEY_GETNUM:
			s_vm.R[0] = api->ADKey_GetNum();
			break;
		case SVC_ENCODER_GETCOUNT:
			s_vm.R[0] = (uint32_t)api->Encoder_GetCount();
			break;
		case SVC_ENCODER_ISBTNPRESSED:
			s_vm.R[0] = api->Encoder_IsButtonPressed();
			break;
		case SVC_ENCODER_CHECKCLICK:
			s_vm.R[0] = api->Encoder_CheckButtonClick();
			break;
		case SVC_DELAY_US:
			api->Delay_us(r0);
			break;
		case SVC_DELAY_MS:
			api->Delay_ms(r0);
			break;
		case SVC_DELAY_S:
			api->Delay_s(r0);
			break;
		case SVC_EXITHOLD_RESET:
			api->ExitHold_Reset();
			break;
		case SVC_EXITHOLD_UPDATE:
			s_vm.R[0] = api->ExitHold_Update((uint8_t)r0);
			break;
		case SVC_EXITHOLD_DRAWBAR:
			api->ExitHold_DrawBar();
			break;
		case SVC_FLASH_READ:
			if (r1 >= VM_RAM_BASE && (r1 + r2) <= (VM_RAM_BASE + VM_RAM_SIZE))
			{
				s_vm.R[0] = api->Flash_Read(r0, (uint8_t *)r1, r2);
			}
			else
			{
				s_vm.R[0] = 0;
			}
			break;
		default:
			break;
	}
}

uint8_t ThumbVM_Run(const OS_API_t *api,
					uint32_t slotAddr,
					uint32_t codeFlashAddr,
					uint32_t codeSize)
{
	uint8_t i;
	uint32_t pc;
	uint16_t op;
	uint16_t top5;

	for (i = 0; i < 16; i++) s_vm.R[i] = 0;
	for (i = 0; i < VM_CACHE_LINES; i++) s_vm.cacheTag[i] = 0xFFFFFFFFUL;

	s_vm.N = 0;
	s_vm.Z = 0;
	s_vm.C = 0;
	s_vm.V = 0;
	s_vm.fault = VM_OK;

	s_vm.api = api;
	s_vm.slotAddr = slotAddr;
	s_vm.codeFlashAddr = codeFlashAddr;
	s_vm.codeSize = codeSize;

	s_vm.R[0]  = slotAddr;
	s_vm.R[13] = VM_RAM_BASE + VM_RAM_SIZE;		/* SP = 0x20005000 */
	s_vm.R[14] = VM_EXIT_LR;					/* 退出哨兵返回地址 */
	s_vm.R[15] = VM_CODE_BASE;					/* PC = 0x10000000 */

	while (s_vm.fault == VM_OK)
	{
		pc = s_vm.R[15];
		if (pc == (VM_EXIT_LR & ~1UL) || pc == VM_EXIT_LR)
		{
			return VM_OK;
		}
		if (pc < VM_CODE_BASE || pc >= (VM_CODE_BASE + s_vm.codeSize))
		{
			return VM_ERR_MEM_FAULT;
		}

		op = VM_Read16(pc);
		s_vm.R[15] = pc + 2U;
		top5 = (uint16_t)(op >> 11);

		/* 1. Shift / Add / Sub / Mov / Cmp Immediate (00xxx) */
		if (top5 <= 0x07U)
		{
			if (top5 <= 0x02U)
			{
				uint8_t rd = (uint8_t)(op & 7U);
				uint8_t rm = (uint8_t)((op >> 3) & 7U);
				uint8_t imm5 = (uint8_t)((op >> 6) & 0x1FU);
				uint32_t val = s_vm.R[rm];
				uint32_t res;

				if (top5 == 0x00U)			/* LSLS Rd, Rm, #imm5 */
				{
					if (imm5 == 0) { res = val; }
					else { s_vm.C = (uint8_t)((val >> (32U - imm5)) & 1U); res = val << imm5; }
				}
				else if (top5 == 0x01U)		/* LSRS Rd, Rm, #imm5 */
				{
					if (imm5 == 0) { s_vm.C = (uint8_t)((val >> 31) & 1U); res = 0; }
					else { s_vm.C = (uint8_t)((val >> (imm5 - 1U)) & 1U); res = val >> imm5; }
				}
				else						/* ASRS Rd, Rm, #imm5 */
				{
					if (imm5 == 0) { s_vm.C = (uint8_t)((val >> 31) & 1U); res = s_vm.C ? 0xFFFFFFFFUL : 0UL; }
					else { s_vm.C = (uint8_t)((val >> (imm5 - 1U)) & 1U); res = (uint32_t)((int32_t)val >> imm5); }
				}
				s_vm.R[rd] = res;
				VM_SetNZ(res);
			}
			else if (top5 == 0x03U)			/* ADD/SUB reg & imm3 */
			{
				uint8_t rd = (uint8_t)(op & 7U);
				uint8_t rn = (uint8_t)((op >> 3) & 7U);
				uint8_t rmOrImm = (uint8_t)((op >> 6) & 7U);
				uint8_t subOp = (uint8_t)((op >> 9) & 3U);
				uint32_t op2 = (subOp & 2U) ? (uint32_t)rmOrImm : s_vm.R[rmOrImm];

				if (subOp & 1U)
				{
					s_vm.R[rd] = VM_AddWithCarry(s_vm.R[rn], ~op2, 1U);
				}
				else
				{
					s_vm.R[rd] = VM_AddWithCarry(s_vm.R[rn], op2, 0U);
				}
			}
			else							/* MOV / CMP / ADD / SUB imm8 */
			{
				uint8_t rd = (uint8_t)((op >> 8) & 7U);
				uint32_t imm8 = (uint32_t)(op & 0xFFU);

				if (top5 == 0x04U)			/* MOVS Rd, #imm8 */
				{
					s_vm.R[rd] = imm8;
					VM_SetNZ(imm8);
				}
				else if (top5 == 0x05U)		/* CMP Rn, #imm8 */
				{
					(void)VM_AddWithCarry(s_vm.R[rd], ~imm8, 1U);
				}
				else if (top5 == 0x06U)		/* ADDS Rd, #imm8 */
				{
					s_vm.R[rd] = VM_AddWithCarry(s_vm.R[rd], imm8, 0U);
				}
				else						/* SUBS Rd, #imm8 */
				{
					s_vm.R[rd] = VM_AddWithCarry(s_vm.R[rd], ~imm8, 1U);
				}
			}
		}
		/* 2. ALU Register (010000) / Special Data & BX (010001) / PC-rel LDR (01001) */
		else if ((op & 0xFC00U) == 0x4000U)
		{
			uint8_t aluOp = (uint8_t)((op >> 6) & 0x0FU);
			uint8_t rm = (uint8_t)((op >> 3) & 7U);
			uint8_t rd = (uint8_t)(op & 7U);
			uint32_t a = s_vm.R[rd];
			uint32_t b = s_vm.R[rm];
			uint32_t res;
			uint8_t sh;

			switch (aluOp)
			{
				case 0x0: res = a & b; s_vm.R[rd] = res; VM_SetNZ(res); break;	/* ANDS */
				case 0x1: res = a ^ b; s_vm.R[rd] = res; VM_SetNZ(res); break;	/* EORS */
				case 0x2:														/* LSLS */
					sh = (uint8_t)(b & 0xFFU);
					if (sh == 0) { res = a; }
					else if (sh < 32U) { s_vm.C = (uint8_t)((a >> (32U - sh)) & 1U); res = a << sh; }
					else if (sh == 32U) { s_vm.C = (uint8_t)(a & 1U); res = 0; }
					else { s_vm.C = 0; res = 0; }
					s_vm.R[rd] = res; VM_SetNZ(res);
					break;
				case 0x3:														/* LSRS */
					sh = (uint8_t)(b & 0xFFU);
					if (sh == 0) { res = a; }
					else if (sh < 32U) { s_vm.C = (uint8_t)((a >> (sh - 1U)) & 1U); res = a >> sh; }
					else if (sh == 32U) { s_vm.C = (uint8_t)((a >> 31) & 1U); res = 0; }
					else { s_vm.C = 0; res = 0; }
					s_vm.R[rd] = res; VM_SetNZ(res);
					break;
				case 0x4:														/* ASRS */
					sh = (uint8_t)(b & 0xFFU);
					if (sh == 0) { res = a; }
					else if (sh < 32U) { s_vm.C = (uint8_t)((a >> (sh - 1U)) & 1U); res = (uint32_t)((int32_t)a >> sh); }
					else { s_vm.C = (uint8_t)((a >> 31) & 1U); res = s_vm.C ? 0xFFFFFFFFUL : 0UL; }
					s_vm.R[rd] = res; VM_SetNZ(res);
					break;
				case 0x5: s_vm.R[rd] = VM_AddWithCarry(a, b, s_vm.C); break;	/* ADCS */
				case 0x6: s_vm.R[rd] = VM_AddWithCarry(a, ~b, s_vm.C); break;	/* SBCS */
				case 0x7:														/* RORS */
					sh = (uint8_t)(b & 0xFFU);
					if (sh == 0) { res = a; }
					else {
						sh &= 31U;
						if (sh == 0) { s_vm.C = (uint8_t)((a >> 31) & 1U); res = a; }
						else { res = (a >> sh) | (a << (32U - sh)); s_vm.C = (uint8_t)((res >> 31) & 1U); }
					}
					s_vm.R[rd] = res; VM_SetNZ(res);
					break;
				case 0x8: VM_SetNZ(a & b); break;								/* TST */
				case 0x9: s_vm.R[rd] = VM_AddWithCarry(0U, ~b, 1U); break;		/* RSBS #0 (NEG) */
				case 0xA: (void)VM_AddWithCarry(a, ~b, 1U); break;				/* CMP */
				case 0xB: (void)VM_AddWithCarry(a, b, 0U); break;				/* CMN */
				case 0xC: res = a | b; s_vm.R[rd] = res; VM_SetNZ(res); break;	/* ORRS */
				case 0xD: res = a * b; s_vm.R[rd] = res; VM_SetNZ(res); break;	/* MULS */
				case 0xE: res = a & ~b; s_vm.R[rd] = res; VM_SetNZ(res); break;	/* BICS */
				default:  res = ~b; s_vm.R[rd] = res; VM_SetNZ(res); break;		/* MVNS */
			}
		}
		else if ((op & 0xFC00U) == 0x4400U)
		{
			uint8_t sub = (uint8_t)((op >> 8) & 3U);
			uint8_t rm = (uint8_t)((op >> 3) & 0x0FU);
			uint8_t rd = (uint8_t)((op & 7U) | ((op >> 4) & 8U));
			uint32_t vm = (rm == 15U) ? (pc + 4U) : s_vm.R[rm];

			if (sub == 0U)					/* ADD Rd, Rm (high regs, no flags) */
			{
				uint32_t vd = (rd == 15U) ? (pc + 4U) : s_vm.R[rd];
				uint32_t res = vd + vm;
				s_vm.R[rd] = (rd == 15U) ? (res & ~1UL) : res;
			}
			else if (sub == 1U)				/* CMP Rn, Rm (high regs) */
			{
				uint32_t vd = (rd == 15U) ? (pc + 4U) : s_vm.R[rd];
				(void)VM_AddWithCarry(vd, ~vm, 1U);
			}
			else if (sub == 2U)				/* MOV Rd, Rm (high regs) */
			{
				s_vm.R[rd] = (rd == 15U) ? (vm & ~1UL) : vm;
			}
			else							/* BX Rm / BLX Rm */
			{
				if (op & 0x0080U)
				{
					s_vm.R[14] = (pc + 2U) | 1U;
				}
				s_vm.R[15] = vm & ~1UL;
			}
		}
		else if (top5 == 0x09U)				/* LDR Rt, [PC, #imm8*4] */
		{
			uint8_t rt = (uint8_t)((op >> 8) & 7U);
			uint32_t addr = ((pc + 4U) & ~3UL) + (((uint32_t)(op & 0xFFU)) << 2);
			s_vm.R[rt] = VM_Read32(addr);
		}
		/* 3. Load/Store Register Offset (0101) */
		else if ((op & 0xF000U) == 0x5000U)
		{
			uint8_t sub = (uint8_t)((op >> 9) & 7U);
			uint8_t rm = (uint8_t)((op >> 6) & 7U);
			uint8_t rn = (uint8_t)((op >> 3) & 7U);
			uint8_t rt = (uint8_t)(op & 7U);
			uint32_t addr = s_vm.R[rn] + s_vm.R[rm];

			switch (sub)
			{
				case 0: VM_Write32(addr, s_vm.R[rt]); break;
				case 1: VM_Write16(addr, (uint16_t)s_vm.R[rt]); break;
				case 2: VM_Write8(addr, (uint8_t)s_vm.R[rt]); break;
				case 3: s_vm.R[rt] = (uint32_t)(int32_t)(int8_t)VM_Read8(addr); break;
				case 4: s_vm.R[rt] = VM_Read32(addr); break;
				case 5: s_vm.R[rt] = (uint32_t)VM_Read16(addr); break;
				case 6: s_vm.R[rt] = (uint32_t)VM_Read8(addr); break;
				default: s_vm.R[rt] = (uint32_t)(int32_t)(int16_t)VM_Read16(addr); break;
			}
		}
		/* 4. Load/Store Word/Byte/Halfword Immediate & SP-relative (011xx, 100xx) */
		else if (top5 >= 0x0CU && top5 <= 0x13U)
		{
			if (top5 <= 0x11U)
			{
				uint8_t imm5 = (uint8_t)((op >> 6) & 0x1FU);
				uint8_t rn = (uint8_t)((op >> 3) & 7U);
				uint8_t rt = (uint8_t)(op & 7U);

				if (top5 == 0x0CU)      VM_Write32(s_vm.R[rn] + ((uint32_t)imm5 << 2), s_vm.R[rt]);
				else if (top5 == 0x0DU) s_vm.R[rt] = VM_Read32(s_vm.R[rn] + ((uint32_t)imm5 << 2));
				else if (top5 == 0x0EU) VM_Write8(s_vm.R[rn] + imm5, (uint8_t)s_vm.R[rt]);
				else if (top5 == 0x0FU) s_vm.R[rt] = (uint32_t)VM_Read8(s_vm.R[rn] + imm5);
				else if (top5 == 0x10U) VM_Write16(s_vm.R[rn] + ((uint32_t)imm5 << 1), (uint16_t)s_vm.R[rt]);
				else                    s_vm.R[rt] = (uint32_t)VM_Read16(s_vm.R[rn] + ((uint32_t)imm5 << 1));
			}
			else if (top5 == 0x12U)			/* STR Rt, [SP, #imm8*4] */
			{
				uint8_t rt = (uint8_t)((op >> 8) & 7U);
				VM_Write32(s_vm.R[13] + (((uint32_t)(op & 0xFFU)) << 2), s_vm.R[rt]);
			}
			else							/* LDR Rt, [SP, #imm8*4] */
			{
				uint8_t rt = (uint8_t)((op >> 8) & 7U);
				s_vm.R[rt] = VM_Read32(s_vm.R[13] + (((uint32_t)(op & 0xFFU)) << 2));
			}
		}
		/* 5. ADR / ADD SP (1010x) */
		else if (top5 == 0x14U)				/* ADR Rd, [PC, #imm8*4] */
		{
			uint8_t rd = (uint8_t)((op >> 8) & 7U);
			s_vm.R[rd] = ((pc + 4U) & ~3UL) + (((uint32_t)(op & 0xFFU)) << 2);
		}
		else if (top5 == 0x15U)				/* ADD Rd, SP, #imm8*4 */
		{
			uint8_t rd = (uint8_t)((op >> 8) & 7U);
			s_vm.R[rd] = s_vm.R[13] + (((uint32_t)(op & 0xFFU)) << 2);
		}
		/* 6. Miscellaneous 16-bit (1011) */
		else if ((op & 0xF000U) == 0xB000U)
		{
			if ((op & 0xFF00U) == 0xB000U)	/* ADD/SUB SP, #imm7*4 */
			{
				uint32_t imm = ((uint32_t)(op & 0x7FU)) << 2;
				if (op & 0x0080U) s_vm.R[13] -= imm;
				else              s_vm.R[13] += imm;
			}
			else if ((op & 0xFF00U) == 0xB200U)	/* SXTH / SXTB / UXTH / UXTB */
			{
				uint8_t sub = (uint8_t)((op >> 6) & 3U);
				uint8_t rm = (uint8_t)((op >> 3) & 7U);
				uint8_t rd = (uint8_t)(op & 7U);
				uint32_t v = s_vm.R[rm];

				if (sub == 0U)      s_vm.R[rd] = (uint32_t)(int32_t)(int16_t)v;
				else if (sub == 1U) s_vm.R[rd] = (uint32_t)(int32_t)(int8_t)v;
				else if (sub == 2U) s_vm.R[rd] = v & 0xFFFFUL;
				else                s_vm.R[rd] = v & 0xFFUL;
			}
			else if ((op & 0xFF00U) == 0xBA00U)	/* REV / REV16 / REVSH */
			{
				uint8_t sub = (uint8_t)((op >> 6) & 3U);
				uint8_t rm = (uint8_t)((op >> 3) & 7U);
				uint8_t rd = (uint8_t)(op & 7U);
				uint32_t v = s_vm.R[rm];

				if (sub == 0U)
				{
					s_vm.R[rd] = ((v & 0xFFUL) << 24) | ((v & 0xFF00UL) << 8) |
								 ((v >> 8) & 0xFF00UL) | ((v >> 24) & 0xFFUL);
				}
				else if (sub == 1U)
				{
					s_vm.R[rd] = ((v & 0x00FF00FFUL) << 8) | ((v >> 8) & 0x00FF00FFUL);
				}
				else
				{
					uint16_t lo = (uint16_t)(((v & 0xFFUL) << 8) | ((v >> 8) & 0xFFUL));
					s_vm.R[rd] = (uint32_t)(int32_t)(int16_t)lo;
				}
			}
			else if ((op & 0xFE00U) == 0xB400U)	/* PUSH {reglist, LR} */
			{
				uint8_t list = (uint8_t)(op & 0xFFU);
				int8_t r;
				if (op & 0x0100U)
				{
					s_vm.R[13] -= 4U;
					VM_Write32(s_vm.R[13], s_vm.R[14]);
				}
				for (r = 7; r >= 0; r--)
				{
					if ((list >> r) & 1U)
					{
						s_vm.R[13] -= 4U;
						VM_Write32(s_vm.R[13], s_vm.R[r]);
					}
				}
			}
			else if ((op & 0xFE00U) == 0xBC00U)	/* POP {reglist, PC} */
			{
				uint8_t list = (uint8_t)(op & 0xFFU);
				uint8_t r;
				for (r = 0; r < 8U; r++)
				{
					if ((list >> r) & 1U)
					{
						s_vm.R[r] = VM_Read32(s_vm.R[13]);
						s_vm.R[13] += 4U;
					}
				}
				if (op & 0x0100U)
				{
					uint32_t retAddr = VM_Read32(s_vm.R[13]);
					s_vm.R[13] += 4U;
					s_vm.R[15] = retAddr & ~1UL;
				}
			}
			/* NOP / CPS / HINT 忽略即可 */
		}
		/* 7. STMIA / LDMIA (1100x) */
		else if (top5 == 0x18U)				/* STMIA Rn!, {reglist} */
		{
			uint8_t rn = (uint8_t)((op >> 8) & 7U);
			uint8_t list = (uint8_t)(op & 0xFFU);
			uint32_t addr = s_vm.R[rn];
			uint8_t r;
			for (r = 0; r < 8U; r++)
			{
				if ((list >> r) & 1U)
				{
					VM_Write32(addr, s_vm.R[r]);
					addr += 4U;
				}
			}
			s_vm.R[rn] = addr;
		}
		else if (top5 == 0x19U)				/* LDMIA Rn(!), {reglist} */
		{
			uint8_t rn = (uint8_t)((op >> 8) & 7U);
			uint8_t list = (uint8_t)(op & 0xFFU);
			uint32_t addr = s_vm.R[rn];
			uint8_t r;
			for (r = 0; r < 8U; r++)
			{
				if ((list >> r) & 1U)
				{
					s_vm.R[r] = VM_Read32(addr);
					addr += 4U;
				}
			}
			if (((list >> rn) & 1U) == 0U)
			{
				s_vm.R[rn] = addr;
			}
		}
		/* 8. Conditional Branch / SVC (1101) */
		else if ((op & 0xF000U) == 0xD000U)
		{
			uint8_t cond = (uint8_t)((op >> 8) & 0x0FU);
			if (cond == 0x0FU)				/* SVC #imm8 -> OS 系统调用 */
			{
				VM_HandleSVC((uint8_t)(op & 0xFFU));
			}
			else if (cond != 0x0EU)
			{
				if (VM_CheckCond(cond))
				{
					int32_t off = (int32_t)(int8_t)(op & 0xFFU) << 1;
					s_vm.R[15] = (uint32_t)((int32_t)(pc + 4U) + off);
				}
			}
		}
		/* 9. Unconditional Branch (11100) */
		else if (top5 == 0x1CU)
		{
			int32_t off = (int32_t)(op & 0x07FFU);
			if (off & 0x0400) off |= (int32_t)0xFFFFF800UL;
			s_vm.R[15] = (uint32_t)((int32_t)(pc + 4U) + (off << 1));
		}
		/* 10. 32-bit BL (11110... 11111...) */
		else if (top5 == 0x1EU)
		{
			uint16_t hw2 = VM_Read16(pc + 2U);
			s_vm.R[15] = pc + 4U;

			if ((hw2 & 0xD000U) == 0xD000U)	/* BL label */
			{
				uint32_t S = (uint32_t)((op >> 10) & 1U);
				uint32_t imm10 = (uint32_t)(op & 0x03FFU);
				uint32_t J1 = (uint32_t)((hw2 >> 13) & 1U);
				uint32_t J2 = (uint32_t)((hw2 >> 11) & 1U);
				uint32_t imm11 = (uint32_t)(hw2 & 0x07FFU);
				uint32_t I1 = (J1 ^ S) ^ 1U;
				uint32_t I2 = (J2 ^ S) ^ 1U;
				int32_t imm32 = (int32_t)((S << 24) | (I1 << 23) | (I2 << 22) |
										  (imm10 << 12) | (imm11 << 1));
				if (S) imm32 |= (int32_t)0xFE000000UL;

				s_vm.R[14] = (pc + 4U) | 1U;
				s_vm.R[15] = (uint32_t)((int32_t)(pc + 4U) + imm32);
			}
			/* 其他 32-bit 系统指令 (MRS/MSR/DSB/ISB) 当作 NOP */
		}
		else
		{
			return VM_ERR_BAD_INSTR;
		}
	}

	return s_vm.fault;
}
