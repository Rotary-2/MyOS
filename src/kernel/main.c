#include "print.h"
#include "init.h"
#include "interrupt.h"
#include "console.h"
#include "process.h"
#include "syscall-init.h"
#include "syscall.h"
#include "stdio.h"
#include "memory.h"
#include "thread.h"
#include "timer.h"
#include "ide.h"
#include "fs.h"
#include "super_block.h"
#include "stdio-kernel.h"

/* main 必须放在本文件第一个函数位置, 确保其位于内核入口 0xc0001500 */
int main(void) {
    put_str("I am kernel\n");
    init_all();

    /* 开中断后扫描硬盘分区, 首次启动格式化并挂载 sdb1, 二次启动直接识别已有文件系统 */
    intr_enable();
    ide_scan_disks();
    filesys_init();

    if (cur_part != NULL && cur_part->sb != NULL && cur_part->sb->magic == FS_MAGIC) {
        printk("fs ready: %s data_lba=%u\n", cur_part->name, cur_part->sb->data_start_lba);
    } else {
        printk("fs ready: FAIL\n");
    }

    while (1) {
        thread_yield();
    }

    return 0;
}
