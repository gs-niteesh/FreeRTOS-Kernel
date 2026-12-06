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

/*-----------------------------------------------------------
 * Implementation of functions defined in portable.h for the RISC-V_SV39 port.
 *
 * The kernel runs in S-mode on top of the minimal M-mode shim in portMShim.S.
 *----------------------------------------------------------*/

/* Defining MPU_WRAPPERS_INCLUDED_FROM_API_FILE prevents task.h from redefining
 * all the API functions to use the MPU wrappers. */
#define MPU_WRAPPERS_INCLUDED_FROM_API_FILE

/* Scheduler includes. */
#include "FreeRTOS.h"
#include "task.h"
#include "portMMU.h"
#include "mpu_syscall_numbers.h"

#undef MPU_WRAPPERS_INCLUDED_FROM_API_FILE

/* Standard includes. */
#include "string.h"
#include <stddef.h>

#if ( configENABLE_ACCESS_CONTROL_LIST == 1 )
    #error "configENABLE_ACCESS_CONTROL_LIST is not supported yet by the RISC-V_SV39 port."
#endif

#ifndef configMTIME_BASE_ADDRESS
    #error "configMTIME_BASE_ADDRESS must be defined in FreeRTOSConfig.h."
#endif

/* Let the user override the pre-loading of the initial RA. */
#ifdef configTASK_RETURN_ADDRESS
    #define portTASK_RETURN_ADDRESS    configTASK_RETURN_ADDRESS
#else
    #define portTASK_RETURN_ADDRESS    0
#endif

/* The stack used by interrupt service routines.  Set configISR_STACK_SIZE_WORDS
 * to use a statically allocated array as the interrupt stack.  Alternative leave
 * configISR_STACK_SIZE_WORDS undefined and update the linker script so that a
 * linker variable names __freertos_irq_stack_top has the same value as the top
 * of the stack used by main.  Using the linker script method will repurpose the
 * stack that was used by main before the scheduler was started for use as the
 * interrupt stack after the scheduler has started. */
#ifdef configISR_STACK_SIZE_WORDS
static __attribute__( ( aligned( 16 ) ) ) StackType_t xISRStack[ configISR_STACK_SIZE_WORDS ] = { 0 };
const StackType_t xISRStackTop = ( StackType_t ) &( xISRStack[ configISR_STACK_SIZE_WORDS & ~portBYTE_ALIGNMENT_MASK ] );

/* Don't use 0xa5 as the stack fill bytes as that is used by the kernel for
 * the task stacks, and so will legitimately appear in many positions within
 * the ISR stack. */
    #define portISR_STACK_FILL_BYTE    0xee
#else
    extern const uint32_t __freertos_irq_stack_top[];
    const StackType_t xISRStackTop = ( StackType_t ) __freertos_irq_stack_top;
#endif

/*
 * Setup the timer to generate the tick interrupts.  The implementation in this
 * file is weak to allow application writers to change the timer used to
 * generate the tick interrupt.
 */
void vPortSetupTimerInterrupt( void ) __attribute__( ( weak ) );

/*-----------------------------------------------------------*/

/* Programmed into mtimecmp through the shim. */
uint64_t ullNextTime = 0ULL;
const uint64_t * pullNextTime = &ullNextTime;
const size_t uxTimerIncrementsForOneTick = ( size_t ) ( ( configCPU_CLOCK_HZ ) / ( configTICK_RATE_HZ ) );

/* Holds the critical nesting value - deliberately non-zero at start up to
 * ensure interrupts are not accidentally enabled before the scheduler starts. */
size_t xCriticalNesting = ( size_t ) 0xaaaaaaaa;
size_t * pxCriticalNesting = &xCriticalNesting;

static BaseType_t xSchedulerRunning PRIVILEGED_DATA = pdFALSE;

/* portTCB_KERNEL_STACK_TOP_OFFSET relies on xMPUSettings directly following
 * the pointer-sized pxTopOfStack, i.e. on xMPU_SETTINGS needing no padding. */
_Static_assert( _Alignof( xMPU_SETTINGS ) <= sizeof( StackType_t * ), "xMPU_SETTINGS alignment pads the TCB" );
_Static_assert( portTCB_KERNEL_STACK_TOP_OFFSET == sizeof( StackType_t * ) + offsetof( xMPU_SETTINGS, pxKernelStackTop ), "portTCB_KERNEL_STACK_TOP_OFFSET mismatch" );
_Static_assert( portTCB_SATP_OFFSET == sizeof( StackType_t * ) + offsetof( xMPU_SETTINGS, ullSatp ), "portTCB_SATP_OFFSET mismatch" );
_Static_assert( portTCB_SYSTEM_CALL_SP_OFFSET == sizeof( StackType_t * ) + offsetof( xMPU_SETTINGS, uxSystemCallSp ), "portTCB_SYSTEM_CALL_SP_OFFSET mismatch" );
_Static_assert( portTCB_SYSTEM_CALL_RA_OFFSET == sizeof( StackType_t * ) + offsetof( xMPU_SETTINGS, uxSystemCallRa ), "portTCB_SYSTEM_CALL_RA_OFFSET mismatch" );
_Static_assert( portTCB_SYSTEM_CALL_PC_OFFSET == sizeof( StackType_t * ) + offsetof( xMPU_SETTINGS, uxSystemCallPc ), "portTCB_SYSTEM_CALL_PC_OFFSET mismatch" );

#if ( INCLUDE_vTaskDelete != 1 )
    #error "The RISC-V_SV39 port deletes faulting unprivileged tasks: set INCLUDE_vTaskDelete to 1."
#endif

/*-----------------------------------------------------------*/

static void prvShimSetTimer( uint64_t ullCompareValue )
{
    register uint64_t a0 __asm__ ( "a0" ) = ullCompareValue;
    register uint64_t a7 __asm__ ( "a7" ) = portECALL_SHIM_SET_TIMER;

    __asm volatile ( "ecall" : "+r" ( a0 ) : "r" ( a7 ) : "memory" );
}
/*-----------------------------------------------------------*/

void vPortSetupTimerInterrupt( void )
{
    /* Shakti CLINT mishandles 32-bit reads of mtime. */
    ullNextTime = *( volatile uint64_t * ) ( configMTIME_BASE_ADDRESS );
    ullNextTime += ( uint64_t ) uxTimerIncrementsForOneTick;
    prvShimSetTimer( ullNextTime );

    ullNextTime += ( uint64_t ) uxTimerIncrementsForOneTick;
}
/*-----------------------------------------------------------*/

/*
 * The initial frame is an ordinary trap frame (see portArch.h).  A privileged
 * task keeps its frame on its own stack and runs in S-mode.  An unprivileged
 * task's frame goes on its kernel stack, as if it had trapped from U-mode with
 * sp at the top of its stack.
 */
StackType_t * pxPortInitialiseStack( StackType_t * pxTopOfStack,
                                     TaskFunction_t pxCode,
                                     void * pvParameters,
                                     BaseType_t xRunPrivileged,
                                     xMPU_SETTINGS * xMPUSettings ) /* PRIVILEGED_FUNCTION */
{
    StackType_t * pxFrame;
    StackType_t uxStatus, uxGlobalPointer;
    size_t i;

    __asm volatile ( "csrr %0, sstatus" : "=r" ( uxStatus ) );
    __asm volatile ( "mv %0, gp" : "=r" ( uxGlobalPointer ) );

    uxStatus &= ~( ( StackType_t ) ( portSSTATUS_SIE | portSSTATUS_SPP ) );
    uxStatus |= portSSTATUS_SPIE;

    if( xRunPrivileged == pdTRUE )
    {
        xMPUSettings->uxTaskFlags |= portTASK_IS_PRIVILEGED_FLAG;
        uxStatus |= portSSTATUS_SPP;
        pxFrame = pxTopOfStack - portFRAME_WORDS;
    }
    else
    {
        xMPUSettings->uxTaskFlags &= ~portTASK_IS_PRIVILEGED_FLAG;
        xMPUSettings->ullSatp = ullPortCreateTaskRoot( xMPUSettings );
        pxFrame = xMPUSettings->pxKernelStackTop - portFRAME_WORDS;
    }

    xMPUSettings->pxRegions = NULL;

    #if ( configENABLE_FPU == 1 )
        uxStatus = ( uxStatus & ~( ( StackType_t ) 0x6000 ) ) | 0x4000; /* FS = Clean. */
    #endif

    for( i = 0; i < portFRAME_WORDS; i++ )
    {
        pxFrame[ i ] = 0;
    }

    pxFrame[ portFRAME_EPC ] = ( StackType_t ) pxCode;
    pxFrame[ portFRAME_STATUS ] = uxStatus;
    pxFrame[ portFRAME_X( 1 ) ] = ( StackType_t ) portTASK_RETURN_ADDRESS;
    pxFrame[ portFRAME_X( 2 ) ] = ( StackType_t ) pxTopOfStack;
    pxFrame[ portFRAME_X( 3 ) ] = uxGlobalPointer;
    pxFrame[ portFRAME_X( 10 ) ] = ( StackType_t ) pvParameters;
    pxFrame[ portFRAME_CRITICAL_NESTING ] = 0;

    return pxFrame;
}
/*-----------------------------------------------------------*/

void vPortStoreTaskMPUSettings( xMPU_SETTINGS * xMPUSettings,
                                const struct xMEMORY_REGION * const xRegions,
                                StackType_t * pxBottomOfStack,
                                configSTACK_DEPTH_TYPE uxStackDepth ) /* PRIVILEGED_FUNCTION */
{
    /* Mappings are fixed at creation: vTaskAllocateMPURegions(), which passes
     * a NULL stack, is not supported. */
    configASSERT( pxBottomOfStack != NULL );

    xMPUSettings->pxKernelStackTop = ( StackType_t * ) ( ( ( portPOINTER_SIZE_TYPE ) &( xMPUSettings->xKernelStack[ configSYSTEM_CALL_STACK_SIZE ] ) ) &
                                                         ~( ( portPOINTER_SIZE_TYPE ) portBYTE_ALIGNMENT_MASK ) );

    /* Consumed by pxPortInitialiseStack(), which knows whether the task is
     * privileged and so whether it needs its own page table. */
    xMPUSettings->pxStackStart = pxBottomOfStack;
    xMPUSettings->uxStackBytes = ( size_t ) uxStackDepth * sizeof( StackType_t );
    xMPUSettings->pxRegions = xRegions;
}
/*-----------------------------------------------------------*/

BaseType_t xPortIsTaskPrivileged( void ) /* PRIVILEGED_FUNCTION */
{
    const xMPU_SETTINGS * xTaskMpuSettings = xTaskGetMPUSettings( NULL );

    return ( ( xTaskMpuSettings->uxTaskFlags & portTASK_IS_PRIVILEGED_FLAG ) != 0 ) ? pdTRUE : pdFALSE;
}
/*-----------------------------------------------------------*/

BaseType_t xPortIsAuthorizedToAccessBuffer( const void * pvBuffer,
                                            size_t xBufferLength,
                                            uint32_t ulAccessRequested ) /* PRIVILEGED_FUNCTION */
{
    uint64_t ullPermissions = 0;

    if( ( xSchedulerRunning == pdFALSE ) || ( xPortIsTaskPrivileged() == pdTRUE ) )
    {
        return pdTRUE;
    }

    if( ( ulAccessRequested & tskMPU_READ_PERMISSION ) != 0 )
    {
        ullPermissions |= portPTE_R;
    }

    if( ( ulAccessRequested & tskMPU_WRITE_PERMISSION ) != 0 )
    {
        ullPermissions |= portPTE_W;
    }

    return xPortIsUserAccessible( xTaskGetMPUSettings( NULL )->ullSatp, ( uintptr_t ) pvBuffer, xBufferLength, ullPermissions );
}
/*-----------------------------------------------------------*/

void vApplicationUserTaskFaultHook( uint64_t ullScause,
                                    uint64_t ullSepc,
                                    uint64_t ullStval ) __attribute__( ( weak ) );

void vApplicationUserTaskFaultHook( uint64_t ullScause,
                                    uint64_t ullSepc,
                                    uint64_t ullStval )
{
    ( void ) ullScause;
    ( void ) ullSepc;
    ( void ) ullStval;
}
/*-----------------------------------------------------------*/

static void prvUserTaskFaultExit( uint64_t ullScause,
                                  uint64_t ullSepc,
                                  uint64_t ullStval ) PRIVILEGED_FUNCTION;

static void prvUserTaskFaultExit( uint64_t ullScause,
                                  uint64_t ullSepc,
                                  uint64_t ullStval )
{
    vApplicationUserTaskFaultHook( ullScause, ullSepc, ullStval );
    vTaskDelete( NULL );

    for( ; ; )
    {
    }
}
/*-----------------------------------------------------------*/

/*
 * Called from the trap handler for a U-mode ecall with a valid system call
 * number.  Like a fault, the frame is rewritten rather than the Impl called
 * from trap context: the task resumes in S-mode, with interrupts enabled, on
 * its kernel stack, in MPU_<API>Impl with its argument registers untouched.
 * The Impl returns into vPortSystemCallExit (portASM.S), which goes back to
 * the instruction after the ecall in U-mode with the result in a0.
 */
void vPortSystemCallEnter( StackType_t * pxFrame,
                           UBaseType_t uxSystemCallNumber ) PRIVILEGED_FUNCTION;

void vPortSystemCallEnter( StackType_t * pxFrame,
                           UBaseType_t uxSystemCallNumber )
{
    extern UBaseType_t uxSystemCallImplementations[ NUM_SYSTEM_CALLS ];
    extern void vPortSystemCallExit( void );
    xMPU_SETTINGS * xMPUSettings = xTaskGetMPUSettings( NULL );
    StackType_t uxGlobalPointer;

    __asm volatile ( "mv %0, gp" : "=r" ( uxGlobalPointer ) );

    xMPUSettings->uxSystemCallSp = pxFrame[ portFRAME_X( 2 ) ];
    xMPUSettings->uxSystemCallRa = pxFrame[ portFRAME_X( 1 ) ];
    xMPUSettings->uxSystemCallPc = pxFrame[ portFRAME_EPC ] + 4;

    pxFrame[ portFRAME_EPC ] = uxSystemCallImplementations[ uxSystemCallNumber ];
    pxFrame[ portFRAME_STATUS ] = ( pxFrame[ portFRAME_STATUS ] & ~( ( StackType_t ) portSSTATUS_SIE ) ) | portSSTATUS_SPP | portSSTATUS_SPIE;
    pxFrame[ portFRAME_X( 1 ) ] = ( StackType_t ) vPortSystemCallExit;
    pxFrame[ portFRAME_X( 2 ) ] = ( StackType_t ) xMPUSettings->pxKernelStackTop;
    pxFrame[ portFRAME_X( 3 ) ] = uxGlobalPointer;
}
/*-----------------------------------------------------------*/

/*
 * Called from the trap handler for any other exception taken in U-mode.  Kernel APIs cannot be used from trap context, so the frame is
 * rewritten instead: the task resumes in S-mode, on its now empty kernel
 * stack, in prvUserTaskFaultExit(), which deletes it.
 */
void vPortHandleUserException( StackType_t * pxFrame,
                               uint64_t ullScause,
                               uint64_t ullSepc,
                               uint64_t ullStval ) PRIVILEGED_FUNCTION;

void vPortHandleUserException( StackType_t * pxFrame,
                               uint64_t ullScause,
                               uint64_t ullSepc,
                               uint64_t ullStval )
{
    StackType_t uxGlobalPointer;

    __asm volatile ( "mv %0, gp" : "=r" ( uxGlobalPointer ) );

    pxFrame[ portFRAME_EPC ] = ( StackType_t ) prvUserTaskFaultExit;
    pxFrame[ portFRAME_STATUS ] = ( pxFrame[ portFRAME_STATUS ] & ~( ( StackType_t ) portSSTATUS_SIE ) ) | portSSTATUS_SPP | portSSTATUS_SPIE;
    pxFrame[ portFRAME_X( 1 ) ] = 0;
    pxFrame[ portFRAME_X( 2 ) ] = ( StackType_t ) xTaskGetMPUSettings( NULL )->pxKernelStackTop;
    pxFrame[ portFRAME_X( 3 ) ] = uxGlobalPointer;
    pxFrame[ portFRAME_X( 10 ) ] = ullScause;
    pxFrame[ portFRAME_X( 11 ) ] = ullSepc;
    pxFrame[ portFRAME_X( 12 ) ] = ullStval;
    pxFrame[ portFRAME_CRITICAL_NESTING ] = 0;
}
/*-----------------------------------------------------------*/

BaseType_t xPortIsAuthorizedToAccessKernelObject( int32_t lInternalIndexOfKernelObject ) /* PRIVILEGED_FUNCTION */
{
    ( void ) lInternalIndexOfKernelObject;

    /* Without configENABLE_ACCESS_CONTROL_LIST every task may use every
     * kernel object.  Access control lists come with system calls (step 5). */
    return pdTRUE;
}
/*-----------------------------------------------------------*/

BaseType_t xPortStartScheduler( void )
{
    extern void xPortStartFirstTask( void );

    #if ( configASSERT_DEFINED == 1 )
    {
        /* Check alignment of the interrupt stack - which is the same as the
         * stack that was being used by main() prior to the scheduler being
         * started. */
        configASSERT( ( xISRStackTop & portBYTE_ALIGNMENT_MASK ) == 0 );

        #ifdef configISR_STACK_SIZE_WORDS
        {
            memset( ( void * ) xISRStack, portISR_STACK_FILL_BYTE, sizeof( xISRStack ) );
        }
        #endif /* configISR_STACK_SIZE_WORDS */
    }
    #endif /* configASSERT_DEFINED */

    vPortEnableKernelMMU();
    vPortSetupTimerInterrupt();

    __asm volatile ( "csrw sscratch, zero" );
    xSchedulerRunning = pdTRUE;

    /* S external interrupts are not handled yet. */
    __asm volatile ( "csrs sie, %0" ::"r" ( portSIP_STIP | portSIP_SSIP ) );

    xPortStartFirstTask();

    /* Should not get here as after calling xPortStartFirstTask() only tasks
     * should be executing. */
    return pdFAIL;
}
/*-----------------------------------------------------------*/

void vPortEndScheduler( void )
{
    /* Not implemented. */
    for( ; ; )
    {
    }
}
/*-----------------------------------------------------------*/
