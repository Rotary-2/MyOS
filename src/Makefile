ROOT_DIR = ./
BUILD_DIR = $(ROOT_DIR)build/
BOOT_DIR = $(ROOT_DIR)boot/
BOOT_INC = $(BOOT_DIR)include/

ENTRY_POINT = 0xc0001500

QEMU ?= qemu-system-i386
QEMUFLAGS ?= -m 32
DISKIMG = $(ROOT_DIR)hd60M.img
SLAVEIMG = $(ROOT_DIR)hd80M.img
MKDISK = python3 $(ROOT_DIR)scripts/mkdisk.py

AS = nasm
CC = gcc
LD = ld
LIB = -I lib/ -I lib/kernel/ -I lib/user/ -I kernel/ -I device/ -I thread/ -I userprog/ -I fs/
ASFLAGS = -f elf
CFLAGS = -m32 -Wall $(LIB) -c -MMD -MP -fno-builtin \
         -fno-stack-protector \
         -fno-pic -fno-pie \
         -nostdlib -nostdinc \
         -W -Wstrict-prototypes -Wmissing-prototypes
LDFLAGS = -m elf_i386 -Ttext $(ENTRY_POINT) -e main -Map $(BUILD_DIR)/kernel.map
OBJS = $(BUILD_DIR)/main.o $(BUILD_DIR)/init.o $(BUILD_DIR)/interrupt.o \
       $(BUILD_DIR)/timer.o $(BUILD_DIR)/kernel.o $(BUILD_DIR)/print.o \
       $(BUILD_DIR)/debug.o $(BUILD_DIR)/memory.o $(BUILD_DIR)/bitmap.o \
       $(BUILD_DIR)/string.o $(BUILD_DIR)/thread.o $(BUILD_DIR)/list.o \
       $(BUILD_DIR)/switch.o $(BUILD_DIR)/console.o $(BUILD_DIR)/sync.o \
       $(BUILD_DIR)/keyboard.o $(BUILD_DIR)/ioqueue.o $(BUILD_DIR)/tss.o \
       $(BUILD_DIR)/process.o $(BUILD_DIR)/syscall.o $(BUILD_DIR)/syscall_init.o \
       $(BUILD_DIR)/stdio.o $(BUILD_DIR)/stdio-kernel.o $(BUILD_DIR)/ide.o \
       $(BUILD_DIR)/fs.o

# 让裸 make 也构建完整镜像, 而不是只构建 Makefile 中的第一个目标。
.DEFAULT_GOAL := all
-include $(wildcard $(BUILD_DIR)/*.d)
.PHONY: all build image disk slave-disk mbr loader kernel_hd mk_dir clean run run-qemu

##############    目录准备     ###############
# 所有目标都用 order-only 依赖 mk_dir, 因此 make -j 时目录一定先建好。
mk_dir:
	@mkdir -p $(BUILD_DIR)

##############    60MiB 磁盘镜像     ###############
# 只在镜像不存在时创建; 已存在时绝不截断, 只做无损扩容, 保留用户已有数据。
disk:
	@if [ ! -f $(DISKIMG) ]; then \
		echo "  DISK    $(DISKIMG) (60 MiB)"; \
		dd if=/dev/zero of=$(DISKIMG) bs=1M count=60 status=none; \
	elif [ $$(stat -c %s $(DISKIMG)) -lt 62914560 ]; then \
		echo "  EXTEND  $(DISKIMG) to 60 MiB (existing data kept)"; \
		truncate -s 60M $(DISKIMG); \
	fi

##############    80MiB 从盘镜像(MBR+EBR)    ###############
# 只在从盘不存在时创建, 避免覆盖已有分区或文件系统数据。
slave-disk:
	@if [ ! -f $(SLAVEIMG) ]; then \
		echo "  SLAVE   $(SLAVEIMG) (162x16x63)"; \
		$(MKDISK) $(SLAVEIMG); \
	fi

##############    c代码编译     ###############
$(BUILD_DIR)/main.o: kernel/main.c lib/kernel/print.h \
        lib/stdint.h kernel/init.h lib/stdio.h | mk_dir
	$(CC) $(CFLAGS) $< -o $@

$(BUILD_DIR)/init.o: kernel/init.c kernel/init.h lib/kernel/print.h \
        lib/stdint.h kernel/interrupt.h device/timer.h | mk_dir
	$(CC) $(CFLAGS) $< -o $@

$(BUILD_DIR)/interrupt.o: kernel/interrupt.c kernel/interrupt.h \
        lib/stdint.h kernel/global.h lib/kernel/io.h lib/kernel/print.h | mk_dir
	$(CC) $(CFLAGS) $< -o $@

$(BUILD_DIR)/timer.o: device/timer.c device/timer.h lib/stdint.h \
        lib/kernel/io.h lib/kernel/print.h | mk_dir
	$(CC) $(CFLAGS) $< -o $@

$(BUILD_DIR)/debug.o: kernel/debug.c kernel/debug.h \
        lib/kernel/print.h lib/stdint.h kernel/interrupt.h | mk_dir
	$(CC) $(CFLAGS) $< -o $@

$(BUILD_DIR)/string.o: lib/string.c lib/string.h lib/stdint.h kernel/global.h \
        lib/stdint.h kernel/debug.h | mk_dir
	$(CC) $(CFLAGS) $< -o $@

$(BUILD_DIR)/bitmap.o: lib/kernel/bitmap.c lib/kernel/bitmap.h \
        kernel/global.h lib/stdint.h lib/string.h lib/stdint.h \
        lib/kernel/print.h kernel/interrupt.h kernel/debug.h | mk_dir
	$(CC) $(CFLAGS) $< -o $@

$(BUILD_DIR)/memory.o: kernel/memory.c kernel/memory.h lib/stdint.h lib/kernel/bitmap.h \
        kernel/global.h kernel/global.h kernel/debug.h lib/kernel/print.h \
        lib/kernel/io.h kernel/interrupt.h lib/string.h lib/stdint.h | mk_dir
	$(CC) $(CFLAGS) $< -o $@

$(BUILD_DIR)/thread.o: thread/thread.c thread/thread.h lib/stdint.h lib/kernel/list.h \
        kernel/global.h lib/string.h lib/stdint.h kernel/debug.h \
        kernel/interrupt.h lib/kernel/print.h kernel/memory.h \
        lib/kernel/bitmap.h userprog/process.h thread/thread.h | mk_dir
	$(CC) $(CFLAGS) $< -o $@

$(BUILD_DIR)/list.o: lib/kernel/list.c lib/kernel/list.h kernel/global.h lib/stdint.h \
        kernel/interrupt.h | mk_dir
	$(CC) $(CFLAGS) $< -o $@

$(BUILD_DIR)/console.o: device/console.c device/console.h lib/stdint.h \
        lib/kernel/print.h thread/sync.h lib/kernel/list.h kernel/global.h \
        thread/thread.h thread/thread.h | mk_dir
	$(CC) $(CFLAGS) $< -o $@

$(BUILD_DIR)/sync.o: thread/sync.c thread/sync.h lib/kernel/list.h kernel/global.h \
        lib/stdint.h thread/thread.h lib/string.h lib/stdint.h kernel/debug.h \
        kernel/interrupt.h | mk_dir
	$(CC) $(CFLAGS) $< -o $@

$(BUILD_DIR)/keyboard.o: device/keyboard.c device/keyboard.h lib/kernel/print.h \
        lib/stdint.h kernel/interrupt.h lib/kernel/io.h device/ioqueue.h \
        thread/thread.h lib/kernel/list.h kernel/global.h thread/sync.h \
        thread/thread.h | mk_dir
	$(CC) $(CFLAGS) $< -o $@

$(BUILD_DIR)/ioqueue.o: device/ioqueue.c device/ioqueue.h lib/stdint.h thread/thread.h \
        lib/kernel/list.h kernel/global.h thread/sync.h thread/thread.h kernel/interrupt.h \
        kernel/debug.h | mk_dir
	$(CC) $(CFLAGS) $< -o $@

$(BUILD_DIR)/tss.o: userprog/tss.c userprog/tss.h thread/thread.h lib/stdint.h \
        lib/kernel/list.h kernel/global.h lib/string.h lib/stdint.h \
        lib/kernel/print.h | mk_dir
	$(CC) $(CFLAGS) $< -o $@

$(BUILD_DIR)/process.o: userprog/process.c userprog/process.h thread/thread.h \
        lib/stdint.h lib/kernel/list.h kernel/global.h kernel/debug.h \
        kernel/memory.h lib/kernel/bitmap.h userprog/tss.h kernel/interrupt.h \
        lib/string.h lib/stdint.h | mk_dir
	$(CC) $(CFLAGS) $< -o $@

$(BUILD_DIR)/syscall.o: lib/user/syscall.c lib/user/syscall.h lib/stdint.h | mk_dir
	$(CC) $(CFLAGS) $< -o $@

# 源文件名是 syscall_init.c(下划线), 头文件是 syscall-init.h, 不要混用。
$(BUILD_DIR)/syscall_init.o: userprog/syscall_init.c userprog/syscall-init.h \
        lib/stdint.h lib/user/syscall.h lib/kernel/print.h thread/thread.h \
        lib/kernel/list.h kernel/global.h lib/kernel/bitmap.h kernel/memory.h | mk_dir
	$(CC) $(CFLAGS) $< -o $@

$(BUILD_DIR)/stdio.o: lib/stdio.c lib/stdio.h lib/stdint.h \
        kernel/interrupt.h kernel/global.h lib/string.h lib/user/syscall.h \
        lib/kernel/print.h | mk_dir
	$(CC) $(CFLAGS) $< -o $@

$(BUILD_DIR)/stdio-kernel.o: lib/kernel/stdio-kernel.c lib/kernel/stdio-kernel.h \
        lib/stdio.h device/console.h | mk_dir
	$(CC) $(CFLAGS) $< -o $@

$(BUILD_DIR)/ide.o: device/ide.c device/ide.h lib/stdint.h thread/sync.h \
        lib/kernel/list.h lib/kernel/bitmap.h lib/stdio.h lib/kernel/stdio-kernel.h \
        kernel/debug.h kernel/global.h kernel/interrupt.h | mk_dir
	$(CC) $(CFLAGS) $< -o $@

$(BUILD_DIR)/fs.o: fs/fs.c fs/fs.h fs/super_block.h fs/inode.h fs/dir.h \
        device/ide.h kernel/memory.h lib/string.h lib/kernel/stdio-kernel.h \
        kernel/debug.h kernel/global.h | mk_dir
	$(CC) $(CFLAGS) $< -o $@

##############    汇编代码编译    ###############
$(BUILD_DIR)/kernel.o: kernel/kernel.s | mk_dir
	$(AS) $(ASFLAGS) $< -o $@

$(BUILD_DIR)/print.o: lib/kernel/print.s | mk_dir
	$(AS) $(ASFLAGS) $< -o $@

$(BUILD_DIR)/switch.o: thread/switch.s | mk_dir
	$(AS) $(ASFLAGS) $< -o $@

##############    链接所有目标文件    #############
$(BUILD_DIR)/kernel.bin: $(OBJS) | mk_dir
	$(LD) $(LDFLAGS) $^ -o $@

$(BUILD_DIR)/mbr.bin: $(BOOT_DIR)mbr.s | mk_dir
	nasm -I $(BOOT_INC) -o $@ $<

$(BUILD_DIR)/loader.bin: $(BOOT_DIR)loader.s | mk_dir
	nasm -I $(BOOT_INC) -o $@ $<

##############    写入硬盘    ##############
# 单独的 mbr/loader/kernel_hd 目标保留, 方便按需重写某一个区域。
mbr: $(BUILD_DIR)/mbr.bin | disk
	dd if=$< of=$(DISKIMG) bs=512 count=1 conv=notrunc status=none

loader: $(BUILD_DIR)/loader.bin | disk
	dd if=$< of=$(DISKIMG) bs=512 count=4 seek=2 conv=notrunc status=none

kernel_hd: $(BUILD_DIR)/kernel.bin | disk
	dd if=$< of=$(DISKIMG) bs=512 count=200 seek=9 conv=notrunc status=none

# 一次把 MBR、loader、kernel 写入镜像, 避免 make -j 时多个 dd 竞争同一文件。
image: $(BUILD_DIR)/kernel.bin $(BUILD_DIR)/mbr.bin $(BUILD_DIR)/loader.bin | disk
	@size=$$(stat -c %s $(BUILD_DIR)/kernel.bin); \
	if [ $$size -gt 102400 ]; then \
		echo "kernel.bin exceeds the 200-sector loader limit" >&2; exit 1; \
	fi
	@test $$(stat -c %s $(BUILD_DIR)/mbr.bin) -eq 512
	@test $$(stat -c %s $(BUILD_DIR)/loader.bin) -le 2048
	dd if=$(BUILD_DIR)/mbr.bin of=$(DISKIMG) bs=512 count=1 conv=notrunc status=none
	dd if=$(BUILD_DIR)/loader.bin of=$(DISKIMG) bs=512 count=4 seek=2 conv=notrunc status=none
	dd if=$(BUILD_DIR)/kernel.bin of=$(DISKIMG) bs=512 count=200 seek=9 conv=notrunc status=none
	@echo "  IMAGE   $(DISKIMG) ready"

clean:
	rm -f $(BUILD_DIR)/*.o $(BUILD_DIR)/*.bin $(BUILD_DIR)/*.map $(BUILD_DIR)/*.d
	@rmdir $(BUILD_DIR) 2>/dev/null || true

build: $(BUILD_DIR)/kernel.bin

all: image slave-disk

run: all
	$(QEMU) $(QEMUFLAGS) -drive file=$(DISKIMG),format=raw,if=ide,index=0 -drive file=$(SLAVEIMG),format=raw,if=ide,index=1 -boot c

run-qemu: run
