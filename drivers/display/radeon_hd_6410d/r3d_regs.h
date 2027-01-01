/* Radeon HD 6410D (Sumo2, Evergreen family) 3D engine numbers.
 *
 * Only the values the code names, taken from the Linux 6.12 radeon driver:
 * evergreend.h, evergreen.c (Sumo2 limits), r600d.h (the finish signal),
 * radeon_reg.h and radeon_ucode.h. Drawing values are from Linux 3.10:
 * evergreend.h and radeon_blit_common.h.
 * Start-up values that need no name are in r3d_tables.h.
 *
 * Copyright 2010 Advanced Micro Devices, Inc.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
 * THE COPYRIGHT HOLDER(S) OR AUTHOR(S) BE LIABLE FOR ANY CLAIM, DAMAGES OR
 * OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE,
 * ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR
 * OTHER DEALINGS IN THE SOFTWARE.
 */
#ifndef WHP_R3D_REGS_H
#define WHP_R3D_REGS_H

/* Registers, as byte offsets into the register window. */
#define R3D_CONFIG_MEMSIZE              0x5428u /* bytes on this chip */
#define R3D_CP_DEBUG                    0xC1FCu
#define R3D_CP_ME_CNTL                  0x86D8u
#define R3D_CP_ME_RAM_DATA              0xC160u
#define R3D_CP_ME_RAM_RADDR             0xC158u
#define R3D_CP_ME_RAM_WADDR             0xC15Cu
#define R3D_CP_PFP_UCODE_ADDR           0xC150u
#define R3D_CP_PFP_UCODE_DATA           0xC154u
#define R3D_CP_RB_BASE                  0xC100u
#define R3D_CP_RB_CNTL                  0xC104u
#define R3D_CP_RB_RPTR                  0x8700u
#define R3D_CP_RB_RPTR_ADDR             0xC10Cu
#define R3D_CP_RB_RPTR_ADDR_HI          0xC110u
#define R3D_CP_RB_RPTR_WR               0xC108u
#define R3D_CP_RB_WPTR                  0xC114u
#define R3D_CP_RB_WPTR_DELAY            0x8704u
#define R3D_CP_SEM_INCOMPLETE_TIMER_CNTL 0x85C8u
#define R3D_CP_SEM_WAIT_TIMER           0x85BCu
#define R3D_GRBM_SOFT_RESET             0x8020u
#define R3D_GRBM_STATUS                 0x8010u
#define R3D_HDP_MEM_COHERENCY_FLUSH     0x5480u
#define R3D_HDP_SURFACE_FIRST           0x2C14u /* 32 surfaces, 5 registers */
#define R3D_HDP_SURFACE_STEP            0x18u   /* each */
#define R3D_MC_VM_FB_LOCATION           0x2024u /* 16 MB units: top, base */
#define R3D_MM_DATA                     0x0004u /* reaches any register, */
#define R3D_MM_INDEX                    0x0000u /* once its offset is here */
#define R3D_RLC_CLEAR_STATE_BASE        0x3F20u
#define R3D_RLC_CNTL                    0x3F00u
#define R3D_RLC_HB_CNTL                 0x3F0Cu
#define R3D_RLC_HB_WPTR_LSB_ADDR        0x3F14u
#define R3D_RLC_HB_WPTR_MSB_ADDR        0x3F18u
#define R3D_RLC_MC_CNTL                 0x3F44u
#define R3D_RLC_SAVE_RESTORE_BASE       0x3F10u
#define R3D_RLC_UCODE_ADDR              0x3F2Cu
#define R3D_RLC_UCODE_CNTL              0x3F48u
#define R3D_RLC_UCODE_DATA              0x3F30u
#define R3D_SCRATCH_ADDR                0x8544u
#define R3D_SCRATCH_REG0                0x8500u
#define R3D_SCRATCH_UMSK                0x8540u
#define R3D_VGT_PRIMITIVE_TYPE          0x8958u
#define R3D_VM_CONTEXT0_CNTL            0x1410u /* bit 0: page tables in use */

/* Shader constant buffer sizes, for the five shader kinds. */
#define R3D_SQ_CONST_SIZES_A            0x28140u
#define R3D_SQ_CONST_SIZES_A_END        0x28200u
#define R3D_SQ_CONST_SIZES_B            0x28F80u
#define R3D_SQ_CONST_SIZES_B_END        0x29000u

/* Context registers: set only through the ring. */
#define R3D_CB_COLOR0_BASE              0x28C60u /* the target, 15 registers */
#define R3D_PA_SC_GENERIC_SCISSOR_TL    0x28240u
#define R3D_PA_SC_SCREEN_SCISSOR_TL     0x28030u
#define R3D_PA_SC_WINDOW_SCISSOR_TL     0x28204u
#define R3D_SQ_PGM_START_PS             0x28840u
#define R3D_SQ_PGM_START_VS             0x2885Cu

/* Register values. */
#define R3D_CP_DEBUG_START      ((1uL << 27) | (1uL << 28))
#define R3D_CP_HALT             ((1uL << 28) | (1uL << 26)) /* both parts */
#define R3D_CP_RUN              0xFFuL
#define R3D_RB_NO_UPDATE        (1uL << 27)
#define R3D_RB_RPTR_WR_ENA      (1uL << 31)
#define R3D_RLC_RUN             ((1uL << 0) | (1uL << 7) | (1uL << 8))
#define R3D_RLC_CLEAR_STATE_END 1uL
#define R3D_SOFT_RESET_FOR_CP   ((1uL << 0) | (1uL << 5) | (1uL << 8) | \
                                 (1uL << 9) | (1uL << 10) | (1uL << 14))

/* Command packets (PM4). A type 3 count is the body length minus one. */
#define R3D_PACKET_PAD          0x80000000uL
#define R3D_PACKET3(op, count)  (0xC0000000uL | ((uint32_t)(count) << 16) | \
                                 ((uint32_t)(op) << 8))
#define R3D_OP_DRAW_INDEX_AUTO  0x2Du
#define R3D_OP_EVENT_WRITE_EOP  0x47u
#define R3D_OP_INDEX_TYPE       0x2Au
#define R3D_OP_ME_INITIALIZE    0x44u
#define R3D_OP_NUM_INSTANCES    0x2Fu
#define R3D_OP_PREAMBLE         0x4Au /* marks the defaults */
#define R3D_OP_SET_CONFIG_REG   0x68u
#define R3D_OP_SET_CONTEXT_REG  0x69u
#define R3D_OP_SET_RESOURCE     0x6Du
#define R3D_OP_SURFACE_SYNC     0x43u
#define R3D_ME_DEVICE_ID_1      (1uL << 16)
#define R3D_CONFIG_REG_START    0x8000u
#define R3D_CONFIG_REG_END      0xAC00u
#define R3D_CONTEXT_REG_START   0x28000u

/* SURFACE_SYNC: which caches to empty. */
#define R3D_SYNC_ALL            (1uL << 20)
#define R3D_SYNC_COLOR          (1uL << 25) /* drawn pixels */
#define R3D_SYNC_SHADERS        (1uL << 27)
#define R3D_SYNC_TARGET_0       (1uL << 6)
#define R3D_SYNC_TEXTURES       (1uL << 23) /* corners too, on this chip */
#define R3D_SYNC_VERTICES       (1uL << 24)

/* EVENT_WRITE_EOP: once all drawing is in memory, write one word there. */
#define R3D_EOP_FLUSH_ALL       ((5uL << 8) | 0x14uL)
#define R3D_EOP_ONE_WORD        (1uL << 29) /* and raise no interrupt */

/* Drawing. */
#define R3D_COLOR_8888          0x1AuL      /* same number for a source picture */
#define R3D_LAYOUT_1D_TILED     2uL
#define R3D_PRIMITIVE_RECTANGLE 0x11uL
#define R3D_DRAW_COUNTED        2uL         /* corners 0, 1, 2; no index list */

/* Sumo2 limits and firmware sizes, the latter in 32-bit words. */
#define R3D_HW_CONTEXTS         4u
#define R3D_ME_WORDS            1376u
#define R3D_PFP_WORDS           1120u
#define R3D_RLC_WORDS           768u

#endif
