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
 * Kernel identity map.  Mapped (all global, U=0):
 *   - the kernel image, from the linker script symbols below (R-X / R-- / RW-),
 *   - the mtime page, read by vPortSetupTimerInterrupt(),
 *   - configKERNEL_DEVICE_REGIONS, the application's list of device memory
 *     the kernel side touches, e.g. { { UART_BASE, 0x100 } }.
 * Anything else faults in S-mode.
 */

/* Defining MPU_WRAPPERS_INCLUDED_FROM_API_FILE prevents task.h from redefining
 * all the API functions to use the MPU wrappers. */
#define MPU_WRAPPERS_INCLUDED_FROM_API_FILE

#include "FreeRTOS.h"
#include "task.h"
#include "portMMU.h"

#undef MPU_WRAPPERS_INCLUDED_FROM_API_FILE

#define portSATP_MODE_SV39      ( 8ULL << 60 )
#define portPTE_PPN_SHIFT       10
#define portPAGE_SHIFT          12
#define portVPN_BITS            9
#define portPTES_PER_TABLE      512

extern char __kernel_text_start__[], __kernel_text_end__[];
extern char __kernel_rodata_start__[], __kernel_rodata_end__[];
extern char __kernel_data_start__[], __kernel_data_end__[];

static uint64_t ullPageTablePool[ configPAGE_TABLE_POOL_SIZE ][ portPTES_PER_TABLE ] __attribute__( ( aligned( portPAGE_SIZE ) ) );
static size_t uxPageTablesUsed = 0;

static uint64_t * pxKernelRootTable = NULL;
/*-----------------------------------------------------------*/

static uint64_t * prvAllocatePageTable( void )
{
    configASSERT( uxPageTablesUsed < configPAGE_TABLE_POOL_SIZE );

    /* .bss, so already zero (all entries invalid). */
    return ullPageTablePool[ uxPageTablesUsed++ ];
}
/*-----------------------------------------------------------*/

static void prvMapRange( uint64_t * pxRootTable,
                         uintptr_t uxStart,
                         uintptr_t uxEnd,
                         uint64_t ullFlags )
{
    uintptr_t uxAddress;
    uint64_t * pxTable;
    uint64_t * pxEntry;
    int iLevel;

    uxStart &= ~( portPAGE_SIZE - 1 );
    uxEnd = ( uxEnd + portPAGE_SIZE - 1 ) & ~( portPAGE_SIZE - 1 );

    for( uxAddress = uxStart; uxAddress < uxEnd; uxAddress += portPAGE_SIZE )
    {
        pxTable = pxRootTable;

        for( iLevel = 2; iLevel > 0; iLevel-- )
        {
            pxEntry = &pxTable[ ( uxAddress >> ( portPAGE_SHIFT + ( iLevel * portVPN_BITS ) ) ) & ( portPTES_PER_TABLE - 1 ) ];

            if( ( *pxEntry & portPTE_V ) == 0 )
            {
                *pxEntry = ( ( ( uintptr_t ) prvAllocatePageTable() >> portPAGE_SHIFT ) << portPTE_PPN_SHIFT ) | portPTE_V;
            }

            pxTable = ( uint64_t * ) ( ( *pxEntry >> portPTE_PPN_SHIFT ) << portPAGE_SHIFT );
        }

        pxTable[ ( uxAddress >> portPAGE_SHIFT ) & ( portPTES_PER_TABLE - 1 ) ] =
            ( ( uxAddress >> portPAGE_SHIFT ) << portPTE_PPN_SHIFT ) | ullFlags | portPTE_V | portPTE_A | portPTE_D;
    }
}
/*-----------------------------------------------------------*/

void vPortEnableKernelMMU( void )
{
    #ifdef configKERNEL_DEVICE_REGIONS
        static const PortDeviceRegion_t xDeviceRegions[] = configKERNEL_DEVICE_REGIONS;
        size_t i;
    #endif

    pxKernelRootTable = prvAllocatePageTable();

    prvMapRange( pxKernelRootTable, ( uintptr_t ) __kernel_text_start__, ( uintptr_t ) __kernel_text_end__, portPTE_R | portPTE_X | portPTE_G );
    prvMapRange( pxKernelRootTable, ( uintptr_t ) __kernel_rodata_start__, ( uintptr_t ) __kernel_rodata_end__, portPTE_R | portPTE_G );
    prvMapRange( pxKernelRootTable, ( uintptr_t ) __kernel_data_start__, ( uintptr_t ) __kernel_data_end__, portPTE_R | portPTE_W | portPTE_G );
    prvMapRange( pxKernelRootTable, configMTIME_BASE_ADDRESS, configMTIME_BASE_ADDRESS + sizeof( uint64_t ), portPTE_R | portPTE_G );

    #ifdef configKERNEL_DEVICE_REGIONS
        for( i = 0; i < ( sizeof( xDeviceRegions ) / sizeof( xDeviceRegions[ 0 ] ) ); i++ )
        {
            prvMapRange( pxKernelRootTable, xDeviceRegions[ i ].uxBase, xDeviceRegions[ i ].uxBase + xDeviceRegions[ i ].uxSize, portPTE_R | portPTE_W | portPTE_G );
        }
    #endif

    /* No ASID yet.  The sfence orders the page-table stores above before
     * translation starts. */
    __asm volatile ( "sfence.vma" ::: "memory" );
    __asm volatile ( "csrw satp, %0" ::"r" ( portSATP_MODE_SV39 | ( ( uintptr_t ) pxKernelRootTable >> portPAGE_SHIFT ) ) : "memory" );
    __asm volatile ( "sfence.vma" ::: "memory" );
}
/*-----------------------------------------------------------*/
