#include "init.h"
#include "print.h"
#include "interrupt.h"
#include "timer.h"
#include "memory.h"
#include "thread.h"
#include "console.h"
#include "keyboard.h"
#include "tss.h"
#include "syscall-init.h"
#include "ide.h"

/* 负责初始化所有模块 */
void init_all() {
    put_str("init_all\n");
    idt_init();         // 中断初始化
    mem_init();         // 内存管理系统(需早于 thread_init, 以便创建 idle 线程)
    thread_init();      // 初始化线程相关结构并创建 idle
    timer_init();       // 定时器初始化
    console_init();     // 终端初始化
    keyboard_init();    // 键盘初始化
    tss_init();         // tss 初始化
    syscall_init();     // 初始化系统调用
    ide_init();         // 硬盘通道与设备初始化
}
