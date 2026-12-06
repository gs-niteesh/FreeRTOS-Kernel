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
 * MPU wrappers v2 entry points, in the freertos_system_calls section.
 * MPU_<API> and MPU_<API>Entry both end up in MPU_<API>Impl.  The list and its
 * #if conditions mirror GCC/ARM_CM4_MPU/mpu_wrappers_v2_asm.c.
 *
 * ullPortPrivilegeFlag reads 1 through the kernel root and 0 through any task
 * root (see portMMU.c), i.e. it tells whether the caller runs in S-mode.
 * S-mode callers tail-call the Impl; U-mode callers ecall with the system
 * call number in a7 and get the result back in a0, as from a normal call.
 */

/* Defining MPU_WRAPPERS_INCLUDED_FROM_API_FILE prevents task.h from redefining
 * all the API functions to use the MPU wrappers. */
#define MPU_WRAPPERS_INCLUDED_FROM_API_FILE

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "timers.h"
#include "event_groups.h"
#include "stream_buffer.h"
#include "mpu_prototypes.h"
#include "mpu_syscall_numbers.h"

#undef MPU_WRAPPERS_INCLUDED_FROM_API_FILE

#define portSTRINGIFY( x )                  #x
#define portEXPAND_AND_STRINGIFY( x )       portSTRINGIFY( x )

#define portSYSTEM_CALL_ENTRY( xEntry, xImpl )                                          \
    __asm__ ( ".pushsection freertos_system_calls, \"ax\"                     \n"       \
              ".global MPU_" #xEntry "                                      \n"       \
              ".type MPU_" #xEntry ", @function                             \n"       \
              "MPU_" #xEntry ":                                             \n"       \
              "    ld t0, ullPortPrivilegeFlag                              \n"       \
              "    bnez t0, 1f                                              \n"       \
              "    li a7, " portEXPAND_AND_STRINGIFY( SYSTEM_CALL_ ## xImpl ) " \n"   \
              "    ecall                                                    \n"       \
              "    ret                                                      \n"       \
              "1:  tail MPU_" #xImpl "Impl                                  \n"       \
              ".size MPU_" #xEntry ", . - MPU_" #xEntry "                   \n"       \
              ".popsection                                                  \n" );
/*-----------------------------------------------------------*/

#if ( configUSE_MPU_WRAPPERS_V1 == 0 )
    #if ( INCLUDE_xTaskDelayUntil == 1 )
        portSYSTEM_CALL_ENTRY( xTaskDelayUntil, xTaskDelayUntil )
    #endif /* if ( INCLUDE_xTaskDelayUntil == 1 ) */
    #if ( INCLUDE_xTaskAbortDelay == 1 )
        portSYSTEM_CALL_ENTRY( xTaskAbortDelay, xTaskAbortDelay )
    #endif /* if ( INCLUDE_xTaskAbortDelay == 1 ) */
    #if ( INCLUDE_vTaskDelay == 1 )
        portSYSTEM_CALL_ENTRY( vTaskDelay, vTaskDelay )
    #endif /* if ( INCLUDE_vTaskDelay == 1 ) */
    #if ( INCLUDE_uxTaskPriorityGet == 1 )
        portSYSTEM_CALL_ENTRY( uxTaskPriorityGet, uxTaskPriorityGet )
    #endif /* if ( INCLUDE_uxTaskPriorityGet == 1 ) */
    #if ( INCLUDE_eTaskGetState == 1 )
        portSYSTEM_CALL_ENTRY( eTaskGetState, eTaskGetState )
    #endif /* if ( INCLUDE_eTaskGetState == 1 ) */
    #if ( configUSE_TRACE_FACILITY == 1 )
        portSYSTEM_CALL_ENTRY( vTaskGetInfo, vTaskGetInfo )
    #endif /* if ( configUSE_TRACE_FACILITY == 1 ) */
    #if ( INCLUDE_xTaskGetIdleTaskHandle == 1 )
        portSYSTEM_CALL_ENTRY( xTaskGetIdleTaskHandle, xTaskGetIdleTaskHandle )
    #endif /* if ( INCLUDE_xTaskGetIdleTaskHandle == 1 ) */
    #if ( INCLUDE_vTaskSuspend == 1 )
        portSYSTEM_CALL_ENTRY( vTaskSuspend, vTaskSuspend )
    #endif /* if ( INCLUDE_vTaskSuspend == 1 ) */
    #if ( INCLUDE_vTaskSuspend == 1 )
        portSYSTEM_CALL_ENTRY( vTaskResume, vTaskResume )
    #endif /* if ( INCLUDE_vTaskSuspend == 1 ) */
    portSYSTEM_CALL_ENTRY( xTaskGetTickCount, xTaskGetTickCount )
    portSYSTEM_CALL_ENTRY( uxTaskGetNumberOfTasks, uxTaskGetNumberOfTasks )
    #if ( configGENERATE_RUN_TIME_STATS == 1 )
        portSYSTEM_CALL_ENTRY( ulTaskGetRunTimeCounter, ulTaskGetRunTimeCounter )
    #endif /* if ( ( configGENERATE_RUN_TIME_STATS == 1 ) */
    #if ( configGENERATE_RUN_TIME_STATS == 1 )
        portSYSTEM_CALL_ENTRY( ulTaskGetRunTimePercent, ulTaskGetRunTimePercent )
    #endif /* if ( ( configGENERATE_RUN_TIME_STATS == 1 ) */
    #if ( ( configGENERATE_RUN_TIME_STATS == 1 ) && ( INCLUDE_xTaskGetIdleTaskHandle == 1 ) )
        portSYSTEM_CALL_ENTRY( ulTaskGetIdleRunTimePercent, ulTaskGetIdleRunTimePercent )
    #endif /* if ( ( configGENERATE_RUN_TIME_STATS == 1 ) && ( INCLUDE_xTaskGetIdleTaskHandle == 1 ) ) */
    #if ( ( configGENERATE_RUN_TIME_STATS == 1 ) && ( INCLUDE_xTaskGetIdleTaskHandle == 1 ) )
        portSYSTEM_CALL_ENTRY( ulTaskGetIdleRunTimeCounter, ulTaskGetIdleRunTimeCounter )
    #endif /* if ( ( configGENERATE_RUN_TIME_STATS == 1 ) && ( INCLUDE_xTaskGetIdleTaskHandle == 1 ) ) */
    #if ( configUSE_APPLICATION_TASK_TAG == 1 )
        portSYSTEM_CALL_ENTRY( vTaskSetApplicationTaskTag, vTaskSetApplicationTaskTag )
    #endif /* if ( configUSE_APPLICATION_TASK_TAG == 1 ) */
    #if ( configUSE_APPLICATION_TASK_TAG == 1 )
        portSYSTEM_CALL_ENTRY( xTaskGetApplicationTaskTag, xTaskGetApplicationTaskTag )
    #endif /* if ( configUSE_APPLICATION_TASK_TAG == 1 ) */
    #if ( configNUM_THREAD_LOCAL_STORAGE_POINTERS != 0 )
        portSYSTEM_CALL_ENTRY( vTaskSetThreadLocalStoragePointer, vTaskSetThreadLocalStoragePointer )
    #endif /* if ( configNUM_THREAD_LOCAL_STORAGE_POINTERS != 0 ) */
    #if ( configNUM_THREAD_LOCAL_STORAGE_POINTERS != 0 )
        portSYSTEM_CALL_ENTRY( pvTaskGetThreadLocalStoragePointer, pvTaskGetThreadLocalStoragePointer )
    #endif /* if ( configNUM_THREAD_LOCAL_STORAGE_POINTERS != 0 ) */
    #if ( configUSE_TRACE_FACILITY == 1 )
        portSYSTEM_CALL_ENTRY( uxTaskGetSystemState, uxTaskGetSystemState )
    #endif /* if ( configUSE_TRACE_FACILITY == 1 ) */
    #if ( INCLUDE_uxTaskGetStackHighWaterMark == 1 )
        portSYSTEM_CALL_ENTRY( uxTaskGetStackHighWaterMark, uxTaskGetStackHighWaterMark )
    #endif /* if ( INCLUDE_uxTaskGetStackHighWaterMark == 1 ) */
    #if ( INCLUDE_uxTaskGetStackHighWaterMark2 == 1 )
        portSYSTEM_CALL_ENTRY( uxTaskGetStackHighWaterMark2, uxTaskGetStackHighWaterMark2 )
    #endif /* if ( INCLUDE_uxTaskGetStackHighWaterMark2 == 1 ) */
    #if ( ( INCLUDE_xTaskGetCurrentTaskHandle == 1 ) || ( configUSE_MUTEXES == 1 ) )
        portSYSTEM_CALL_ENTRY( xTaskGetCurrentTaskHandle, xTaskGetCurrentTaskHandle )
    #endif /* if ( ( INCLUDE_xTaskGetCurrentTaskHandle == 1 ) || ( configUSE_MUTEXES == 1 ) ) */
    #if ( INCLUDE_xTaskGetSchedulerState == 1 )
        portSYSTEM_CALL_ENTRY( xTaskGetSchedulerState, xTaskGetSchedulerState )
    #endif /* if ( INCLUDE_xTaskGetSchedulerState == 1 ) */
    portSYSTEM_CALL_ENTRY( vTaskSetTimeOutState, vTaskSetTimeOutState )
    portSYSTEM_CALL_ENTRY( xTaskCheckForTimeOut, xTaskCheckForTimeOut )
    #if ( configUSE_TASK_NOTIFICATIONS == 1 )
        portSYSTEM_CALL_ENTRY( xTaskGenericNotifyEntry, xTaskGenericNotify )
    #endif /* if ( configUSE_TASK_NOTIFICATIONS == 1 ) */
    #if ( configUSE_TASK_NOTIFICATIONS == 1 )
        portSYSTEM_CALL_ENTRY( xTaskGenericNotifyWaitEntry, xTaskGenericNotifyWait )
    #endif /* if ( configUSE_TASK_NOTIFICATIONS == 1 ) */
    #if ( configUSE_TASK_NOTIFICATIONS == 1 )
        portSYSTEM_CALL_ENTRY( ulTaskGenericNotifyTake, ulTaskGenericNotifyTake )
    #endif /* if ( configUSE_TASK_NOTIFICATIONS == 1 ) */
    #if ( configUSE_TASK_NOTIFICATIONS == 1 )
        portSYSTEM_CALL_ENTRY( xTaskGenericNotifyStateClear, xTaskGenericNotifyStateClear )
    #endif /* if ( configUSE_TASK_NOTIFICATIONS == 1 ) */
    #if ( configUSE_TASK_NOTIFICATIONS == 1 )
        portSYSTEM_CALL_ENTRY( ulTaskGenericNotifyValueClear, ulTaskGenericNotifyValueClear )
    #endif /* if ( configUSE_TASK_NOTIFICATIONS == 1 ) */
    portSYSTEM_CALL_ENTRY( xQueueGenericSend, xQueueGenericSend )
    portSYSTEM_CALL_ENTRY( uxQueueMessagesWaiting, uxQueueMessagesWaiting )
    portSYSTEM_CALL_ENTRY( uxQueueSpacesAvailable, uxQueueSpacesAvailable )
    portSYSTEM_CALL_ENTRY( xQueueReceive, xQueueReceive )
    portSYSTEM_CALL_ENTRY( xQueuePeek, xQueuePeek )
    portSYSTEM_CALL_ENTRY( xQueueSemaphoreTake, xQueueSemaphoreTake )
    #if ( ( configUSE_MUTEXES == 1 ) && ( INCLUDE_xSemaphoreGetMutexHolder == 1 ) )
        portSYSTEM_CALL_ENTRY( xQueueGetMutexHolder, xQueueGetMutexHolder )
    #endif /* if ( ( configUSE_MUTEXES == 1 ) && ( INCLUDE_xSemaphoreGetMutexHolder == 1 ) ) */
    #if ( configUSE_RECURSIVE_MUTEXES == 1 )
        portSYSTEM_CALL_ENTRY( xQueueTakeMutexRecursive, xQueueTakeMutexRecursive )
    #endif /* if ( configUSE_RECURSIVE_MUTEXES == 1 ) */
    #if ( configUSE_RECURSIVE_MUTEXES == 1 )
        portSYSTEM_CALL_ENTRY( xQueueGiveMutexRecursive, xQueueGiveMutexRecursive )
    #endif /* if ( configUSE_RECURSIVE_MUTEXES == 1 ) */
    #if ( configUSE_QUEUE_SETS == 1 )
        portSYSTEM_CALL_ENTRY( xQueueSelectFromSet, xQueueSelectFromSet )
    #endif /* if ( configUSE_QUEUE_SETS == 1 ) */
    #if ( configUSE_QUEUE_SETS == 1 )
        portSYSTEM_CALL_ENTRY( xQueueAddToSet, xQueueAddToSet )
    #endif /* if ( configUSE_QUEUE_SETS == 1 ) */
    #if ( configQUEUE_REGISTRY_SIZE > 0 )
        portSYSTEM_CALL_ENTRY( vQueueAddToRegistry, vQueueAddToRegistry )
    #endif /* if ( configQUEUE_REGISTRY_SIZE > 0 ) */
    #if ( configQUEUE_REGISTRY_SIZE > 0 )
        portSYSTEM_CALL_ENTRY( vQueueUnregisterQueue, vQueueUnregisterQueue )
    #endif /* if ( configQUEUE_REGISTRY_SIZE > 0 ) */
    #if ( configQUEUE_REGISTRY_SIZE > 0 )
        portSYSTEM_CALL_ENTRY( pcQueueGetName, pcQueueGetName )
    #endif /* if ( configQUEUE_REGISTRY_SIZE > 0 ) */
    #if ( configUSE_TIMERS == 1 )
        portSYSTEM_CALL_ENTRY( pvTimerGetTimerID, pvTimerGetTimerID )
    #endif /* if ( configUSE_TIMERS == 1 ) */
    #if ( configUSE_TIMERS == 1 )
        portSYSTEM_CALL_ENTRY( vTimerSetTimerID, vTimerSetTimerID )
    #endif /* if ( configUSE_TIMERS == 1 ) */
    #if ( configUSE_TIMERS == 1 )
        portSYSTEM_CALL_ENTRY( xTimerIsTimerActive, xTimerIsTimerActive )
    #endif /* if ( configUSE_TIMERS == 1 ) */
    #if ( configUSE_TIMERS == 1 )
        portSYSTEM_CALL_ENTRY( xTimerGetTimerDaemonTaskHandle, xTimerGetTimerDaemonTaskHandle )
    #endif /* if ( configUSE_TIMERS == 1 ) */
    #if ( configUSE_TIMERS == 1 )
        portSYSTEM_CALL_ENTRY( xTimerGenericCommandFromTaskEntry, xTimerGenericCommandFromTask )
    #endif /* if ( configUSE_TIMERS == 1 ) */
    #if ( configUSE_TIMERS == 1 )
        portSYSTEM_CALL_ENTRY( pcTimerGetName, pcTimerGetName )
    #endif /* if ( configUSE_TIMERS == 1 ) */
    #if ( configUSE_TIMERS == 1 )
        portSYSTEM_CALL_ENTRY( vTimerSetReloadMode, vTimerSetReloadMode )
    #endif /* if ( configUSE_TIMERS == 1 ) */
    #if ( configUSE_TIMERS == 1 )
        portSYSTEM_CALL_ENTRY( xTimerGetReloadMode, xTimerGetReloadMode )
    #endif /* if ( configUSE_TIMERS == 1 ) */
    #if ( configUSE_TIMERS == 1 )
        portSYSTEM_CALL_ENTRY( uxTimerGetReloadMode, uxTimerGetReloadMode )
    #endif /* if ( configUSE_TIMERS == 1 ) */
    #if ( configUSE_TIMERS == 1 )
        portSYSTEM_CALL_ENTRY( xTimerGetPeriod, xTimerGetPeriod )
    #endif /* if ( configUSE_TIMERS == 1 ) */
    #if ( configUSE_TIMERS == 1 )
        portSYSTEM_CALL_ENTRY( xTimerGetExpiryTime, xTimerGetExpiryTime )
    #endif /* if ( configUSE_TIMERS == 1 ) */
    #if ( configUSE_EVENT_GROUPS == 1 )
        portSYSTEM_CALL_ENTRY( xEventGroupWaitBitsEntry, xEventGroupWaitBits )
    #endif /* #if ( configUSE_EVENT_GROUPS == 1 ) */
    #if ( configUSE_EVENT_GROUPS == 1 )
        portSYSTEM_CALL_ENTRY( xEventGroupClearBits, xEventGroupClearBits )
    #endif /* #if ( configUSE_EVENT_GROUPS == 1 ) */
    #if ( configUSE_EVENT_GROUPS == 1 )
        portSYSTEM_CALL_ENTRY( xEventGroupSetBits, xEventGroupSetBits )
    #endif /* #if ( configUSE_EVENT_GROUPS == 1 ) */
    #if ( configUSE_EVENT_GROUPS == 1 )
        portSYSTEM_CALL_ENTRY( xEventGroupSync, xEventGroupSync )
    #endif /* #if ( configUSE_EVENT_GROUPS == 1 ) */
    #if ( ( configUSE_EVENT_GROUPS == 1 ) && ( configUSE_TRACE_FACILITY == 1 ) )
        portSYSTEM_CALL_ENTRY( uxEventGroupGetNumber, uxEventGroupGetNumber )
    #endif /* #if ( ( configUSE_EVENT_GROUPS == 1 ) && ( configUSE_TRACE_FACILITY == 1 ) ) */
    #if ( ( configUSE_EVENT_GROUPS == 1 ) && ( configUSE_TRACE_FACILITY == 1 ) )
        portSYSTEM_CALL_ENTRY( vEventGroupSetNumber, vEventGroupSetNumber )
    #endif /* #if ( ( configUSE_EVENT_GROUPS == 1 ) && ( configUSE_TRACE_FACILITY == 1 ) ) */
    #if ( configUSE_STREAM_BUFFERS == 1 )
        portSYSTEM_CALL_ENTRY( xStreamBufferSend, xStreamBufferSend )
    #endif /* #if ( configUSE_STREAM_BUFFERS == 1 ) */
    #if ( configUSE_STREAM_BUFFERS == 1 )
        portSYSTEM_CALL_ENTRY( xStreamBufferReceive, xStreamBufferReceive )
    #endif /* #if ( configUSE_STREAM_BUFFERS == 1 ) */
    #if ( configUSE_STREAM_BUFFERS == 1 )
        portSYSTEM_CALL_ENTRY( xStreamBufferIsFull, xStreamBufferIsFull )
    #endif /* #if ( configUSE_STREAM_BUFFERS == 1 ) */
    #if ( configUSE_STREAM_BUFFERS == 1 )
        portSYSTEM_CALL_ENTRY( xStreamBufferIsEmpty, xStreamBufferIsEmpty )
    #endif /* #if ( configUSE_STREAM_BUFFERS == 1 ) */
    #if ( configUSE_STREAM_BUFFERS == 1 )
        portSYSTEM_CALL_ENTRY( xStreamBufferSpacesAvailable, xStreamBufferSpacesAvailable )
    #endif /* #if ( configUSE_STREAM_BUFFERS == 1 ) */
    #if ( configUSE_STREAM_BUFFERS == 1 )
        portSYSTEM_CALL_ENTRY( xStreamBufferBytesAvailable, xStreamBufferBytesAvailable )
    #endif /* #if ( configUSE_STREAM_BUFFERS == 1 ) */
    #if ( configUSE_STREAM_BUFFERS == 1 )
        portSYSTEM_CALL_ENTRY( xStreamBufferSetTriggerLevel, xStreamBufferSetTriggerLevel )
    #endif /* #if ( configUSE_STREAM_BUFFERS == 1 ) */
    #if ( configUSE_STREAM_BUFFERS == 1 )
        portSYSTEM_CALL_ENTRY( xStreamBufferNextMessageLengthBytes, xStreamBufferNextMessageLengthBytes )
    #endif /* #if ( configUSE_STREAM_BUFFERS == 1 ) */
#endif /* configUSE_MPU_WRAPPERS_V1 == 0 */
