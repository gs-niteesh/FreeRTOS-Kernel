/*
 * FreeRTOS Kernel V11.3.3
 * Copyright (C) 2021 Amazon.com, Inc. or its affiliates. All Rights Reserved.
 *
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of
 * this software and associated documentation files (the "Software"), to deal in
 * the Software without restriction, including without limitation the rights to
 * use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
 * the Software, and to permit persons to whom the Software is furnished to do so,
 * subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
 * FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
 * COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
 * IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
 * CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 * https://www.FreeRTOS.org
 * https://github.com/FreeRTOS
 *
 */

/*
 * Shared by the port's C and assembly code and the M-mode shim; must stay
 * assembly safe.
 *
 * ecall ABI: a7 = service, a0 = argument.
 *   SET_TIMER : S -> M only.  mtimecmp = a0, clears STIP (S cannot).
 *   YIELD     : from S lands in the shim, which raises SSIP; from U it is
 *               delegated to the S-mode trap handler.
 * Service numbers are above the MPU syscall numbers (0..NUM_SYSTEM_CALLS-1).
 */

#ifndef PORT_ARCH_H
#define PORT_ARCH_H

#define portECALL_SHIM_SET_TIMER    0x100
#define portECALL_YIELD             0x101

#define portSSTATUS_SIE             0x002
#define portSSTATUS_SPIE            0x020
#define portSSTATUS_SPP             0x100

#define portSIP_SSIP                0x002
#define portSIP_STIP                0x020
#define portSIP_SEIP                0x200
#define portMIE_MTIE                0x080

#define portSCAUSE_SSI              1
#define portSCAUSE_STI              5
#define portSCAUSE_SEI              9

#define portSCAUSE_ECALL_U          8

/*
 * Trap frame, in words.  xN lives at word N + 1, so the frame also holds the
 * interrupted sp, gp and tp: U-mode values cannot be trusted or reused by the
 * kernel.  34 words keeps the frame a multiple of 16 bytes.
 */
#define portFRAME_EPC               0
#define portFRAME_STATUS            1
#define portFRAME_X( n )            ( ( n ) + 1 )
#define portFRAME_CRITICAL_NESTING  33
#define portFRAME_WORDS             34

/* Offsets of xMPUSettings.pxKernelStackTop and .ullSatp in the TCB:
 * xMPUSettings is the second TCB member, after pxTopOfStack. */
#define portTCB_KERNEL_STACK_TOP_OFFSET    8
#define portTCB_SATP_OFFSET                16
#define portTCB_SYSTEM_CALL_SP_OFFSET      24
#define portTCB_SYSTEM_CALL_RA_OFFSET      32
#define portTCB_SYSTEM_CALL_PC_OFFSET      40

#endif /* PORT_ARCH_H */
