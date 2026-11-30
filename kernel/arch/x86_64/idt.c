#include "idt.h"
#include "drivers/vga.h"
#include "drivers/serial.h"
#include "../../proc/process.h"
#include "../../proc/scheduler.h"
#include "../../mm/vmm.h"
#include <stdint.h>
#include <string.h>

#define IDT_ENTRIES 256

typedef struct __attribute__((packed)) {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t  ist;
    uint8_t  type_attr;
    uint16_t offset_mid;
    uint32_t offset_high;
    uint32_t zero;
} idt_entry_t;

typedef struct __attribute__((packed)) {
    uint16_t limit;
    uint64_t base;
} idt_ptr_t;

#define IDT_TYPE_INTERRUPT_GATE 0x8E
#define IDT_TYPE_TRAP_GATE      0x8F

static idt_entry_t g_idt[IDT_ENTRIES];
static idt_ptr_t   g_idt_ptr;

extern void *isr_stub_table[IDT_ENTRIES];

void idt_set_handler(uint8_t vector, void *handler, uint8_t ist)
{
    uint64_t addr = (uint64_t)(uintptr_t)handler;

    g_idt[vector].offset_low  = (uint16_t)(addr & 0xFFFF);
    g_idt[vector].selector    = 0x08;
    g_idt[vector].ist         = ist & 0x7;
    g_idt[vector].type_attr   = IDT_TYPE_INTERRUPT_GATE;
    g_idt[vector].offset_mid  = (uint16_t)((addr >> 16) & 0xFFFF);
    g_idt[vector].offset_high = (uint32_t)((addr >> 32) & 0xFFFFFFFF);
    g_idt[vector].zero        = 0;
}

static const char *g_exception_names[32] = {
    "Division By Zero",
    "Debug",
    "Non-Maskable Interrupt",
    "Breakpoint",
    "Overflow",
    "Bound Range Exceeded",
    "Invalid Opcode",
    "Device Not Available",
    "Double Fault",
    "Coprocessor Segment Overrun",
    "Invalid TSS",
    "Segment Not Present",
    "Stack-Segment Fault",
    "General Protection Fault",
    "Page Fault",
    "Reserved",
    "x87 Floating-Point Exception",
    "Alignment Check",
    "Machine Check",
    "SIMD Floating-Point Exception",
    "Virtualization Exception",
    "Control Protection Exception",
    "Reserved", "Reserved", "Reserved", "Reserved",
    "Reserved", "Reserved",
    "Hypervisor Injection Exception",
    "VMM Communication Exception",
    "Security Exception",
    "Reserved"
};

/*
 * Redirects frame to a userspace signal handler for sig, saving the
 * full pre-delivery register state first so sigreturn() can restore
 * it and resume exactly here later. Caller must already have checked
 * sig_in_progress and that handler != 0. Shared by fault-triggered
 */
static void deliver_signal_to_handler(interrupt_frame_t *frame, int sig, uint64_t handler)
{
    g_current_proc->sig_saved_frame = *frame;
    g_current_proc->sig_saved_mask  = g_current_proc->sig_mask;
    g_current_proc->sig_mask       |= (1u << sig);
    g_current_proc->sig_in_progress = true;

    serial_print("[EXPLOIDUS] Delivering signal ");
    serial_printhex((uint64_t)sig);
    serial_print(" to PID=");
    serial_printhex(g_current_proc->pid);
    serial_print(" handler=");
    serial_printhex(handler);
    serial_print("\n");

    frame->rdi = (uint64_t)sig;
    frame->rip = handler;
}

void exception_handler(interrupt_frame_t *frame)
{
    uint64_t vec = frame->int_num;

    int user_fault = (frame->cs & 0x3) == 0x3;

    if (vec == 14 && user_fault) {
        uint64_t cr2;
        __asm__ volatile ("mov %%cr2, %0" : "=r"(cr2));
        if (vmm_handle_page_fault(frame, cr2)) {
            return;
        }
    }

    serial_print("\n[EXPLOIDUS] Exception: ");
    if (vec < 32)
        serial_print(g_exception_names[vec]);
    else
        serial_print("Unknown");
    serial_print(user_fault ? " (userspace)\n" : " (KERNEL)\n");

    serial_print("RIP="); serial_printhex(frame->rip); serial_print("\n");
    serial_print("RSP="); serial_printhex(frame->rsp); serial_print("\n");
    serial_print("RAX="); serial_printhex(frame->rax); serial_print("\n");
    serial_print("ERR="); serial_printhex(frame->error_code); serial_print("\n");
    if (vec == 14) {
        uint64_t cr2;
        __asm__ volatile ("mov %%cr2, %0" : "=r"(cr2));
        serial_print("CR2="); serial_printhex(cr2); serial_print("\n");
    }

    if (user_fault && g_current_proc) {

        int sig = 0;
        switch (vec) {
            case 0:  sig = 8;  break;
            case 6:  sig = 4;  break;
            case 13: sig = 11; break;
            case 14: sig = 11; break;
            default: sig = 0;  break;
        }

        if (sig > 0 && sig < 16 && !g_current_proc->sig_in_progress &&
            g_current_proc->sig_handlers[sig] != 0) {
            deliver_signal_to_handler(frame, sig, g_current_proc->sig_handlers[sig]);
            return;
        }

        serial_print("[EXPLOIDUS] Killing faulting process PID=");
        serial_printhex(g_current_proc->pid);
        serial_print(" — rest of the system continues.\n");

        proc_exit(g_current_proc->pid, -(int)vec);
        sched_yield();

        __asm__ volatile ("sti");
        for (;;) {
            __asm__ volatile ("hlt");
        }
    }

    vga_set_color(12, 0);
    vga_puts("\n\n  *** KERNEL PANIC ***\n");
    vga_puts("  Exception: ");
    if (vec < 32) vga_puts(g_exception_names[vec]);
    else vga_puts("Unknown");
    vga_puts("\n  RIP: 0x"); vga_puthex(frame->rip);
    vga_puts("\n  RSP: 0x"); vga_puthex(frame->rsp);
    vga_puts("\n  ERR: 0x"); vga_puthex(frame->error_code);
    if (vec == 14) {
        uint64_t cr2;
        __asm__ volatile ("mov %%cr2, %0" : "=r"(cr2));
        vga_puts("\n  CR2: 0x"); vga_puthex(cr2);
    }
    vga_puts("\n  System halted.\n");

    for (;;) {
        __asm__ volatile ("cli; hlt");
    }
}

extern void irq_dispatch(interrupt_frame_t *frame);

static void deliver_pending_signal(interrupt_frame_t *frame)
{
    if (!g_current_proc) return;
    if ((frame->cs & 0x3) != 0x3) return;
    if (g_current_proc->sig_in_progress) return;

    uint32_t effective_mask = g_current_proc->sig_mask & ~((1u << 9) | (1u << 19));
    uint32_t deliverable    = g_current_proc->pending_signals & ~effective_mask;
    if (deliverable == 0) return;

    int sig = 0;
    for (int i = 1; i < EXPLOIDUS_NSIG; i++) {
        if (deliverable & (1u << i)) { sig = i; break; }
    }
    if (sig == 0) return;

    g_current_proc->pending_signals &= ~(1u << sig);

    if (sig != 9 && sig != 19) {
        uint64_t handler = g_current_proc->sig_handlers[sig];
        if (handler == 1) {
            return;
        }
        if (handler == 0 && (sig == 17 || sig == 18)) {
            return;
        }
        if (handler != 0) {
            deliver_signal_to_handler(frame, sig, handler);
            return;
        }
    }

    serial_print("[EXPLOIDUS] Killing PID=");
    serial_printhex(g_current_proc->pid);
    serial_print(" on unhandled signal ");
    serial_printhex((uint64_t)sig);
    serial_print(" -- rest of the system continues.\n");

    proc_exit(g_current_proc->pid, -(128 + sig));
    sched_yield();

    __asm__ volatile ("sti");
    for (;;) {
        __asm__ volatile ("hlt");
    }
}

void interrupt_handler(interrupt_frame_t *frame)
{
    if (frame->int_num < 32) {
        exception_handler(frame);
    } else if (frame->int_num < 48) {
        irq_dispatch(frame);
    }

    deliver_pending_signal(frame);
}

void idt_load(void)
{
    __asm__ volatile ("lidt %0" : : "m"(g_idt_ptr));
}

void idt_init(void)
{
    memset(g_idt, 0, sizeof(g_idt));

    for (int i = 0; i < IDT_ENTRIES; i++) {
        if (!isr_stub_table[i]) continue;

        /*
         * Vector 8 = Double Fault — must use IST=1 so the CPU switches
         * to the dedicated df_stack defined in gdt.c (g_tss.ist[0]).
         * Without IST, a double fault with a corrupt kernel stack causes
         * an immediate triple fault before the handler can print anything.
         */
        uint8_t ist = (i == 8) ? 1 : 0;
        idt_set_handler((uint8_t)i, isr_stub_table[i], ist);
    }

    g_idt_ptr.limit = (uint16_t)(sizeof(g_idt) - 1);
    g_idt_ptr.base  = (uint64_t)(uintptr_t)g_idt;

    __asm__ volatile ("lidt %0" : : "m"(g_idt_ptr));

}