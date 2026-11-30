#include "fork_exec.h"
#include "process.h"
#include "scheduler.h"
#include "../elf/elf.h"
#include "../mm/pmm.h"
#include "../mm/vmm.h"
#include "../mm/kmalloc.h"
#include "../audit/audit.h"
#include "../drivers/serial.h"
#include "../arch/x86_64/idt.h"
#include "../fs/vfs/vfs.h"
#include <string.h>

#define EXECVE_MAX_IMAGE (640 * 1024)

#define PAGE_SIZE 4096UL

static void free_user_address_space(uint64_t pml4_phys)
{
    if (!pml4_phys) return;
    uint64_t *pml4      = (uint64_t *)(uintptr_t)pml4_phys;
    uint64_t *kpml4     = (uint64_t *)(uintptr_t)vmm_get_kernel_pml4();

    for (int p4 = 0; p4 < 256; p4++) {
        if (!(pml4[p4] & 1)) continue;

        if (pml4[p4] == kpml4[p4]) continue;

        uint64_t pdpt_phys = pml4[p4] & VMM_ADDR_MASK;
        uint64_t *pdpt = (uint64_t *)(uintptr_t)pdpt_phys;

        for (int p3 = 0; p3 < 512; p3++) {
            if (!(pdpt[p3] & 1)) continue;
            if (pdpt[p3] & VMM_HUGE) continue;
            uint64_t pd_phys = pdpt[p3] & VMM_ADDR_MASK;
            uint64_t *pd = (uint64_t *)(uintptr_t)pd_phys;

            for (int p2 = 0; p2 < 512; p2++) {
                if (!(pd[p2] & 1)) continue;
                if (pd[p2] & VMM_HUGE) continue;
                uint64_t pt_phys = pd[p2] & VMM_ADDR_MASK;
                uint64_t *pt = (uint64_t *)(uintptr_t)pt_phys;

                for (int p1 = 0; p1 < 512; p1++) {
                    if (!(pt[p1] & 1)) continue;
                    pmm_free(pt[p1] & VMM_ADDR_MASK);
                }
                pmm_free(pt_phys);
            }
            pmm_free(pd_phys);
        }
        pmm_free(pdpt_phys);
    }
    pmm_free(pml4_phys);
}

void fork_child_entry(void)
{
    interrupt_frame_t frame = g_current_proc->fork_frame;
    sigreturn_restore(&frame);
    __builtin_unreachable();
}

int64_t sys_fork_impl(syscall_frame_t *f)
{

    uint64_t saved_rbx, saved_rbp, saved_r12, saved_r13, saved_r14, saved_r15;
    __asm__ volatile (
        "mov %%rbx, %0\n\t"
        "mov %%rbp, %1\n\t"
        "mov %%r12, %2\n\t"
        "mov %%r13, %3\n\t"
        "mov %%r14, %4\n\t"
        "mov %%r15, %5"
        : "=r"(saved_rbx), "=r"(saved_rbp), "=r"(saved_r12),
          "=r"(saved_r13), "=r"(saved_r14), "=r"(saved_r15)
    );

    if (!g_current_proc) return -1;

    process_t *parent = g_current_proc;

    process_t *child = proc_create(parent->intent, parent->pid);
    if (!child) {
        serial_print("[FORK] proc_create failed\n");
        return -1;
    }

    child->fork_frame.r15    = saved_r15;
    child->fork_frame.r14    = saved_r14;
    child->fork_frame.r13    = saved_r13;
    child->fork_frame.r12    = saved_r12;
    child->fork_frame.r11    = f->r11;
    child->fork_frame.r10    = f->r10;
    child->fork_frame.r9     = f->r9;
    child->fork_frame.r8     = f->r8;
    child->fork_frame.rbp    = saved_rbp;
    child->fork_frame.rdi    = f->rdi;
    child->fork_frame.rsi    = f->rsi;
    child->fork_frame.rdx    = f->rdx;
    child->fork_frame.rcx    = f->rcx;
    child->fork_frame.rbx    = saved_rbx;
    child->fork_frame.rax    = 0;
    child->fork_frame.rip    = f->rcx;
    child->fork_frame.cs     = 0x23;
    child->fork_frame.rflags = f->r11;
    child->fork_frame.rsp    = f->user_rsp;
    child->fork_frame.ss     = 0x1B;

    child->context.rip = (uint64_t)(uintptr_t)fork_child_entry;

    uint64_t parent_pml4_phys;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(parent_pml4_phys));
    parent_pml4_phys &= VMM_ADDR_MASK;

    uint64_t kpml4_phys = vmm_get_kernel_pml4();
    __asm__ volatile ("mov %0, %%cr3" :: "r"(kpml4_phys) : "memory");

    uint64_t child_pml4_phys = pmm_alloc(ZONE_GREEN);
    if (!child_pml4_phys) {
        __asm__ volatile ("mov %0, %%cr3" :: "r"(parent_pml4_phys) : "memory");
        proc_exit(child->pid, -1);
        return -1;
    }

    uint64_t *parent_pml4 = (uint64_t *)(uintptr_t)parent_pml4_phys;
    uint64_t *child_pml4  = (uint64_t *)(uintptr_t)child_pml4_phys;
    uint64_t *kpml4       = (uint64_t *)(uintptr_t)kpml4_phys;

    for (int i = 0; i < 512; i++)
        child_pml4[i] = kpml4[i];

    for (int p4 = 0; p4 < 256; p4++) {
        if (!(parent_pml4[p4] & 1)) continue;

        if (parent_pml4[p4] == kpml4[p4]) continue;

        uint64_t child_pdpt_phys = pmm_alloc(ZONE_GREEN);
        if (!child_pdpt_phys) goto oom;
        memset((void *)(uintptr_t)child_pdpt_phys, 0, PAGE_SIZE);
        child_pml4[p4] = child_pdpt_phys | (parent_pml4[p4] & 0xFFF);

        uint64_t *parent_pdpt = (uint64_t *)(uintptr_t)(parent_pml4[p4] & VMM_ADDR_MASK);
        uint64_t *child_pdpt  = (uint64_t *)(uintptr_t)child_pdpt_phys;

        for (int p3 = 0; p3 < 512; p3++) {
            if (!(parent_pdpt[p3] & 1)) continue;
            if (parent_pdpt[p3] & VMM_HUGE) {
                child_pdpt[p3] = parent_pdpt[p3];
                continue;
            }

            uint64_t child_pd_phys = pmm_alloc(ZONE_GREEN);
            if (!child_pd_phys) goto oom;
            memset((void *)(uintptr_t)child_pd_phys, 0, PAGE_SIZE);
            child_pdpt[p3] = child_pd_phys | (parent_pdpt[p3] & 0xFFF);

            uint64_t *parent_pd = (uint64_t *)(uintptr_t)(parent_pdpt[p3] & VMM_ADDR_MASK);
            uint64_t *child_pd  = (uint64_t *)(uintptr_t)child_pd_phys;

            for (int p2 = 0; p2 < 512; p2++) {
                if (!(parent_pd[p2] & 1)) continue;
                if (parent_pd[p2] & VMM_HUGE) {
                    child_pd[p2] = parent_pd[p2];
                    continue;
                }

                uint64_t child_pt_phys = pmm_alloc(ZONE_GREEN);
                if (!child_pt_phys) goto oom;
                memset((void *)(uintptr_t)child_pt_phys, 0, PAGE_SIZE);
                child_pd[p2] = child_pt_phys | (parent_pd[p2] & 0xFFF);

                uint64_t *parent_pt = (uint64_t *)(uintptr_t)(parent_pd[p2] & VMM_ADDR_MASK);
                uint64_t *child_pt  = (uint64_t *)(uintptr_t)child_pt_phys;

                for (int p1 = 0; p1 < 512; p1++) {
                    if (!(parent_pt[p1] & 1)) continue;

                    uint64_t src_phys = parent_pt[p1] & VMM_ADDR_MASK;
                    uint64_t dst_phys = pmm_alloc(ZONE_RED);
                    if (!dst_phys) goto oom;

                    memcpy((void *)(uintptr_t)dst_phys,
                           (void *)(uintptr_t)src_phys, PAGE_SIZE);

                    child_pt[p1] = dst_phys | (parent_pt[p1] & 0xFFF);
                }
            }
        }
    }

    child->cr3 = child_pml4_phys;

    __asm__ volatile ("mov %0, %%cr3" :: "r"(parent_pml4_phys) : "memory");

    memcpy(child->caps, parent->caps,
           parent->cap_count * sizeof(cap_entry_t));
    child->cap_count = parent->cap_count;

    child->context.rsp = child->kernel_stack_top;

    child->state = PROC_READY;
    sched_enqueue(child);

    audit_record(AUDIT_PROC_FORK, child->pid, parent->pid, 0);

    serial_print("[FORK] Child PID=");
    serial_printhex((uint64_t)child->pid);
    serial_print(" created from PID=");
    serial_printhex((uint64_t)parent->pid);
    serial_print("\n");

    return (int64_t)child->pid;

oom:
    serial_print("[FORK] OOM during address space clone\n");
    free_user_address_space(child_pml4_phys);
    child->cr3 = 0;
    __asm__ volatile ("mov %0, %%cr3" :: "r"(parent_pml4_phys) : "memory");
    proc_exit(child->pid, -1);
    return -1;
}

int64_t sys_exec_impl(const uint8_t *elf_data, uint64_t elf_size)
{
    if (!g_current_proc) return -1;

    uint64_t new_pml4 = 0;
    uint64_t entry    = 0;
    uint64_t stk_top  = 0;

    if (!elf_load(elf_data, elf_size, &new_pml4, &entry, &stk_top, (const char**)0, (const char**)0)) {
        serial_print("[EXEC] ELF load failed\n");
        return -1;
    }

    g_current_proc->cr3 = new_pml4;

    audit_record(AUDIT_PROC_EXEC, g_current_proc->pid, entry, 0);

    serial_print("[EXEC] Jumping to user entry=");
    serial_printhex(entry);
    serial_print("\n");

    __asm__ volatile("cli\njmp jump_to_userspace\n" : : "D"(entry),"S"(stk_top),"d"(new_pml4));

    return 0;
}

int64_t sys_execve_impl(const char *path, const char **argv,
                         const char **envp)
{
    if (!g_current_proc) return -1;
    if (!path || !path[0]) return -1;

    uint64_t old_cr3 = g_current_proc->cr3;

    uint64_t kpml4_phys = vmm_get_kernel_pml4();
    __asm__ volatile ("mov %0, %%cr3" :: "r"(kpml4_phys) : "memory");

    int fd = vfs_open(path, 0);
    if (fd < 0) {
        __asm__ volatile ("mov %0, %%cr3" :: "r"(old_cr3) : "memory");
        return -2;
    }

    uint8_t *buf = kmalloc(EXECVE_MAX_IMAGE);
    if (!buf) {
        vfs_close(fd);
        __asm__ volatile ("mov %0, %%cr3" :: "r"(old_cr3) : "memory");
        return -1;
    }

    int64_t sz = vfs_read(fd, buf, EXECVE_MAX_IMAGE);
    vfs_close(fd);
    if (sz <= 0) {
        kfree(buf);
        __asm__ volatile ("mov %0, %%cr3" :: "r"(old_cr3) : "memory");
        return -1;
    }

    uint64_t new_pml4 = 0, entry = 0, stk_top = 0;
    if (!elf_load(buf, (uint64_t)sz, &new_pml4, &entry, &stk_top, argv, envp)) {
        serial_print("[EXECVE] ELF load failed\n");
        kfree(buf);
        __asm__ volatile ("mov %0, %%cr3" :: "r"(old_cr3) : "memory");
        return -1;
    }
    kfree(buf);

    free_user_address_space(old_cr3);

    g_current_proc->cr3            = new_pml4;
    g_current_proc->user_entry     = entry;
    g_current_proc->user_stack_top = stk_top;

    for (int i = 0; i < 16; i++) g_current_proc->sig_handlers[i] = 0;
    g_current_proc->sig_in_progress  = false;
    g_current_proc->pending_signals  = 0;

    audit_record(AUDIT_PROC_EXEC, g_current_proc->pid, entry, 0);

    serial_print("[EXECVE] pid=");
    serial_printhex((uint64_t)g_current_proc->pid);
    serial_print(" new entry=");
    serial_printhex(entry);
    serial_print("\n");

    __asm__ volatile("cli\njmp jump_to_userspace\n"
                      : : "D"(entry), "S"(stk_top), "d"(new_pml4));

    __builtin_unreachable();
}

int64_t sys_waitpid_impl(uint32_t pid)
{
    process_t *child = proc_get(pid);
    if (!child) return -1;
    if (child->state != PROC_ZOMBIE && g_current_proc) {
        g_current_proc->blocked_on_pid = pid;
        g_current_proc->state          = PROC_BLOCKED;
        sched_yield();
    }
    child = proc_get(pid);
    if (!child) return -1;
    int code = child->exit_code;

    if (child->cr3 && !child->is_thread) {
        uint64_t caller_cr3 = g_current_proc ? g_current_proc->cr3 : 0;
        uint64_t kpml4_phys = vmm_get_kernel_pml4();
        __asm__ volatile ("mov %0, %%cr3" :: "r"(kpml4_phys) : "memory");
        free_user_address_space(child->cr3);
        if (caller_cr3)
            __asm__ volatile ("mov %0, %%cr3" :: "r"(caller_cr3) : "memory");
        child->cr3 = 0;
    }

    child->state = PROC_UNUSED;
    child->pid   = 0;
    return (int64_t)code;
}