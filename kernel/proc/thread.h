#pragma once
#include <stdint.h>
#include "process.h"

int32_t thread_create_kernel(void (*entry)(void *), void *arg, proc_intent_t intent);
int32_t thread_create_user(uint64_t entry_rip, uint64_t user_stack_top,
                           uint64_t arg, uint64_t tls_base);
int64_t thread_join(uint32_t tid, int *exit_code_out);
