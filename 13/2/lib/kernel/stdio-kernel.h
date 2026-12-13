#ifndef __LIB_KERNEL_STDIOSYS_H
#define __LIB_KERNEL_STDIOSYS_H

/* 内核态格式化打印接口, 内部复用 lib/stdio.h 的 va_list 与有界 vsnprintf */
void printk(const char* format, ...);

#endif
