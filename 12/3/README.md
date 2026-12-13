# 12.4 堆内存管理

在分页和用户进程的基础上加上堆内存分配，包括内核态的 sys_malloc、sys_free 和用户态的 malloc、free 系统调用。

主要改动：
- kernel/memory.h 里加上 mem_block、mem_block_desc，把小块按 16、32、64、128、256、512、1024 字节分成 7 档
- 小块用 arena 管理：每页开头放一个 arena 头，剩下的空间切块挂进 free_list；整页都空闲的时候自动收回整页
- 大于 1024 字节直接按连续页分配，释放时按页数还回去
- 按 pgdir 区分内核堆和用户进程自己的堆，补全了用户虚拟地址分配（PF_USER），防止越过用户栈页
- 补了分配失败时的回滚逻辑，修复 get_kernel_pages 没加锁和 get_user_pages 判空问题，free(NULL) 直接安全返回
- 注册了 SYS_MALLOC 和 SYS_FREE 系统调用
- main.c 必须放文件第一个函数，因为 loader 固定跳到 0xc0001500

编译运行（统一使用 QEMU）：

```bash
make -j4
make run
```

测试结果：
2026-12-13 在 Ubuntu-Lab WSL + QEMU 10.2.1（32MB 内存）下跑通，两个内核线程和两个用户进程的小块复用、2048 字节大块读写以及 0 / NULL 边界检查都通过，释放后整页回收能再次拿到同一地址：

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
