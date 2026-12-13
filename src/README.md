# MyOS 内核源码

当前目录从 13.2 开始作为统一代码主干持续迭代，不再按章节复制新目录，每完成一小节提交并打 tag。

当前已完成：
- 实模式 MBR 和 loader 引导，进入保护模式并开启分页（入口固定 0xc0001500，main 必须排在 kernel/main.c 首位）
- 物理与虚拟内存位图管理、堆内存分配（arena 7 档小块 + 大块连续页 + 整页自动回收）
- 中断与 8259A 初始化、PIT 8253 100Hz 定时中断、键盘驱动和环形队列
- 内核线程、idle 线程、thread_yield、mtime_sleep 和用户进程上下文切换
- int 0x80 系统调用（getpid、write、malloc、free）和用户态 printf / 内核 printk
- 中断驱动 IDE 硬盘读写（逐扇区 PIO 握手兼容 QEMU）、IDENTIFY 和 MBR/EBR 分区扫描
- 文件系统超级块、inode、目录项结构，从盘分区格式化与默认挂载 sdb1

编译运行（统一使用 QEMU）：

```bash
make -j4
make run
```

测试结果：
2026-12-13 在 Ubuntu-Lab WSL + QEMU 10.2.1（32MB 内存，主从双盘）下完成两次连续启动验证：首次启动格式化全部 6 个分区并挂载 sdb1，重启后全部识别为已有文件系统并直接挂载：

```text
# 首次启动
format sdb1 done: data_lba=682
format sdb5 done: data_lba=32935
format sdb6 done: data_lba=51080
format sdb7 done: data_lba=73257
format sdb8 done: data_lba=99466
format sdb9 done: data_lba=129707
mount sdb1 done: magic=0x19590318
fs ready: sdb1 data_lba=682

# 二次启动
sdb1 has fs
sdb5 has fs
sdb6 has fs
sdb7 has fs
sdb8 has fs
sdb9 has fs
mount sdb1 done: magic=0x19590318
fs ready: sdb1 data_lba=682
```
