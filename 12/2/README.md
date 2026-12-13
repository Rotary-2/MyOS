# 12.3 用户输出 write 和 printf

这一节让用户进程通过 int 0x80 输出自己的 PID 和字符串，顺便修了几处之前遗留的构建和内存边界问题。

主要改动：
- 接通 sys_write，修正 syscall_init.c 文件名，把 stdio 加入链接
- printf 支持 %d、%u、%x、%c、%s、%%，加上 snprintf 和 vsnprintf 处理缓冲区截断
- 改用编译器自带的可变参数机制，补了 tests/stdio 和 tests/bitmap 的宿主测试
- 修复启动栈偏移、头文件重复定义、IDT 入口越界和位图扫描越界问题
- 引导读盘时先关中断，每读一个扇区重新等 DRQ

编译运行（统一使用 QEMU）：

```bash
make -j4
make run
```

测试结果：
2026-12-13 在 Ubuntu-Lab WSL + QEMU 10.2.1（32MB 内存）下跑通，tests/stdio 和 tests/bitmap 都输出 OK，启动后两个用户进程分别打印 PID 2 和 PID 3：

```text
syscall_init done
 main_pid:0x1
user_prog_a: pid=2, hello from program A
user_prog_b: pid=0x3, hello from program B
```
