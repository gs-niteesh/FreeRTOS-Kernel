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
 * Mapped in the kernel root (U=0):
 *   - kernel text (privileged_functions) and user text, R-X,
 *   - rodata, R--,
 *   - data/bss/stacks, RW-,
 *   - the mtime page, read by vPortSetupTimerInterrupt(),
 *   - configKERNEL_DEVICE_REGIONS, the application's list of device memory
 *     the kernel side touches, e.g. { { UART_BASE, 0x100 } }.
 * A task root starts as a copy of the kernel root and maps user text, rodata,
 * its stack and its regions again with U=1.  Subtrees it does not change stay
 * shared with the kernel root.
 *
 * The one exception to virtual == physical: in task roots the page holding
 * ullPortPrivilegeFlag maps to an all-zero page.  The flag thus reads 1 only
 * through the kernel root, i.e. only in S-mode, which is how the MPU wrappers
 * tell privileged callers from unprivileged ones.
 *
 * The linker script provides page-aligned __kernel_text_*, __user_text_*,
 * __rodata_* and __kernel_data_* symbols.
 */

/* Defining MPU_WRAPPERS_INCLUDED_FROM_API_FILE prevents task.h from redefining
 * all the API functions to use the MPU wrappers. */
#define MPU_WRAPPERS_INCLUDED_FROM_API_FILE

#include "FreeRTOS.h"
#include "task.h"
#include "portMMU.h"

#undef MPU_WRAPPERS_INCLUDED_FROM_API_FILE

#define portSATP_MODE_SV39      ( 8ULL << 60 )
#define portSATP_PPN_MASK       ( ( 1ULL << 44 ) - 1 )
#define portPTE_PPN_SHIFT       10
#define portPAGE_SHIFT          12
#define portVPN_BITS            9
#define portPTES_PER_TABLE      512

/* RSW bit on a non-leaf entry of a task root: the table it points to belongs
 * to the kernel root and must be copied before it is changed. */
#define portPTE_SHARED          ( 1UL << 8 )

#define portPTE_TABLE( pxTable )    ( ( ( ( uintptr_t ) ( pxTable ) >> portPAGE_SHIFT ) << portPTE_PPN_SHIFT ) | portPTE_V )
#define portPTE_ADDRESS( ullPte )   ( ( uintptr_t ) ( ( ( ullPte ) >> portPTE_PPN_SHIFT ) << portPAGE_SHIFT ) )
#define portSATP_ROOT( ullSatp )    ( ( uint64_t * ) ( ( ( ullSatp ) & portSATP_PPN_MASK ) << portPAGE_SHIFT ) )
#define portIS_PAGE_ALIGNED( x )    ( ( ( uintptr_t ) ( x ) & ( portPAGE_SIZE - 1 ) ) == 0 )

extern char __kernel_text_start__[], __kernel_text_end__[];
extern char __user_text_start__[], __user_text_end__[];
extern char __rodata_start__[], __rodata_end__[];
extern char __kernel_data_start__[], __kernel_data_end__[];

static uint64_t ullPageTablePool[ configPAGE_TABLE_POOL_SIZE ][ portPTES_PER_TABLE ] __attribute__( ( aligned( portPAGE_SIZE ) ) );
static size_t uxPageTablesUsed = 0;

static uint64_t * pxKernelRootTable = NULL;
uint64_t ullPortKernelSatp = 0;

/* Whole pages, so remapping the flag's page hides nothing else. */
const uint64_t ullPortPrivilegeFlag[ portPTES_PER_TABLE ] __attribute__( ( aligned( portPAGE_SIZE ), section( ".rodata.ullPortPrivilegeFlag" ) ) ) = { 1 };
static const uint64_t ullZeroPage[ portPTES_PER_TABLE ] __attribute__( ( aligned( portPAGE_SIZE ), section( ".rodata.ullZeroPage" ) ) ) = { 0 };
/*-----------------------------------------------------------*/

static uint64_t * prvAllocatePageTable( void )
{
    uint64_t * pxTable;

    /* Tasks may be created concurrently once the scheduler runs. */
    taskENTER_CRITICAL();
    {
        configASSERT( uxPageTablesUsed < configPAGE_TABLE_POOL_SIZE );
        pxTable = ullPageTablePool[ uxPageTablesUsed++ ];
    }
    taskEXIT_CRITICAL();

    /* .bss, so already zero (all entries invalid). */
    return pxTable;
}
/*-----------------------------------------------------------*/

/* Maps [uxStart, uxEnd) to physical memory starting at uxPhysical. */
static void prvMapRangeTo( uint64_t * pxRootTable,
                           uintptr_t uxStart,
                           uintptr_t uxEnd,
                           uintptr_t uxPhysical,
                           uint64_t ullFlags )
{
    uintptr_t uxAddress;
    uint64_t * pxTable;
    uint64_t * pxEntry;
    uint64_t * pxCopy;
    int iLevel, i;

    uxPhysical -= uxStart & ( portPAGE_SIZE - 1 );
    uxStart &= ~( portPAGE_SIZE - 1 );
    uxEnd = ( uxEnd + portPAGE_SIZE - 1 ) & ~( portPAGE_SIZE - 1 );

    for( uxAddress = uxStart; uxAddress < uxEnd; uxAddress += portPAGE_SIZE, uxPhysical += portPAGE_SIZE )
    {
        pxTable = pxRootTable;

        for( iLevel = 2; iLevel > 0; iLevel-- )
        {
            pxEntry = &pxTable[ ( uxAddress >> ( portPAGE_SHIFT + ( iLevel * portVPN_BITS ) ) ) & ( portPTES_PER_TABLE - 1 ) ];

            if( ( *pxEntry & portPTE_V ) == 0 )
            {
                *pxEntry = portPTE_TABLE( prvAllocatePageTable() );
            }
            else if( ( *pxEntry & portPTE_SHARED ) != 0 )
            {
                pxCopy = prvAllocatePageTable();

                for( i = 0; i < portPTES_PER_TABLE; i++ )
                {
                    pxCopy[ i ] = ( ( uint64_t * ) portPTE_ADDRESS( *pxEntry ) )[ i ];

                    if( ( iLevel == 2 ) && ( ( pxCopy[ i ] & portPTE_V ) != 0 ) )
                    {
                        pxCopy[ i ] |= portPTE_SHARED;
                    }
                }

                *pxEntry = portPTE_TABLE( pxCopy );
            }

            pxTable = ( uint64_t * ) portPTE_ADDRESS( *pxEntry );
        }

        pxTable[ ( uxAddress >> portPAGE_SHIFT ) & ( portPTES_PER_TABLE - 1 ) ] =
            ( ( uxPhysical >> portPAGE_SHIFT ) << portPTE_PPN_SHIFT ) | ullFlags | portPTE_V | portPTE_A | portPTE_D;
    }
}
/*-----------------------------------------------------------*/

static void prvMapRange( uint64_t * pxRootTable,
                         uintptr_t uxStart,
                         uintptr_t uxEnd,
                         uint64_t ullFlags )
{
    prvMapRangeTo( pxRootTable, uxStart, uxEnd, uxStart, ullFlags );
}
/*-----------------------------------------------------------*/

static void prvBuildKernelRoot( void )
{
    #ifdef configKERNEL_DEVICE_REGIONS
        static const PortDeviceRegion_t xDeviceRegions[] = configKERNEL_DEVICE_REGIONS;
        size_t i;
    #endif

    if( pxKernelRootTable != NULL )
    {
        return;
    }

    pxKernelRootTable = prvAllocatePageTable();

    prvMapRange( pxKernelRootTable, ( uintptr_t ) __kernel_text_start__, ( uintptr_t ) __kernel_text_end__, portPTE_R | portPTE_X );
    prvMapRange( pxKernelRootTable, ( uintptr_t ) __user_text_start__, ( uintptr_t ) __user_text_end__, portPTE_R | portPTE_X );
    prvMapRange( pxKernelRootTable, ( uintptr_t ) __rodata_start__, ( uintptr_t ) __rodata_end__, portPTE_R );
    prvMapRange( pxKernelRootTable, ( uintptr_t ) __kernel_data_start__, ( uintptr_t ) __kernel_data_end__, portPTE_R | portPTE_W );
    prvMapRange( pxKernelRootTable, configMTIME_BASE_ADDRESS, configMTIME_BASE_ADDRESS + sizeof( uint64_t ), portPTE_R );

    #ifdef configKERNEL_DEVICE_REGIONS
        for( i = 0; i < ( sizeof( xDeviceRegions ) / sizeof( xDeviceRegions[ 0 ] ) ); i++ )
        {
            prvMapRange( pxKernelRootTable, xDeviceRegions[ i ].uxBase, xDeviceRegions[ i ].uxBase + xDeviceRegions[ i ].uxSize, portPTE_R | portPTE_W );
        }
    #endif

    ullPortKernelSatp = portSATP_MODE_SV39 | ( ( uintptr_t ) pxKernelRootTable >> portPAGE_SHIFT );
}
/*-----------------------------------------------------------*/

void vPortEnableKernelMMU( void )
{
    prvBuildKernelRoot();

    /* No ASID yet.  The sfence orders the page-table stores above before
     * translation starts. */
    __asm volatile ( "sfence.vma" ::: "memory" );
    __asm volatile ( "csrw satp, %0" ::"r" ( ullPortKernelSatp ) : "memory" );
    __asm volatile ( "sfence.vma" ::: "memory" );
}
/*-----------------------------------------------------------*/

uint64_t ullPortCreateTaskRoot( const xMPU_SETTINGS * xMPUSettings )
{
    uint64_t * pxRootTable;
    uint64_t ullPermissions;
    uintptr_t uxBase;
    size_t uxLength;
    int i;

    /* Tasks are normally created before the scheduler starts. */
    prvBuildKernelRoot();

    configASSERT( portIS_PAGE_ALIGNED( xMPUSettings->pxStackStart ) );
    configASSERT( portIS_PAGE_ALIGNED( xMPUSettings->uxStackBytes ) );

    pxRootTable = prvAllocatePageTable();

    for( i = 0; i < portPTES_PER_TABLE; i++ )
    {
        pxRootTable[ i ] = pxKernelRootTable[ i ];

        if( ( pxRootTable[ i ] & portPTE_V ) != 0 )
        {
            pxRootTable[ i ] |= portPTE_SHARED;
        }
    }

    prvMapRange( pxRootTable, ( uintptr_t ) __user_text_start__, ( uintptr_t ) __user_text_end__, portPTE_U | portPTE_R | portPTE_X );
    prvMapRange( pxRootTable, ( uintptr_t ) __rodata_start__, ( uintptr_t ) __rodata_end__, portPTE_U | portPTE_R );
    prvMapRangeTo( pxRootTable, ( uintptr_t ) ullPortPrivilegeFlag, ( uintptr_t ) ullPortPrivilegeFlag + portPAGE_SIZE, ( uintptr_t ) ullZeroPage, portPTE_U | portPTE_R );
    prvMapRange( pxRootTable, ( uintptr_t ) xMPUSettings->pxStackStart, ( uintptr_t ) xMPUSettings->pxStackStart + xMPUSettings->uxStackBytes, portPTE_U | portPTE_R | portPTE_W );

    if( xMPUSettings->pxRegions != NULL )
    {
        for( i = 0; i < portNUM_CONFIGURABLE_REGIONS; i++ )
        {
            uxBase = ( uintptr_t ) xMPUSettings->pxRegions[ i ].pvBaseAddress;
            uxLength = xMPUSettings->pxRegions[ i ].ulLengthInBytes;
            ullPermissions = xMPUSettings->pxRegions[ i ].ulParameters & ( portPTE_R | portPTE_W | portPTE_X );

            if( uxLength > 0 )
            {
                configASSERT( portIS_PAGE_ALIGNED( uxBase ) && portIS_PAGE_ALIGNED( uxLength ) );
                configASSERT( ( ullPermissions & portPTE_R ) != 0 );
                prvMapRange( pxRootTable, uxBase, uxBase + uxLength, portPTE_U | ullPermissions );
            }
        }
    }

    return portSATP_MODE_SV39 | ( ( uintptr_t ) pxRootTable >> portPAGE_SHIFT );
}
/*-----------------------------------------------------------*/

BaseType_t xPortIsUserAccessible( uint64_t ullSatp,
                                  uintptr_t uxStart,
                                  size_t uxLength,
                                  uint64_t ullPermissions )
{
    uintptr_t uxAddress, uxEnd;
    uint64_t * pxTable;
    uint64_t ullEntry = 0;
    int iLevel;

    if( ( uxLength == 0 ) || ( uxStart + uxLength < uxStart ) )
    {
        return pdFALSE;
    }

    uxEnd = uxStart + uxLength;

    for( uxAddress = uxStart & ~( portPAGE_SIZE - 1 ); uxAddress < uxEnd; uxAddress += portPAGE_SIZE )
    {
        pxTable = portSATP_ROOT( ullSatp );

        for( iLevel = 2; iLevel >= 0; iLevel-- )
        {
            ullEntry = pxTable[ ( uxAddress >> ( portPAGE_SHIFT + ( iLevel * portVPN_BITS ) ) ) & ( portPTES_PER_TABLE - 1 ) ];

            if( ( ullEntry & portPTE_V ) == 0 )
            {
                return pdFALSE;
            }

            pxTable = ( uint64_t * ) portPTE_ADDRESS( ullEntry );
        }

        if( ( ( ullEntry & portPTE_U ) == 0 ) || ( ( ullEntry & ullPermissions ) != ullPermissions ) )
        {
            return pdFALSE;
        }
    }

    return pdTRUE;
}
/*-----------------------------------------------------------*/
