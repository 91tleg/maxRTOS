/**
 * @file ipc_operation.h
 * @brief What a blocked IPC operation needs to resume.
 */

#ifndef MAXRTOS_KERNEL_IPC_OPERATION_H
#define MAXRTOS_KERNEL_IPC_OPERATION_H

#include <stddef.h>

#include "maxrtos/status.h"
#include "maxrtos/types.h"

typedef enum
{
    MAXRTOS_IPC_OP_NONE = 0,
    MAXRTOS_IPC_OP_QUEUE_SEND,
    MAXRTOS_IPC_OP_QUEUE_RECEIVE,
    MAXRTOS_IPC_OP_MUTEX_LOCK,
    MAXRTOS_IPC_OP_SEMAPHORE_WAIT,
    MAXRTOS_IPC_OP_BUFFER_SEND,
    MAXRTOS_IPC_OP_BUFFER_RECEIVE,
    MAXRTOS_IPC_OP_IRQ_WAIT,
} maxrtos_ipc_operation_kind_t;

typedef struct
{
    maxrtos_ipc_operation_kind_t kind;

    /* cppcheck-suppress misra-c2012-19.2 */
    union
    {
        struct
        {
            void const * message;
            size_t message_size;
        } queue_send;

        struct
        {
            void * out_message;
            size_t buffer_size;
        } queue_receive;

        struct
        {
            maxrtos_mutex_id_t id;
        } mutex_lock;

        struct
        {
            maxrtos_semaphore_id_t id;
        } semaphore_wait;

        struct
        {
            maxrtos_buffer_id_t id;
            void const * message;
            size_t message_size;
        } buffer_send;

        struct
        {
            maxrtos_buffer_id_t id;
            void * out_message;
            size_t buffer_size;
        } buffer_receive;

        /* cppcheck-suppress misra-c2012-19.2 */
    } payload;
} maxrtos_ipc_operation_t;

#endif /* MAXRTOS_KERNEL_IPC_OPERATION_H */
