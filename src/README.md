# MyOS 内核源码

当前目录从 13.2 开始作为统一代码主干持续迭代，不再按章节复制新目录，每完成一小节提交并打 tag。

当前已完成：
- 实模式 MBR 和 loader 引导，进入保护模式并开启分页（入口固定 0xc0001500，main 必须排在 kernel/main.c 首位）
- 物理与虚拟内存位图管理、堆内存分配（arena 7 档小块 + 大块连续页 + 整页自动回收）
- 中断与 8259A 初始化、PIT 8253 100Hz 定时中断、键盘驱动和环形队列
- 内核线程、idle 线程、thread_yield、mtime_sleep 和用户进程上下文切换
- int 0x80 系统调用（getpid、write、malloc、free）和用户态 printf / 内核 printk
- 中断驱动 IDE 硬盘读写、IDENTIFY 硬盘信息读取和 MBR/EBR 分区表扫描

编译运行（统一使用 QEMU）：

```bash
make -j4
make run
```

测试结果：
2026-12-13 在 Ubuntu-Lab WSL + QEMU 10.2.1（32MB 内存，主从双盘）下跑通，sda/sdb 信息、sdb1/sdb5–sdb9 分区扫描以及扇区写读回校验都通过：

```text
ide_init start
ide_init done: hd_cnt=2 ch=1
disk sda: QEMU HARDDISK, sectors=122880 (60MB)
disk sdb: QEMU HARDDISK, sectors=163296 (79MB)
partitions:
  sdb1: start=63 cnt=32193
  sdb5: start=32319 cnt=18081
  sdb6: start=50463 cnt=22113
  sdb7: start=72639 cnt=26145
  sdb8: start=98847 cnt=30177
  sdb9: start=129087 cnt=34209
sdb rw test: OK
```
