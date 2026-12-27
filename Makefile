# Exploidus Kernel Build System
CC  := x86_64-elf-gcc
AS  := nasm
LD  := x86_64-elf-ld

#  FLAGS 
# -fstack-protector-strong: emit stack canaries for functions with
# local arrays/address-taken locals (the main buffer-overflow class
# this actually catches, without -fstack-protector-all's cost of
# instrumenting every single function regardless of risk). Requires
# __stack_chk_guard + __stack_chk_fail() to exist somewhere linkable
# since this is freestanding/no-libc -- see
# kernel/arch/x86_64/stack_protector.c.
CFLAGS := -std=c11 -ffreestanding -fstack-protector-strong \
          -fno-pic -fno-pie -mno-red-zone              \
          -mno-mmx -mno-sse -mno-sse2                  \
          -Wall -Wextra -Werror -Wno-unused-parameter  \
          -O2 -Ikernel/include -Ikernel

DEBUG_CFLAGS := -g -O2

ASFLAGS := -f elf64 -g

LDFLAGS := -T linker.ld -nostdlib \
           -z max-page-size=0x1000 --no-dynamic-linker

SHELL_LDFLAGS := -T userspace/bin/pie.ld -nostdlib \
                 -z max-page-size=0x1000 --no-dynamic-linker

# Shell-specific C flags (freestanding, no stdlib, debug info).
# -fstack-protector-strong here too -- see userspace/libc/stack_protector.c
# for the userspace-side __stack_chk_guard/__stack_chk_fail.
SHELL_CFLAGS := -std=c11 -ffreestanding -fstack-protector-strong \
                -fPIC -mno-red-zone                            \
                -Wall -Wextra -Werror -Wno-unused-parameter   \
                -D__EXPLOIDUS_USERSPACE__                      \
                -Iuserspace/libc -Iuserspace/megh -O2

USER_LDFLAGS := -nostdlib -z max-page-size=0x1000 --no-dynamic-linker

# Static PIE (ET_DYN, self-relocating, no dynamic linker needed).
# Every userspace binary now links this way and goes through the ELF
# loader's ASLR + relocation-processing path (kernel/elf/elf.c:
# apply_relocations() fixes up R_X86_64_RELATIVE entries, which is
# exactly what makes stored function pointers -- luaL_Reg tables,
# signal() handlers, callback arrays -- safe under ASLR now). This
# used to be aslrtest-only, with everything else opting out via a
# fixed-base .ld script (fixed.ld/hello.ld/lua.ld/etc, now unused --
# kept in-tree for reference/history, not deleted) because the loader
# didn't process relocations yet. USER_LDFLAGS is kept for reference /
# any future binary that has a specific reason to opt back out to a
# fixed base.
PIE_LDFLAGS := -nostdlib -pie -static -z max-page-size=0x1000 --no-dynamic-linker

#  SOURCES 
KERNEL_C_SRCS := \
    kernel/main.c kernel/string.c \
    kernel/arch/x86_64/gdt.c kernel/arch/x86_64/idt.c \
    kernel/arch/x86_64/irq.c kernel/arch/x86_64/apic.c \
    kernel/arch/x86_64/acpi.c kernel/arch/x86_64/ioapic.c kernel/arch/x86_64/smp.c \
    kernel/arch/x86_64/fpu.c \
    kernel/arch/x86_64/stack_protector.c \
    kernel/mm/pmm.c kernel/mm/vmm.c kernel/mm/kmalloc.c kernel/mm/slab.c \
    kernel/cap/capability.c kernel/cap/broker.c \
    kernel/crypto/blake3.c kernel/audit/audit.c \
    kernel/proc/process.c kernel/proc/scheduler.c kernel/proc/thread.c \
    kernel/proc/fork_exec.c kernel/syscall/table.c kernel/syscall/sys_file.c kernel/syscall/sys_net.c kernel/syscall/sys_proc.c \
    kernel/drivers/vga.c kernel/drivers/serial.c \
    kernel/drivers/pci.c kernel/drivers/ahci.c kernel/drivers/nvme.c \
    kernel/drivers/keyboard.c kernel/drivers/fb.c kernel/drivers/font.c kernel/drivers/mouse.c kernel/drivers/fb_console.c kernel/drivers/ata.c kernel/drivers/driver.c kernel/drivers/rtc.c kernel/drivers/blockdev.c kernel/drivers/ramdisk.c \
    kernel/fs/vfs/vfs.c kernel/fs/exfs/exfs.c kernel/fs/pipe.c kernel/fs/pty.c \
    kernel/elf/elf.c \
    kernel/net/net.c kernel/net/netstack.c \
    kernel/net/arp/arp.c kernel/net/ip/ip.c \
    kernel/net/icmp/icmp.c kernel/net/udp/udp.c \
    kernel/net/dns/dns.c \
    kernel/net/tcp/tcp.c kernel/net/socket/socket.c \
    kernel/net/drivers/e1000.c \
    kernel/usb/uhci.c \
    kernel/usb/msc.c \
    kernel/usb/xhci.c \
    kernel/cnsl/cnsl.c \
    kernel/cnsl/fim.c \
    kernel/ipc/ipc.c \
    kernel/shm/shm.c \
    kernel/sync/sync.c \
    kernel/sync/futex.c \

KERNEL_ASM_SRCS := \
    kernel/boot/start.asm \
    kernel/arch/x86_64/trampoline.asm \
    kernel/arch/x86_64/isr.asm \
    kernel/arch/x86_64/gdt_flush.asm \
    kernel/arch/x86_64/sigreturn.asm \
    kernel/proc/context_switch.asm \
    kernel/proc/jump_userspace.asm \
    kernel/syscall/entry.asm

SHELL_C_SRCS   := userspace/shell/exploish.c userspace/shell/exploish_cmds.c
HELLO_C_SRCS   := userspace/bin/hello.c
SIGTEST_C_SRCS := userspace/bin/sigtest.c
CHMODTEST_C_SRCS := userspace/bin/chmodtest.c
GIDTEST_C_SRCS := userspace/bin/gidtest.c
ASLRTEST_C_SRCS := userspace/bin/aslrtest.c
UDPTEST_C_SRCS := userspace/bin/udptest.c
EXECTARGET_C_SRCS := userspace/bin/exectarget.c
EXECTEST_C_SRCS := userspace/bin/exectest.c
LUA_C_SRCS     := userspace/lua/lua-5.5.0/onelua.c
AUDITD_C_SRCS  := userspace/bin/auditd.c
INIT_C_SRCS    := userspace/bin/init.c
HTTPD_C_SRCS   := userspace/bin/httpd.c
SSHD_C_SRCS    := userspace/bin/sshd.c userspace/bin/sshd_packet.c userspace/bin/sshd_kex.c
# Crypto primitives sshd links directly (not via the kernel image).
# Built into build/sshd-crypto/ with the userspace PIE flags, separate
# from any kernel-flag objects of the same sources. chacha20/poly1305
# serve the OpenSSH chacha20-poly1305@openssh.com packet layer.
SSHD_CRYPTO_SRCS := x25519 sha256 sha512 ed25519 chacha20 poly1305
HTTPT_C_SRCS   := userspace/bin/httptest.c
RAHU_C_SRCS    := userspace/bin/rahu.c
COMP_C_SRCS    := userspace/compositor/compositor.c
GUI_DEMO_C_SRCS := userspace/bin/gui_demo.c
TERMINAL_C_SRCS := userspace/bin/terminal.c
EXFILES_C_SRCS  := userspace/bin/exfiles.c
EXEDITOR_C_SRCS := userspace/bin/exeditor.c
FIMCHK_C_SRCS   := userspace/bin/fim_check.c
EXSCAN_C_SRCS   := userspace/bin/ex_scan.c
CNSLMON_C_SRCS  := userspace/bin/cnsl_monitor.c
EXINST_C_SRCS   := userspace/bin/ex_installer.c
KOBI_C_SRCS     := userspace/bin/kobi.c
SHELL_ASM_SRCS := userspace/libc/crt0.asm userspace/libc/setjmp.asm

LIBC_C_SRCS := \
    userspace/libc/stdio.c  \
    userspace/libc/string.c \
    userspace/libc/stdlib.c \
    userspace/libc/malloc.c \
    userspace/libc/math.c \
    userspace/libc/errno.c \
    userspace/libc/newlib_stubs.c \
    userspace/libc/time.c \
    userspace/libc/locale.c \
    userspace/libc/signal.c \
    userspace/libc/ctype.c \
    userspace/libc/assert.c \
    userspace/libc/stack_protector.c \
    userspace/libc/termios.c \
    userspace/megh/megh_core.c

LIBC_OBJS := $(patsubst %.c, build/%.o, $(LIBC_C_SRCS))

#  OBJECTS 
KC_OBJS  := $(patsubst %.c,   build/%.o, $(KERNEL_C_SRCS))
KA_OBJS  := $(patsubst %.asm, build/%.o, $(KERNEL_ASM_SRCS))
SC_OBJS  := $(patsubst %.c,   build/%.o, $(SHELL_C_SRCS))
HC_OBJS  := $(patsubst %.c,   build/%.o, $(HELLO_C_SRCS))
ST_OBJS  := $(patsubst %.c,   build/%.o, $(SIGTEST_C_SRCS))
CT_OBJS  := $(patsubst %.c,   build/%.o, $(CHMODTEST_C_SRCS))
GT_OBJS  := $(patsubst %.c,   build/%.o, $(GIDTEST_C_SRCS))
AT_OBJS  := $(patsubst %.c,   build/%.o, $(ASLRTEST_C_SRCS))
UT_OBJS  := $(patsubst %.c,   build/%.o, $(UDPTEST_C_SRCS))
EXTG_OBJS := $(patsubst %.c,  build/%.o, $(EXECTARGET_C_SRCS))
EXT_OBJS  := $(patsubst %.c,  build/%.o, $(EXECTEST_C_SRCS))
LUA_OBJS := $(patsubst %.c,   build/%.o, $(LUA_C_SRCS))
AD_OBJS  := $(patsubst %.c,   build/%.o, $(AUDITD_C_SRCS))
IN_OBJS  := $(patsubst %.c,   build/%.o, $(INIT_C_SRCS))
HT_OBJS  := $(patsubst %.c,   build/%.o, $(HTTPD_C_SRCS))
SSHD_OBJS := $(patsubst %.c,  build/%.o, $(SSHD_C_SRCS)) \
             $(patsubst %,    build/sshd-crypto/%.o, $(SSHD_CRYPTO_SRCS))
HTT_OBJS := $(patsubst %.c,   build/%.o, $(HTTPT_C_SRCS))
RH_OBJS  := $(patsubst %.c,   build/%.o, $(RAHU_C_SRCS))
COMP_OBJS     := $(patsubst %.c, build/%.o, $(COMP_C_SRCS))
GUI_DEMO_OBJS := $(patsubst %.c, build/%.o, $(GUI_DEMO_C_SRCS))
TERMINAL_OBJS := $(patsubst %.c, build/%.o, $(TERMINAL_C_SRCS))
EXFILES_OBJS  := $(patsubst %.c, build/%.o, $(EXFILES_C_SRCS))
EXEDITOR_OBJS := $(patsubst %.c, build/%.o, $(EXEDITOR_C_SRCS))
FIMCHK_OBJS   := $(patsubst %.c, build/%.o, $(FIMCHK_C_SRCS))
EXSCAN_OBJS   := $(patsubst %.c, build/%.o, $(EXSCAN_C_SRCS))
CNSLMON_OBJS  := $(patsubst %.c, build/%.o, $(CNSLMON_C_SRCS))
EXINST_OBJS   := $(patsubst %.c, build/%.o, $(EXINST_C_SRCS))
KOBI_OBJS     := $(patsubst %.c, build/%.o, $(KOBI_C_SRCS))
SA_OBJS  := $(patsubst %.asm, build/%.o, $(SHELL_ASM_SRCS))
# CRT + libc for bin/* programs
BIN_OBJS := $(SA_OBJS) $(LIBC_OBJS)

ALL_KOBJS := $(KC_OBJS) $(KA_OBJS)

#  PHONY 
.PHONY: all clean iso qemu qemu-vga debug qemu-iso qemu-disk qemu-run


# PRIMARY TARGETS


all: build/exploidus.elf build/userspace/shell/exploish.elf build/userspace/bin/hello.elf build/userspace/bin/auditd.elf build/userspace/bin/init.elf build/userspace/bin/httpd.elf build/userspace/bin/httptest.elf build/userspace/yolish/ys.elf build/userspace/bin/rahu.elf build/userspace/compositor/compositor.elf build/userspace/bin/gui_demo.elf build/userspace/bin/terminal.elf build/userspace/bin/exfiles.elf build/userspace/bin/exeditor.elf build/userspace/bin/fim_check.elf build/userspace/bin/ex_scan.elf build/userspace/bin/cnsl_monitor.elf build/userspace/bin/ex_installer.elf build/userspace/bin/kobi.elf build/userspace/lua/lua.elf build/userspace/bin/sigtest.elf build/userspace/bin/chmodtest.elf build/userspace/bin/gidtest.elf build/userspace/bin/udptest.elf build/userspace/bin/aslrtest.elf build/userspace/bin/exectarget.elf build/userspace/bin/exectest.elf build/userspace/bin/sshd.elf

build/userspace/bin/httptest.elf: $(BIN_OBJS) $(HTT_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  httptest -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(HTT_OBJS)
	x86_64-elf-strip --strip-debug $@

build/userspace/bin/httpd.elf: $(BIN_OBJS) $(HT_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  httpd  -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(HT_OBJS)
	x86_64-elf-strip --strip-debug $@

build/userspace/bin/sshd.elf: $(BIN_OBJS) $(SSHD_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  sshd   -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(SSHD_OBJS)
	x86_64-elf-strip --strip-debug $@

build/userspace/bin/init.elf: $(BIN_OBJS) $(IN_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  init   -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(IN_OBJS)
	x86_64-elf-strip --strip-debug $@

build/userspace/bin/auditd.elf: $(BIN_OBJS) $(AD_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  auditd -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(AD_OBJS)
	x86_64-elf-strip --strip-debug $@

#  KERNEL ELF
build/userspace/bin/hello.elf: $(BIN_OBJS) $(HC_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  hello  -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(HC_OBJS)
	x86_64-elf-strip --strip-debug $@

build/userspace/bin/sigtest.elf: $(BIN_OBJS) $(ST_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  sigtest -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(ST_OBJS)
	x86_64-elf-strip --strip-debug $@

build/userspace/bin/chmodtest.elf: $(BIN_OBJS) $(CT_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  chmodtest -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(CT_OBJS)
	x86_64-elf-strip --strip-debug $@

build/userspace/bin/gidtest.elf: $(BIN_OBJS) $(GT_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  gidtest -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(GT_OBJS)
	x86_64-elf-strip --strip-debug $@

build/userspace/bin/aslrtest.elf: $(BIN_OBJS) $(AT_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  aslrtest (static-pie) -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(AT_OBJS)
	x86_64-elf-strip --strip-debug $@

build/userspace/bin/udptest.elf: $(BIN_OBJS) $(UT_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  udptest -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(UT_OBJS)
	x86_64-elf-strip --strip-debug $@

build/userspace/bin/exectarget.elf: $(BIN_OBJS) $(EXTG_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  exectarget -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(EXTG_OBJS)
	x86_64-elf-strip --strip-debug $@

build/userspace/bin/exectest.elf: $(BIN_OBJS) $(EXT_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  exectest -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(EXT_OBJS)
	x86_64-elf-strip --strip-debug $@

build/userspace/lua/lua.elf: $(BIN_OBJS) $(LUA_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  lua    -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(LUA_OBJS)
	x86_64-elf-strip --strip-debug $@

build/userspace/bin/rahu.elf: $(BIN_OBJS) $(RH_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  rahu   -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(RH_OBJS)
	x86_64-elf-strip --strip-debug $@

build/userspace/bin/fim_check.elf: $(BIN_OBJS) $(FIMCHK_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  fim_check -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(FIMCHK_OBJS)
	x86_64-elf-strip --strip-debug $@

build/userspace/bin/ex_scan.elf: $(BIN_OBJS) $(EXSCAN_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  ex_scan -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(EXSCAN_OBJS)
	x86_64-elf-strip --strip-debug $@

build/userspace/bin/cnsl_monitor.elf: $(BIN_OBJS) $(CNSLMON_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  cnsl_monitor -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(CNSLMON_OBJS)
	x86_64-elf-strip --strip-debug $@

build/userspace/bin/ex_installer.elf: $(BIN_OBJS) $(EXINST_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  ex_installer -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(EXINST_OBJS)
	x86_64-elf-strip --strip-debug $@

build/userspace/bin/kobi.elf: $(BIN_OBJS) $(KOBI_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  kobi -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(KOBI_OBJS)
	x86_64-elf-strip --strip-debug $@

build/userspace/compositor/compositor.elf: $(BIN_OBJS) $(COMP_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  compositor -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(COMP_OBJS)
	x86_64-elf-strip --strip-debug $@

build/userspace/bin/gui_demo.elf: $(BIN_OBJS) $(GUI_DEMO_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  gui_demo -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(GUI_DEMO_OBJS)
	x86_64-elf-strip --strip-debug $@

build/userspace/bin/terminal.elf: $(BIN_OBJS) $(TERMINAL_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  terminal -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(TERMINAL_OBJS)
	x86_64-elf-strip --strip-debug $@

build/userspace/bin/exfiles.elf: $(BIN_OBJS) $(EXFILES_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  exfiles  -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(EXFILES_OBJS)
	x86_64-elf-strip --strip-debug $@

build/userspace/bin/exeditor.elf: $(BIN_OBJS) $(EXEDITOR_OBJS) userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  exeditor -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(BIN_OBJS) $(EXEDITOR_OBJS)
	x86_64-elf-strip --strip-debug $@

build/exploidus.elf: $(ALL_KOBJS) build/shell_blob.o build/hello_blob.o build/init_blob.o linker.ld
	@echo "[LD]  kernel -> $@"
	$(LD) $(LDFLAGS) -o $@ $(ALL_KOBJS) build/shell_blob.o build/hello_blob.o build/init_blob.o

#  SHELL ELF 
# Needs stack_protector.o explicitly (not just via $(SA_OBJS)
# $(SC_OBJS)) because the shell deliberately doesn't link the rest of
# libc ($(LIBC_OBJS)) -- see the atoi/_atoi lesson in exploish_cmds.c.
build/userspace/shell/exploish.elf: $(SA_OBJS) $(SC_OBJS) build/userspace/libc/stack_protector.o userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  shell  -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(SA_OBJS) $(SC_OBJS) build/userspace/libc/stack_protector.o
	x86_64-elf-strip --strip-debug $@
	@echo "[STRIP] exploish done"

#  SHELL BLOB 
build/shell_blob.o: build/userspace/shell/exploish.elf build/userspace/bin/rahu.elf
	@echo "[BIN] embedding shell blob"
	x86_64-elf-objcopy -I binary -O elf64-x86-64 -B i386:x86-64 $< $@


# COMPILE RULES


# Userspace libc objects — use SHELL_CFLAGS
build/userspace/libc/%.o: userspace/libc/%.c
	@mkdir -p $(dir $@)
	@echo "[CC]  libc: $<"
	$(CC) $(SHELL_CFLAGS) -D__EXPLOIDUS_LIBC__ -c $< -o $@

# Userspace megh memory-safety core objects
build/userspace/megh/%.o: userspace/megh/%.c
	@mkdir -p $(dir $@)
	@echo "[CC]  megh: $<"
	$(CC) $(SHELL_CFLAGS) -c $< -o $@

# Shell C objects — use SHELL_CFLAGS (debug, libc include)
build/userspace/shell/%.o: userspace/shell/%.c
	@mkdir -p $(dir $@)
	@echo "[CC]  shell: $<"
	$(CC) $(SHELL_CFLAGS) -c $< -o $@

# Userspace bin objects — use SHELL_CFLAGS (fPIC, libc include)
build/userspace/bin/%.o: userspace/bin/%.c
	@mkdir -p $(dir $@)
	@echo "[CC]  bin: $<"
	$(CC) $(SHELL_CFLAGS) -c $< -o $@

# sshd's crypto objects: kernel/crypto sources, userspace PIE flags
build/sshd-crypto/%.o: kernel/crypto/%.c
	@mkdir -p $(dir $@)
	@echo "[CC]  sshd-crypto: $<"
	$(CC) $(SHELL_CFLAGS) -c $< -o $@

# Lua interpreter — onelua.c amalgamation, generic ISO-C fallback path
# (no LUA_USE_LINUX/POSIX/WINDOWS defined). -Wno-error suppresses
# warnings-as-errors from Lua's own code, which isn't ours to fix.
build/userspace/lua/lua-5.5.0/%.o: userspace/lua/lua-5.5.0/%.c
	@mkdir -p $(dir $@)
	@echo "[CC]  lua: $<"
	$(CC) $(SHELL_CFLAGS) -Wno-error -c $< -o $@

# Compositor objects
build/userspace/compositor/%.o: userspace/compositor/%.c
	@mkdir -p $(dir $@)
	@echo "[CC]  compositor: $<"
	$(CC) $(SHELL_CFLAGS) -Iuserspace/compositor -c $< -o $@

# Kernel C objects
build/%.o: %.c
	@mkdir -p $(dir $@)
	@echo "[CC]  $<"
	$(CC) $(CFLAGS) -c $< -o $@

# ASM objects (kernel + libc crt0)
build/%.o: %.asm
	@mkdir -p $(dir $@)
	@echo "[AS]  $<"
	$(AS) $(ASFLAGS) $< -o $@


# DEBUG BUILD


# Recompile kernel with -g -O2 on top of normal flags
debug: CFLAGS += $(DEBUG_CFLAGS)
debug: all
	@echo ""
	@echo "  Debug build ready: build/exploidus.elf"
	@echo "  Run:  make qemu-dbg"

qemu-dbg: build/exploidus.elf
	@echo "[QEMU] waiting for GDB on :1234 ..."
	qemu-system-x86_64 \
	    -kernel build/exploidus.elf \
	    -m 256M \
	     \
	    -s -S &
	gdb build/exploidus.elf \
	    -ex "set architecture i386:x86-64:intel" \
	    -ex "target remote :1234" \
	    -ex "b kernel_main" \
	    -ex "continue"


# ISO


iso: build/exploidus.iso

build/exploidus.iso: build/exploidus.elf build/disk.img
	@mkdir -p iso/boot/grub
	@cp build/exploidus.elf iso/boot/exploidus.elf
	@cp build/disk.img iso/boot/disk.img
	@echo 'insmod efi_gop'                        >  iso/boot/grub/grub.cfg
	@echo 'insmod efi_uga'                        >> iso/boot/grub/grub.cfg
	@echo 'insmod all_video'                      >> iso/boot/grub/grub.cfg
	@echo 'insmod vbe'                            >> iso/boot/grub/grub.cfg
	@echo 'insmod vga'                            >> iso/boot/grub/grub.cfg
	@echo 'insmod font'                           >> iso/boot/grub/grub.cfg
	@echo 'set gfxmode=1920x1080x32,1366x768x32,1024x768x32,800x600x32,auto' >> iso/boot/grub/grub.cfg
	@echo 'set gfxpayload=keep'                   >> iso/boot/grub/grub.cfg
	@echo 'set timeout=2'                         >> iso/boot/grub/grub.cfg
	@echo 'menuentry "Exploidus (Live Ramdisk - UEFI / BIOS)" {' >> iso/boot/grub/grub.cfg
	@echo '    multiboot2 /boot/exploidus.elf'    >> iso/boot/grub/grub.cfg
	@echo '    module2 /boot/disk.img disk'       >> iso/boot/grub/grub.cfg
	@echo '    boot'                              >> iso/boot/grub/grub.cfg
	@echo '}'                                     >> iso/boot/grub/grub.cfg
	@echo 'menuentry "Exploidus (Direct Disk)" {'  >> iso/boot/grub/grub.cfg
	@echo '    multiboot2 /boot/exploidus.elf'    >> iso/boot/grub/grub.cfg
	@echo '    boot'                              >> iso/boot/grub/grub.cfg
	@echo '}'                                     >> iso/boot/grub/grub.cfg
	grub-mkrescue -o build/exploidus.iso iso
	@echo "[ISO] build/exploidus.iso ready"


# QEMU TARGETS


qemu: build/exploidus.elf
	qemu-system-x86_64 \
	    -kernel build/exploidus.elf \
	    -m 256M \
	    -device piix3-usb-uhci -device usb-tablet \
	    -serial stdio

qemu-vga: build/exploidus.elf
	qemu-system-x86_64 \
	    -kernel build/exploidus.elf \
	    -m 256M \
	    -device piix3-usb-uhci -device usb-tablet \
	    -vga virtio -serial stdio

qemu-iso: build/exploidus.iso
	qemu-system-x86_64 \
	    -cdrom build/exploidus.iso \
            -netdev user,id=n0 \
            -device e1000,netdev=n0 \
	    -m 256M \
	    -serial stdio \
            


# CLEAN


clean:
	rm -rf build iso
	@echo "[CLN] workspace clean"

# DISK IMAGE


build/disk.img: tools/mkexfs.py build/userspace/bin/hello.elf build/userspace/bin/auditd.elf build/userspace/bin/init.elf build/userspace/bin/httpd.elf build/userspace/bin/httptest.elf build/userspace/shell/exploish.elf build/userspace/bin/rahu.elf build/userspace/compositor/compositor.elf build/userspace/bin/gui_demo.elf build/userspace/bin/terminal.elf build/userspace/bin/exfiles.elf build/userspace/bin/exeditor.elf build/userspace/lua/lua.elf build/userspace/bin/sigtest.elf build/userspace/bin/chmodtest.elf build/userspace/bin/gidtest.elf build/userspace/bin/udptest.elf build/userspace/bin/aslrtest.elf build/userspace/bin/exectarget.elf build/userspace/bin/exectest.elf build/userspace/bin/sshd.elf build/userspace/yolish/ys.elf userspace/yolish/sysinfo.y
	@mkdir -p $(dir $@)
	@echo "[DISK] Creating 64M ExFS disk image..."
	@qemu-img create -f raw build/disk.img 64M
	@python3 tools/mkexfs.py build/disk.img build/userspace/bin/hello.elf build/userspace/bin/auditd.elf build/userspace/bin/init.elf build/userspace/bin/httpd.elf build/userspace/bin/httptest.elf build/userspace/shell/exploish.elf build/userspace/bin/rahu.elf build/userspace/compositor/compositor.elf build/userspace/bin/gui_demo.elf build/userspace/bin/terminal.elf build/userspace/bin/exfiles.elf build/userspace/bin/exeditor.elf build/userspace/lua/lua.elf build/userspace/bin/sigtest.elf build/userspace/bin/chmodtest.elf build/userspace/bin/gidtest.elf build/userspace/bin/udptest.elf build/userspace/bin/aslrtest.elf build/userspace/bin/exectarget.elf build/userspace/bin/exectest.elf build/userspace/bin/sshd.elf build/userspace/yolish/ys.elf userspace/yolish/sysinfo.y
	@echo "[DISK] build/disk.img ready"

qemu-disk: build/exploidus.iso build/disk.img
	qemu-system-x86_64 \
	    -cdrom build/exploidus.iso \
	    -netdev user,id=n0,hostfwd=tcp::8080-:80,hostfwd=tcp::2222-:22 \
	    -device e1000,netdev=n0 \
	    -drive file=build/disk.img,format=raw,if=ide,index=0 \
	    -m 256M \
	    -device piix3-usb-uhci \
	    -serial stdio \
	    -accel kvm -accel tcg,thread=multi \
	    -cpu qemu64,+rdrand \
	    -object filter-dump,id=f1,netdev=n0,file=/tmp/qemu-net.pcap

# Same as qemu-disk, but swaps usb-tablet for a usb-storage device
# (backed by a small throwaway raw image) so the UHCI driver's
# mass-storage/SCSI-INQUIRY code path has something to talk to.
build/usbstick.img:
	dd if=/dev/zero of=build/usbstick.img bs=1M count=8

# One-off verification target for the multi-block bitmap fix (see
# bitmap_size in kernel/fs/exfs/exfs.h): builds a separate 200 MiB
# disk image -- well past the 128 MiB (32768-block) size where a
# single bitmap block stops being enough -- using the same ELFs the
# normal build/disk.img gets, boots against IT instead, and leaves
# it in place afterward for `python3 tools/fsck.py build/bigdisk.img`
# to check offline. Deliberately NOT wired into build/disk.img or the
# `all`/`qemu-disk` targets: this is much bigger and slower to boot
# than the normal 64 MiB dev image, so keeping it separate means
# everyday `make`/`make qemu-disk` stays fast. Re-run
# `make bigdisk-test` any time to rebuild it from the current ELFs.
build/bigdisk.img: tools/mkexfs.py build/userspace/bin/hello.elf build/userspace/bin/auditd.elf build/userspace/bin/init.elf build/userspace/bin/httpd.elf build/userspace/bin/httptest.elf build/userspace/shell/exploish.elf build/userspace/bin/rahu.elf build/userspace/compositor/compositor.elf build/userspace/bin/gui_demo.elf build/userspace/bin/terminal.elf build/userspace/bin/exfiles.elf build/userspace/bin/exeditor.elf build/userspace/lua/lua.elf build/userspace/bin/sigtest.elf build/userspace/bin/chmodtest.elf build/userspace/bin/gidtest.elf build/userspace/bin/udptest.elf build/userspace/bin/aslrtest.elf build/userspace/bin/exectarget.elf build/userspace/bin/exectest.elf build/userspace/bin/sshd.elf build/userspace/yolish/ys.elf userspace/yolish/sysinfo.y
	@dd if=/dev/zero of=build/bigdisk.img bs=1M count=200 2>/dev/null
	@python3 tools/mkexfs.py build/bigdisk.img build/userspace/bin/hello.elf build/userspace/bin/auditd.elf build/userspace/bin/init.elf build/userspace/bin/httpd.elf build/userspace/bin/httptest.elf build/userspace/shell/exploish.elf build/userspace/bin/rahu.elf build/userspace/compositor/compositor.elf build/userspace/bin/gui_demo.elf build/userspace/bin/terminal.elf build/userspace/bin/exfiles.elf build/userspace/bin/exeditor.elf build/userspace/lua/lua.elf build/userspace/bin/sigtest.elf build/userspace/bin/chmodtest.elf build/userspace/bin/gidtest.elf build/userspace/bin/udptest.elf build/userspace/bin/aslrtest.elf build/userspace/bin/exectarget.elf build/userspace/bin/exectest.elf build/userspace/bin/sshd.elf build/userspace/yolish/ys.elf userspace/yolish/sysinfo.y
	@echo "[DISK] build/bigdisk.img ready (200 MiB, past the 32768-block bitmap threshold)"

bigdisk-test: build/exploidus.iso build/bigdisk.img
	qemu-system-x86_64 \
	    -cdrom build/exploidus.iso \
	    -netdev user,id=n0,hostfwd=tcp::8080-:80,hostfwd=tcp::2222-:22 \
	    -device e1000,netdev=n0 \
	    -drive file=build/bigdisk.img,format=raw,if=ide,index=0 \
	    -m 256M \
	    -device piix3-usb-uhci \
	    -serial stdio \
	    -accel kvm -accel tcg,thread=multi \
	    -cpu qemu64,+rdrand \
	    -object filter-dump,id=f1,netdev=n0,file=/tmp/qemu-net.pcap

qemu-usb-storage-test: build/exploidus.iso build/disk.img build/usbstick.img
	qemu-system-x86_64 \
	    -cdrom build/exploidus.iso \
	    -netdev user,id=n0,hostfwd=tcp::8080-:80,hostfwd=tcp::2222-:22 \
	    -device e1000,netdev=n0 \
	    -drive file=build/disk.img,format=raw,if=ide,index=0 \
	    -m 256M \
	    -device piix3-usb-uhci \
	    -drive if=none,id=usbstick,file=build/usbstick.img,format=raw \
	    -device usb-storage,drive=usbstick \
	    -serial stdio \
	    -accel kvm -accel tcg,thread=multi \
	    -cpu qemu64,+rdrand

qemu-gui: build/exploidus.iso build/disk.img
	qemu-system-x86_64 \
	    -cdrom build/exploidus.iso \
	    -netdev user,id=n0 \
	    -device e1000,netdev=n0 \
	    -drive file=build/disk.img,format=raw,if=ide,index=0 \
	    -m 256M \
	    -device piix3-usb-uhci \
	    -vga std \
	    -serial stdio \
	    -accel kvm -accel tcg,thread=multi \
	    -cpu qemu64,+rdrand \
	    -object filter-dump,id=f1,netdev=n0,file=/tmp/qemu-net.pcap

qemu-run: build/exploidus.iso build/disk.img
	qemu-system-x86_64 \
	    -cdrom build/exploidus.iso \
            -netdev user,id=n0 \
            -device e1000,netdev=n0 \
	    -drive file=build/disk.img,format=raw,if=ide,index=0 \
	    -m 256M \
	    -net nic,model=e1000 -net user \
	     -cpu qemu64,+rdrand \
	    -object filter-dump,id=f1,netdev=n0,file=/tmp/qemu-net.pcap \
	    -device piix3-usb-uhci -device usb-tablet \
	    -serial file:/tmp/serial.log \
	    -vga virtio -display gtk,grab-on-hover=off 

# Hello binary blob
build/hello_blob.o: build/userspace/bin/hello.elf
	@echo "[BIN] embedding hello blob"
	x86_64-elf-objcopy -I binary -O elf64-x86-64 -B i386:x86-64 $< $@

build/init_blob.o: build/userspace/bin/init.elf
	@echo "[BIN] embedding init blob"
	x86_64-elf-objcopy -I binary -O elf64-x86-64 -B i386:x86-64 $< $@
#  Yolish interpreter 
YOLISH_SRCS := userspace/yolish/lexer.c \
               userspace/yolish/parser.c \
               userspace/yolish/eval.c   \
               userspace/yolish/main.c
YOLISH_OBJS := $(patsubst %.c, build/%.o, $(YOLISH_SRCS))

build/userspace/yolish/%.o: userspace/yolish/%.c
	@mkdir -p $(dir $@)
	@echo "[CC]  yolish: $<"
	$(CC) $(SHELL_CFLAGS) -Iuserspace/yolish -Iuserspace/libc -c $< -o $@

build/userspace/yolish/ys.elf: $(SA_OBJS) $(YOLISH_OBJS) build/userspace/libc/stack_protector.o userspace/bin/pie.ld
	@mkdir -p $(dir $@)
	@echo "[LD]  ys -> $@"
	$(LD) -T userspace/bin/pie.ld $(PIE_LDFLAGS) -o $@ $(SA_OBJS) $(YOLISH_OBJS) build/userspace/libc/stack_protector.o