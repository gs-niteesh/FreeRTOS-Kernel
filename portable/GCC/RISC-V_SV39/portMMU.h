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
 * Sv39 page tables for the RISC-V_SV39 port.  Single address space:
 * virtual == physical (except the privilege flag page, see portMMU.c).  Only 4 KiB leaves are used and only the
 * pages that are actually needed are mapped.  Page-table pages come from a
 * static pool (configPAGE_TABLE_POOL_SIZE pages) and are never freed, not even
 * when a task is deleted.
 *
 * S-mode always runs on the kernel root, which maps everything with U=0.  An
 * unprivileged task's root is only live while that task runs in U-mode.
 */

#ifndef PORT_MMU_H
#define PORT_MMU_H

#include <stdint.h>

#ifndef configPAGE_TABLE_POOL_SIZE
    #define configPAGE_TABLE_POOL_SIZE    16
#endif

#define portPAGE_SIZE      4096UL

/* PTE bits.  A and D are always set: hardware A/D updating is not assumed. */
#define portPTE_V          ( 1UL << 0 )
#define portPTE_R          ( 1UL << 1 )
#define portPTE_W          ( 1UL << 2 )
#define portPTE_X          ( 1UL << 3 )
#define portPTE_U          ( 1UL << 4 )
#define portPTE_G          ( 1UL << 5 )
#define portPTE_A          ( 1UL << 6 )
#define portPTE_D          ( 1UL << 7 )

typedef struct PortDeviceRegion
{
    uintptr_t uxBase;
    size_t uxSize;
} PortDeviceRegion_t;

/* satp value of the kernel root; read by the trap entry path. */
extern uint64_t ullPortKernelSatp;

/* Turns on Sv39 with the kernel root.  Called once, from xPortStartScheduler(). */
void vPortEnableKernelMMU( void );

/* Root for an unprivileged task: the kernel map plus the shared user code and
 * rodata, the task's stack and its regions with U=1.  Returns the satp value. */
uint64_t ullPortCreateTaskRoot( const xMPU_SETTINGS * xMPUSettings );

/* pdTRUE if every page of the buffer is mapped U=1 in the given root with at
 * least the PTE permissions in ullPermissions. */
BaseType_t xPortIsUserAccessible( uint64_t ullSatp,
                                  uintptr_t uxStart,
                                  size_t uxLength,
                                  uint64_t ullPermissions );

#endif /* PORT_MMU_H */
