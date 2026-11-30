#include "thread.h"
#include "scheduler.h"
#include "fork_exec.h"
#include "../mm/vmm.h"
#include "../mm/kmalloc.h"
#include "../syscall/table.h"
#include <string.h>

extern void fork_child_entry(void);

static void kernel_thread_trampoline(void)
{
    __asm__ volatile ("sti");
    if (g_current_proc && g_current_proc->thread_entry) {
        void (*fn)(void *) = (void (*)(void *))(uintptr_t)g_current_proc->thread_entry;
        fn((void *)(uintptr_t)g_current_proc->thread_arg);
    }
    if (g_current_proc) {
        proc_exit(g_current_proc->pid, 0);
    }
    sched_yield();
    __asm__ volatile ("cli");
    for (;;) {
        __asm__ volatile ("hlt");
    }
}

int32_t thread_create_kernel(void (*entry)(void *), void *arg, proc_intent_t intent)
{
    if (!entry) return -1;

    uint32_t parent_pid = g_current_proc ? g_current_proc->pid : 0;
    process_t *t = proc_create(intent, parent_pid);
    if (!t) return -1;

    t->is_thread    = true;
    t->tgid         = g_current_proc ? g_current_proc->tgid : t->pid;
    t->cr3          = vmm_get_kernel_pml4();
    t->thread_entry = (uint64_t)(uintptr_t)entry;
    t->thread_arg   = (uint64_t)(uintptr_t)arg;

    t->context.rip = (uint64_t)(uintptr_t)kernel_thread_trampoline;
    t->context.rsp = t->kernel_stack_top;
    t->state       = PROC_READY;
    sched_enqueue(t);

    return (int32_t)t->pid;
}

int32_t thread_create_user(uint64_t entry_rip, uint64_t user_stack_top,
                           uint64_t arg, uint64_t tls_base)
{
    if (!g_current_proc) return -1;
    if (!uptr_ok(entry_rip, 1)) return -1;
    if (user_stack_top < 16 || !uptr_ok(user_stack_top - 16, 16)) return -1;

    process_t *parent = g_current_proc;
    process_t *t = proc_create(parent->intent, parent->pid);
    if (!t) return -1;

    t->is_thread      = true;
    t->tgid           = parent->tgid;
    t->cr3            = parent->cr3;
    t->mmap_top       = parent->mmap_top;
    t->user_entry     = entry_rip;
    t->user_stack_top = user_stack_top & ~0xFULL;
    t->fs_base        = tls_base;
    t->cap_count      = parent->cap_count;
    memcpy(t->caps, parent->caps, sizeof(t->caps));
    memcpy(t->sig_handlers, parent->sig_handlers, sizeof(t->sig_handlers));

    memset(&t->fork_frame, 0, sizeof(interrupt_frame_t));
    t->fork_frame.rip    = entry_rip;
    t->fork_frame.rsp    = t->user_stack_top;
    t->fork_frame.rdi    = arg;
    t->fork_frame.cs     = 0x23;
    t->fork_frame.ss     = 0x1B;
    t->fork_frame.rflags = 0x202;

    t->context.rip = (uint64_t)(uintptr_t)fork_child_entry;
    t->context.rsp = t->kernel_stack_top;
    t->state       = PROC_READY;
    sched_enqueue(t);

    return (int32_t)t->pid;
}

int64_t thread_join(uint32_t tid, int *exit_code_out)
{
    process_t *t = proc_get(tid);
    if (!t || !t->is_thread) return -1;
    if (g_current_proc && t->tgid != g_current_proc->tgid) return -1;

    if (t->state != PROC_ZOMBIE && g_current_proc) {
        g_current_proc->blocked_on_pid = tid;
        g_current_proc->state          = PROC_BLOCKED;
        sched_yield();
    }

    t = proc_get(tid);
    if (!t || !t->is_thread) return -1;

    int code = t->exit_code;
    if (exit_code_out) *exit_code_out = code;

    if (t->kernel_stack) {
        kfree(t->kernel_stack);
        t->kernel_stack     = NULL;
        t->kernel_stack_top = 0;
    }

    /* Shared cr3 belongs to the thread group; never free it here. */
    t->cr3   = 0;
    t->state = PROC_UNUSED;
    t->pid   = 0;
    return (int64_t)code;
}
