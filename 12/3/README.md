# 12.4 堆内存管理：arena、sys_malloc/sys_free 与 malloc/free

这一节在分页和用户进程的基础上加入堆内存分配。目录编号接续 `12/2`，知识点对应课件 12.4。

## 这次补了什么

- 在 `kernel/memory.h` 中定义 `struct mem_block`、`struct mem_block_desc` 和 `DESC_CNT`，把小块按 16、32、64、128、256、512、1024 字节分成 7 档，每档用一条 `free_list` 管理空闲块。
- 用 arena 管理每个 4 KiB 页：页首保存 `struct arena`（所属描述符、空闲块数或页数、`large` 标记），其余空间按描述符的 `block_size` 切块。小块从 `free_list` 弹出并清零；释放时把块挂回链表，整页所有块都空闲后回收该页。
- 大于 1024 字节的请求走大块路径，按 `size + sizeof(struct arena)` 向上取整申请连续页，页首 arena 记录页数并标记 `large`，返回 arena 之后的地址；释放时按记录的页数整段归还。
- 实现 `sys_malloc`/`sys_free`：根据 `running_thread()->pgdir` 判断当前是内核线程还是用户进程，分别使用内核内存池与 `k_block_descs`，或用户内存池与进程自己的 `u_block_desc`；分配和释放都由对应内存池的锁保护。
- 增加 `PF_USER` 虚拟地址分配：用户堆从当前进程的 `userprog_vaddr` 位图中取页，并排除用户栈所在页；`get_user_pages`、`get_a_page` 负责把虚拟页、物理页和页表项关联起来。
- 补齐失败回滚：用户虚拟地址越过用户栈边界时回滚刚设置的位图位；物理页或页表页分配失败时归还已申请页、清除 PTE 并清除虚拟地址位图；`page_table_add` 在页表页分配失败时返回布尔值，避免继续写入不完整的映射。
- `lib/user/syscall.h` 增加 `SYS_MALLOC`、`SYS_FREE` 以及 `malloc`、`free` 声明；`lib/user/syscall.c` 用 `_syscall1` 接通两个系统调用；`userprog/syscall_init.c` 把 `sys_malloc`、`sys_free` 注册进 `syscall_table`。
- `kernel/main.c` 保留主线程 PID 输出、两个内核线程 `k_thread_a`/`k_thread_b` 和两个用户进程 `u_prog_a`/`u_prog_b`。每个任务用两行简短状态检查：32/256 字节小块释放后重新申请并核对地址复用与读写，2048 字节大块逐字节校验后释放，以及 `malloc(0)`/`sys_malloc(0)` 返回 `NULL`、`free(NULL)`/`sys_free(NULL)` 安全返回。内核线程用锁串行执行内核堆测试，四个任务的验证输出合计不超过 15 行。

## 运行

准备 Linux/WSL 的 GCC、binutils、Make、NASM、QEMU x86：

```bash
make -j4
make run
```

`make` 会构建内核并生成或扩容 `hd60M.img`；`make run` 用 QEMU 启动该镜像。QEMU 程序和参数可分别通过 `QEMU`、`QEMUFLAGS` 覆盖。需要 Bochs 时使用 `make run-bochs` 并提供 `bochsrc.disk`。清理构建产物使用 `make clean`。

## 已验证

2026-12-13，Ubuntu-Lab WSL，NASM 3.01，QEMU 10.2.1，32 MiB 内存，IDE 原始磁盘（外置 `BUILD_DIR` 与 `DISKIMG` 构建）：

- 清洁构建 `make -j4` 通过（新增代码 0 警告），`kernel.bin` 入口地址 `0xc0001500`，生成 60 MiB 镜像。
- `tests/bitmap/test_bitmap.c` 与 `tests/stdio/test_stdio.c` 针对 `12/3` 源码回归均输出 `OK`。
- QEMU 无显示模式启动 4 秒后读取 `0xb8000` 显存，内核线程与两个用户进程均完成小块复用、大块读写及 `0`/`NULL` 边界测试：

```text
 main_pid:0x1
k_thread_a: s32 OK s256 OK a32=0xC013400C a256=0xC013400C
k_thread_a: big2048 OK null OK big=0xC013400C
k_thread_b: s32 OK s256 OK a32=0xC013400C a256=0xC013400C
k_thread_b: big2048 OK null OK big=0xC013400C
u_prog_a: pid=4 s32 OK s256 OK a32=0x804800C a256=0x804800C
u_prog_a: pid=4 big2048 OK null OK big=0x804800C
u_prog_b: pid=5 s32 OK s256 OK a32=0x804800C a256=0x804800C
u_prog_b: pid=5 big2048 OK null OK big=0x804800C
```
