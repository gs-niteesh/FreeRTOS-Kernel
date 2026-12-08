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


#ifndef PORTMACRO_H
#define PORTMACRO_H

/* *INDENT-OFF* */
#ifdef __cplusplus
    extern "C" {
#endif
/* *INDENT-ON* */

#include "portArch.h"

/*-----------------------------------------------------------
 * Port specific definitions.
 *
 * The settings in this file configure FreeRTOS correctly for the
 * given hardware and compiler.
 *
 * These settings should not be altered.
 *-----------------------------------------------------------
 */

#if __riscv_xlen != 64
    #error "The RISC-V_SV39 port requires RV64."
#endif

/* Type definitions. */
#define portSTACK_TYPE           uint64_t
#define portBASE_TYPE            int64_t
#define portUBASE_TYPE           uint64_t
#define portMAX_DELAY            ( TickType_t ) 0xffffffffffffffffUL
#define portPOINTER_SIZE_TYPE    uint64_t

typedef portSTACK_TYPE   StackType_t;
typedef portBASE_TYPE    BaseType_t;
typedef portUBASE_TYPE   UBaseType_t;
typedef portUBASE_TYPE   TickType_t;

/* Legacy type definitions. */
#define portCHAR                   char
#define portFLOAT                  float
#define portDOUBLE                 double
#define portLONG                   long
#define portSHORT                  short

#define portTICK_TYPE_IS_ATOMIC    1
/*-----------------------------------------------------------*/

/* MPU (MMU based) settings.  The port only supports MPU wrappers v2. */
#if ( configENABLE_MPU != 1 )
    #error "The RISC-V_SV39 port requires configENABLE_MPU to be 1."
#endif

#if ( configUSE_MPU_WRAPPERS_V1 != 0 )
    #error "The RISC-V_SV39 port only supports MPU wrappers v2 (configUSE_MPU_WRAPPERS_V1 = 0)."
#endif

#ifndef configSYSTEM_CALL_STACK_SIZE
    #error "configSYSTEM_CALL_STACK_SIZE must be defined: the size, in words, of each task's kernel stack."
#endif

#define portUSING_MPU_WRAPPERS         1
#define portPRIVILEGE_BIT              ( ( UBaseType_t ) 0x80000000UL )

#define portTASK_IS_PRIVILEGED_FLAG    ( 1UL << 0UL )

/* MemoryRegion_t.ulParameters for xTaskCreateRestricted().  Regions (and the
 * task's stack) must be 4 KiB aligned and a multiple of 4 KiB long. */
#define portMPU_REGION_READ_ONLY       ( 0x2UL )
#define portMPU_REGION_READ_WRITE      ( 0x6UL )
#define portMPU_REGION_EXECUTE         ( 0x8UL )

/* Page tables have no region limit; this only sizes TaskParameters_t. */
#ifndef configNUM_CONFIGURABLE_REGIONS
    #define configNUM_CONFIGURABLE_REGIONS    4
#endif
#define portNUM_CONFIGURABLE_REGIONS   configNUM_CONFIGURABLE_REGIONS

struct xMEMORY_REGION;

typedef struct MPU_SETTINGS
{
    /* The first five members are read from assembly at fixed offsets
     * (portArch.h).  pxKernelStackTop and ullSatp are loaded into sscratch and
     * satp whenever the task returns to U-mode.  The uxSystemCall* members
     * hold the caller's state while the task runs a system call. */
    StackType_t * pxKernelStackTop;
    uint64_t ullSatp;
    UBaseType_t uxSystemCallSp;
    UBaseType_t uxSystemCallRa;
    UBaseType_t uxSystemCallPc;
    UBaseType_t uxTaskFlags;

    /* Only valid between vPortStoreTaskMPUSettings() and
     * pxPortInitialiseStack() during task creation. */
    StackType_t * pxStackStart;
    size_t uxStackBytes;
    const struct xMEMORY_REGION * pxRegions;

    /* Holds the trap frame (and later system call frames) of a U-mode task.
     * No alignment attribute: raising the struct's alignment would pad the
     * TCB and move xMPUSettings away from offset 8. */
    StackType_t xKernelStack[ configSYSTEM_CALL_STACK_SIZE ];
} xMPU_SETTINGS;

extern BaseType_t xPortIsTaskPrivileged( void );
#define portIS_TASK_PRIVILEGED()    xPortIsTaskPrivileged()

/* Called, in the context of the faulting task and in S-mode, when an
 * unprivileged task takes an exception.  The task is deleted on return.
 * Weak; the default does nothing. */
void vApplicationUserTaskFaultHook( uint64_t ullScause,
                                    uint64_t ullSepc,
                                    uint64_t ullStval );
/*-----------------------------------------------------------*/

/* Architecture specifics. */
#define portSTACK_GROWTH          ( -1 )
#define portTICK_PERIOD_MS        ( ( TickType_t ) 1000 / configTICK_RATE_HZ )
#define portBYTE_ALIGNMENT        16
/*-----------------------------------------------------------*/

/* Scheduler utilities. */
extern void vTaskSwitchContext( void );

/* portYIELD() runs in S-mode (idle task, privileged tasks) and U-mode, so it
 * must be an ecall.  portYIELD_WITHIN_API() is kernel-only and sets SSIP
 * directly; inside a critical section it stays pending, like PendSV. */
#define portYIELD()                                                 \
    __asm volatile ( "li a7, %0 \n"                                 \
                     "ecall     \n"                                 \
                     ::"i" ( portECALL_YIELD ) : "a7", "memory" )

#define portYIELD_WITHIN_API()                                      \
    __asm volatile ( "csrs sip, %0" ::"r" ( portSIP_SSIP ) : "memory" )
#define portEND_SWITCHING_ISR( xSwitchRequired ) \
    do                                           \
    {                                            \
        if( xSwitchRequired != pdFALSE )         \
        {                                        \
            traceISR_EXIT_TO_SCHEDULER();        \
            vTaskSwitchContext();                \
        }                                        \
        else                                     \
        {                                        \
            traceISR_EXIT();                     \
        }                                        \
    } while( 0 )
#define portYIELD_FROM_ISR( x )    portEND_SWITCHING_ISR( x )
/*-----------------------------------------------------------*/

/* Critical section management. */
#define portCRITICAL_NESTING_IN_TCB    0

#define portDISABLE_INTERRUPTS()    __asm volatile ( "csrc sstatus, %0" ::"i" ( portSSTATUS_SIE ) : "memory" )
#define portENABLE_INTERRUPTS()     __asm volatile ( "csrs sstatus, %0" ::"i" ( portSSTATUS_SIE ) : "memory" )

extern size_t xCriticalNesting;
#define portENTER_CRITICAL()      \
    {                             \
        portDISABLE_INTERRUPTS(); \
        xCriticalNesting++;       \
    }

#define portEXIT_CRITICAL()          \
    {                                \
        xCriticalNesting--;          \
        if( xCriticalNesting == 0 )  \
        {                            \
            portENABLE_INTERRUPTS(); \
        }                            \
    }

/*-----------------------------------------------------------*/

/* Architecture specific optimisations. */
#ifndef configUSE_PORT_OPTIMISED_TASK_SELECTION
    #define configUSE_PORT_OPTIMISED_TASK_SELECTION    1
#endif

#if ( configUSE_PORT_OPTIMISED_TASK_SELECTION == 1 )

/* Check the configuration. */
    #if ( configMAX_PRIORITIES > 32 )
        #error "configUSE_PORT_OPTIMISED_TASK_SELECTION can only be set to 1 when configMAX_PRIORITIES is less than or equal to 32.  It is very rare that a system requires more than 10 to 15 difference priorities as tasks that share a priority will time slice."
    #endif

/* Store/clear the ready priorities in a bit map. */
    #define portRECORD_READY_PRIORITY( uxPriority, uxReadyPriorities )    ( uxReadyPriorities ) |= ( 1UL << ( uxPriority ) )
    #define portRESET_READY_PRIORITY( uxPriority, uxReadyPriorities )     ( uxReadyPriorities ) &= ~( 1UL << ( uxPriority ) )

/*-----------------------------------------------------------*/

    #define portGET_HIGHEST_PRIORITY( uxTopPriority, uxReadyPriorities )    uxTopPriority = ( 31UL - __builtin_clz( uxReadyPriorities ) )

#endif /* configUSE_PORT_OPTIMISED_TASK_SELECTION */


/*-----------------------------------------------------------*/

/* Task function macros as described on the FreeRTOS.org WEB site. These are
 * not necessary for to use this port.  They are defined so the common demo
 * files (which build with all the ports) will build. */
#define portTASK_FUNCTION_PROTO( vFunction, pvParameters )    void vFunction( void * pvParameters )
#define portTASK_FUNCTION( vFunction, pvParameters )          void vFunction( void * pvParameters )

/*-----------------------------------------------------------*/

#define portNOP()    __asm volatile ( " nop " )
#define portINLINE              __inline

#ifndef portFORCE_INLINE
    #define portFORCE_INLINE    inline __attribute__( ( always_inline ) )
#endif

#define portMEMORY_BARRIER()    __asm volatile ( "" ::: "memory" )
/*-----------------------------------------------------------*/


/* *INDENT-OFF* */
#ifdef __cplusplus
    }
#endif
/* *INDENT-ON* */

#endif /* PORTMACRO_H */
