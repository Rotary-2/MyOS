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
#include "sync.h"
#include "timer.h"
#include "ide.h"
#include "stdio-kernel.h"

#define SMALL_BLOCK_32   32
#define SMALL_BLOCK_256  256
#define LARGE_BLOCK_SIZE 2048

/* 两个内核线程共用内核堆, 用锁把内存验证串行化, 避免彼此分配同规格块
 * 导致“释放后重新申请”拿到另一个空闲块, 从而误判地址没有复用。 */
static struct lock k_mem_test_lock;

void u_prog_a(void);
void u_prog_b(void);

static void k_thread_a(void* arg);
static void k_thread_b(void* arg);
static void u_mem_report(const char* name);
static void k_mem_report(const char* name);

/* main 必须放在本文件第一个函数位置, 确保其位于内核入口 0xc0001500 */
int main(void) {
    put_str("I am kernel\n");
    init_all();

    lock_init(&k_mem_test_lock);

    /* 开中断后识别硬盘、扫描从盘分区表，并在 sdb1 数据区做一次写读回校验 */
    intr_enable();
    ide_scan_disks();

    struct disk* sdb = &channels[0].devices[1];
    uint8_t* wbuf = (uint8_t*)sys_malloc(512);
    uint8_t* rbuf = (uint8_t*)sys_malloc(512);
    bool io_ok = false;
    if (wbuf != NULL && rbuf != NULL) {
        for (uint32_t i = 0; i < 512; i++) {
            wbuf[i] = (uint8_t)((i * 7 + 0x3a) & 0xff);
        }
        ide_write(sdb, 163, wbuf, 1);
        ide_read(sdb, 163, rbuf, 1);
        io_ok = true;
        for (uint32_t i = 0; i < 512; i++) {
            if (rbuf[i] != wbuf[i]) {
                io_ok = false;
                break;
            }
        }
    }
    sys_free(wbuf);
    sys_free(rbuf);
    printk("sdb rw test: %s\n", io_ok ? "OK" : "FAIL");

    while (1) {
        thread_yield();
    }

    return 0;
}

typedef void* (*mem_alloc_t)(uint32_t size);
typedef void (*mem_free_t)(void* ptr);

/* 申请一块小块, 写入并读回校验; 释放后再次申请同尺寸, 检查地址是否复用,
 * 并在复用块上再做一次写入/读回。addr 返回第二次申请的地址。 */
static bool mem_small_reuse(mem_alloc_t alloc, mem_free_t release,
                            uint32_t size, uint32_t* addr) {
    uint8_t* first = (uint8_t*)alloc(size);
    if (first == NULL) {
        return false;
    }

    for (uint32_t i = 0; i < size; i++) {
        first[i] = (uint8_t)(i + size);
    }
    bool ok = true;
    for (uint32_t i = 0; i < size; i++) {
        if (first[i] != (uint8_t)(i + size)) {
            ok = false;
            break;
        }
    }
    release(first);
    if (!ok) {
        return false;
    }

    uint8_t* again = (uint8_t*)alloc(size);
    if (again == NULL) {
        return false;
    }

    bool reused = (again == first);
    for (uint32_t i = 0; i < size; i++) {
        again[i] = (uint8_t)(i + size + 1);
    }
    for (uint32_t i = 0; i < size; i++) {
        if (again[i] != (uint8_t)(i + size + 1)) {
            reused = false;
            break;
        }
    }

    release(again);
    *addr = (uint32_t)again;
    return reused;
}

/* 申请 2048 字节, 跨过 1024 字节的小块上限, 走大块连续页路径;
 * 写入后逐字节读回校验, 最后释放。 */
static bool mem_large_check(mem_alloc_t alloc, mem_free_t release,
                            uint32_t* addr) {
    uint8_t* p = (uint8_t*)alloc(LARGE_BLOCK_SIZE);
    if (p == NULL) {
        return false;
    }

    for (uint32_t i = 0; i < LARGE_BLOCK_SIZE; i++) {
        p[i] = (uint8_t)(i ^ 0x5a);
    }
    bool ok = true;
    for (uint32_t i = 0; i < LARGE_BLOCK_SIZE; i++) {
        if (p[i] != (uint8_t)(i ^ 0x5a)) {
            ok = false;
            break;
        }
    }

    release(p);
    *addr = (uint32_t)p;
    return ok;
}

/* malloc(0) 必须返回 NULL; free(NULL) 必须安全返回。 */
static bool mem_boundary_check(mem_alloc_t alloc, mem_free_t release) {
    void* p = alloc(0);
    if (p != NULL) {
        release(p);
        return false;
    }
    release(NULL);
    return true;
}

/* 内核线程直接调用 sys_malloc/sys_free 验证内核堆。 */
static void k_mem_report(const char* name) {
    uint32_t a32 = 0, a256 = 0, abig = 0;

    lock_acquire(&k_mem_test_lock);
    bool ok32 = mem_small_reuse(sys_malloc, sys_free, SMALL_BLOCK_32, &a32);
    bool ok256 = mem_small_reuse(sys_malloc, sys_free, SMALL_BLOCK_256, &a256);
    bool okbig = mem_large_check(sys_malloc, sys_free, &abig);
    bool oknull = mem_boundary_check(sys_malloc, sys_free);
    lock_release(&k_mem_test_lock);

    printf("%s: s32 %s s256 %s a32=0x%x a256=0x%x\n",
           name, ok32 ? "OK" : "FAIL", ok256 ? "OK" : "FAIL", a32, a256);
    printf("%s: big2048 %s null %s big=0x%x\n",
           name, okbig ? "OK" : "FAIL", oknull ? "OK" : "FAIL", abig);
}

/* 用户进程通过 malloc/free 系统调用验证自己的用户堆。 */
static void u_mem_report(const char* name) {
    uint32_t pid = getpid();
    uint32_t a32 = 0, a256 = 0, abig = 0;

    bool ok32 = mem_small_reuse(malloc, free, SMALL_BLOCK_32, &a32);
    bool ok256 = mem_small_reuse(malloc, free, SMALL_BLOCK_256, &a256);
    bool okbig = mem_large_check(malloc, free, &abig);
    bool oknull = mem_boundary_check(malloc, free);

    printf("%s: pid=%u s32 %s s256 %s a32=0x%x a256=0x%x\n",
           name, pid, ok32 ? "OK" : "FAIL", ok256 ? "OK" : "FAIL", a32, a256);
    printf("%s: pid=%u big2048 %s null %s big=0x%x\n",
           name, pid, okbig ? "OK" : "FAIL", oknull ? "OK" : "FAIL", abig);
}

static void k_thread_a(void* arg) {
    (void)arg;
    k_mem_report("k_thread_a");
    while (1) {
    }
}

static void k_thread_b(void* arg) {
    (void)arg;
    k_mem_report("k_thread_b");
    while (1) {
    }
}

void u_prog_a(void) {
    u_mem_report("u_prog_a");
    while (1) {
    }
}

void u_prog_b(void) {
    u_mem_report("u_prog_b");
    while (1) {
    }
}
