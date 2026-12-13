#include "stdio-kernel.h"
#include "stdio.h"
#include "console.h"

/* 内核态有界格式化输出, 避免使用不安全的 vsprintf 与手写 4 字节 va_arg 宏 */
void printk(const char* format, ...) {
    char buf[1024];
    va_list args;

    va_start(args, format);
    int len = vsnprintf(buf, (uint32_t)sizeof(buf), format, args);
    va_end(args);

    if (len > 0) {
        console_put_str(buf);
    }
}
