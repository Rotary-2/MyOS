#include "print.h"
#include "init.h"
#include "interrupt.h"
#include "console.h"
#include "process.h"
#include "syscall-init.h"
#include "syscall.h"
#include "stdio.h"

void u_prog_a(void);
void u_prog_b(void);

int main(void) {
    put_str("I am kernel\n");
    init_all();

    process_execute(u_prog_a, "user_prog_a");
    process_execute(u_prog_b, "user_prog_b");

    intr_enable();

    /* 主线程只打印自己的 pid, 然后原地循环, 由时钟中断把 CPU 让给用户进程。
     * 这里不再创建内核线程去读用户进程的 pid, 避免用户进程尚未运行时读到 0。 */
    console_put_str(" main_pid:0x");
    console_put_int(sys_getpid());
    console_put_char('\n');

    while (1) {
    }

    return 0;
}

/* 两个用户进程各调用一次 printf, 输出自己的 pid 和不同内容后循环。 */
void u_prog_a(void) {
    printf("user_prog_a: pid=%u, hello from program A\n", getpid());
    while (1) {
    }
}

void u_prog_b(void) {
    printf("user_prog_b: pid=0x%x, hello from program B\n", getpid());
    while (1) {
    }
}
