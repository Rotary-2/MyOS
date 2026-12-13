# 13.2 IDE 初始化、idle/yield 和 mtime_sleep

这一节把写 IDE 硬盘驱动前的基础设施搭好，顺手修了定时器分频的 bug。

主要改动：
- 新增内核打印函数 printk（lib/kernel/stdio-kernel.h 和 .c），直接复用 lib/stdio.h 里的 va_list 和有界 vsnprintf
- 新增 device/ide.h 和 ide.c，定义分区、硬盘和 IDE 通道结构体，按 0x475 的硬盘数量初始化通道端口（0x1f0 / 0x170）、中断号（0x2e / 0x2f）、锁、信号量和设备名
- interrupt.c 开放主片 IRQ0、IRQ1、IRQ2（0xf8）和从片 IRQ14（0xbf）
- thread.c 加上 idle 线程（就绪队列为空时执行 sti; hlt，避免忙等）和主动让出 CPU 的 thread_yield
- timer.c 修了 PIT 8253 高字节写入先转 uint8_t 再右移导致高字节恒为 0 的 bug，并实现了毫秒级休眠 mtime_sleep
- init.c 把 mem_init 挪到 thread_init 前面，因为创建 idle 线程需要分配 PCB 页
- Makefile 去掉了 bochs 相关目标，统一只用 QEMU

编译运行：

```bash
make -j4
make run
```

测试结果：
2026-12-13 在 Ubuntu-Lab WSL + QEMU 10.2.1（32MB 内存，主从双盘）下跑通，新增代码零警告，入口 0xc0001500：

```text
ide_init start
ide_init done: hd_cnt=2 channel_cnt=1
k_thread_a: s32 OK s256 OK a32=0xC013500C a256=0xC013500C
k_thread_a: big2048 OK null OK big=0xC013500C
k_thread_b: s32 OK s256 OK a32=0xC013500C a256=0xC013500C
k_thread_b: big2048 OK null OK big=0xC013500C
u_prog_a: pid=5 s32 OK s256 OK a32=0x804800C a256=0x804800C
u_prog_a: pid=5 big2048 OK null OK big=0x804800C
u_prog_b: pid=6 s32 OK s256 OK a32=0x804800C a256=0x804800C
u_prog_b: pid=6 big2048 OK null OK big=0x804800C
main: pid=1 ide_ch=1 sleep_dt=128
```
