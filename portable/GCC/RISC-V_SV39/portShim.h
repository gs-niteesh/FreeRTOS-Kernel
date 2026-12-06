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
 * Shared by the S-mode port and the M-mode shim; must stay assembly safe.
 *
 * ecall ABI: a7 = service, a0 = argument.
 *   SET_TIMER : S -> M only.  mtimecmp = a0, clears STIP (S cannot).
 *   YIELD     : from S lands in the shim, which raises SSIP; from U it is
 *               delegated to the S-mode trap handler.
 * Service numbers are above the MPU syscall numbers (0..NUM_SYSTEM_CALLS-1).
 */

#ifndef PORT_SHIM_H
#define PORT_SHIM_H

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

#endif /* PORT_SHIM_H */
