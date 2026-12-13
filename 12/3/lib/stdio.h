#ifndef __LIB_STDIO_H
#define __LIB_STDIO_H
#include "stdint.h"

/* 使用 GCC 内建的 va_list/va_start/va_arg/va_end, 由编译器按目标 ABI
 * 生成取参代码, 避免手写栈指针宏在 -O2 或不同调用约定下出错。 */
typedef __builtin_va_list va_list;
#define va_start(ap, last) __builtin_va_start(ap, last)
#define va_arg(ap, type)   __builtin_va_arg(ap, type)
#define va_end(ap)         __builtin_va_end(ap)
#define va_copy(dst, src)  __builtin_va_copy(dst, src)

uint32_t printf(const char* format, ...);

/* 兼容旧接口: 不检查 str 的容量, 新代码请用 vsnprintf/snprintf。 */
uint32_t vsprintf(char* str, const char* format, va_list ap);

/* 有界格式化: 最多写 size 字节(含结尾 '\0'), 返回本应写入的字符数
 * (不含 '\0', 因此返回值可能大于等于 size, 表示输出被截断)。 */
int vsnprintf(char* buf, uint32_t size, const char* format, va_list ap);
int snprintf(char* buf, uint32_t size, const char* format, ...);

#endif
