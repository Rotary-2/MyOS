# 12.3 用户输出：write 和 printf

这一节让用户进程通过 `int 0x80` 输出自己的 PID 和文本。目录编号接续已有 `12/1`，知识点对应课件 12.3。

## 这次补了什么

- 接入已有的 write 处理函数，修正 `syscall_init.c` 文件名并把 stdio 加入链接。
- printf 支持 `%d`、`%u`、`%x`、`%c`、`%s`、`%%`；未知格式原样保留，孤立 `%` 正常结束。
- 增加 snprintf/vsnprintf，缓冲区截断仍返回所需长度；printf 最多输出 1023 字符。
- 用编译器提供的可变参数机制取参，补上最小负数、空串、空指针和容量边界测试。
- 修复用户启动栈的字节偏移、头文件中的重复全局定义、中断回调声明和 IDT 入口数组越界读取。
- 引导时先关中断，每读完一个 ATA 扇区重新等待 DRQ。
- 裸 make 可以并行构建镜像，检查 MBR/loader/内核大小，自动跟踪头文件依赖。现有镜像不截断，但引导及内核扇区会按本节布局更新。

## 运行

准备 Linux/WSL 的 GCC、binutils、Make、NASM、QEMU x86：

```bash
make -j4
make run
make -C ../../tests/stdio test
```

QEMU 可通过 `QEMU` 和 `QEMUFLAGS` 指定。Bochs 使用 `make run-bochs`，需要自己提供配置文件。

## 已验证

2026-12-13，Ubuntu-Lab WSL，NASM 3.01，QEMU 10.2.1，32 MiB 内存，IDE 原始磁盘：

- 清理本节 build 后 `make -j4` 生成 ELF、MBR、loader 和 60 MiB 镜像。
- `make -C tests/stdio run` 返回 `stdio tests: OK`。
- QEMU 无显示模式启动4秒后，经monitor停止并读取 `0xb8000` 开始4000字节的VGA显存，得到以下输出：

```text
syscall_init done
 main_pid:0x1
user_prog_a: pid=2, hello from program A
user_prog_b: pid=0x3, hello from program B
```

这是本节用户输出的启动冒烟验证。尚未完成系统调用号加固、用户指针检查、严格内核隔离，也不代表堆、文件系统或后续调度策略已经实现。编译仍有部分历史声明告警，后续按知识点清理。
