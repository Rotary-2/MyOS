#include "stdio.h"

#ifdef STDIO_HOST_TEST
/* 主机侧测试只编译格式化核心, 不引入内核头文件和 int 0x80 系统调用。 */
#else
#include "interrupt.h"
#include "global.h"
#include "string.h"
#include "syscall.h"
#include "print.h"
#endif

/* 内核侧由 global.h 提供 NULL; 宿主测试模式不引入 global.h, 这里补一个。 */
#ifndef NULL
#define NULL ((void*)0)
#endif

/* 有界输出状态: count 记录“本应写入”的长度, 即使发生截断也继续计数,
 * 这样 snprintf 的返回值符合 C 标准, 且所有写入都限制在 [0, size) 内。 */
struct out_buf {
    char* buf;
    uint32_t size;
    uint32_t count;
};

static void out_char(struct out_buf* out, char ch) {
    /* size 包含结尾 '\0', 所以最多只能写 size-1 个有效字符。 */
    if (out->buf != NULL && out->size > 0 && out->count < out->size - 1) {
        out->buf[out->count] = ch;
    }
    out->count++;
}

/* 无符号整数转字符串; 16 进制使用大写 A~F, 与内核 put_int 的风格一致。 */
static void out_uint(struct out_buf* out, uint32_t value, uint32_t base) {
    char tmp[32];
    uint32_t len = 0;

    if (value == 0) {
        out_char(out, '0');
        return;
    }

    while (value != 0 && len < sizeof(tmp)) {
        uint32_t digit = value % base;
        tmp[len++] = (char)(digit < 10 ? digit + '0' : digit - 10 + 'A');
        value /= base;
    }
    while (len > 0) {
        out_char(out, tmp[--len]);
    }
}

/* 有符号整数用无符号绝对值输出, 因此 INT_MIN 不会因 -INT_MIN 溢出。 */
static void out_int(struct out_buf* out, int32_t value) {
    uint32_t magnitude;

    if (value < 0) {
        out_char(out, '-');
        magnitude = 0u - (uint32_t)value;
    } else {
        magnitude = (uint32_t)value;
    }
    out_uint(out, magnitude, 10);
}

int vsnprintf(char* buf, uint32_t size, const char* format, va_list ap) {
    struct out_buf out;

    out.buf = buf;
    out.size = size;
    out.count = 0;

    if (format == NULL) {
        if (buf != NULL && size > 0) {
            buf[0] = '\0';
        }
        return 0;
    }

    while (*format != '\0') {
        if (*format != '%') {
            out_char(&out, *format);
            format++;
            continue;
        }

        format++;                       /* 跳过 '%' */
        if (*format == '\0') {          /* 结尾孤立的 '%': 原样输出并结束 */
            out_char(&out, '%');
            break;
        }

        switch (*format) {
        case 'd':
            out_int(&out, (int32_t)va_arg(ap, int));
            break;
        case 'u':
            out_uint(&out, (uint32_t)va_arg(ap, unsigned int), 10);
            break;
        case 'x':
            out_uint(&out, (uint32_t)va_arg(ap, unsigned int), 16);
            break;
        case 'c':
            out_char(&out, (char)va_arg(ap, int));
            break;
        case 's': {
            const char* str = va_arg(ap, const char*);
            if (str == NULL) {
                str = "(null)";         /* 避免解引用空指针 */
            }
            while (*str != '\0') {
                out_char(&out, *str);
                str++;
            }
            break;
        }
        case '%':
            out_char(&out, '%');
            break;
        default:
            /* 未知格式不再死循环: 原样输出 "%x", 然后继续。 */
            out_char(&out, '%');
            out_char(&out, *format);
            break;
        }
        format++;
    }

    if (buf != NULL && size > 0) {
        uint32_t end = out.count < size ? out.count : size - 1;
        buf[end] = '\0';
    }

    /* 返回值类型是 int, 超长时饱和, 避免实现定义的有符号转换。 */
    return out.count > 0x7fffffffu ? 0x7fffffff : (int)out.count;
}

int snprintf(char* buf, uint32_t size, const char* format, ...) {
    va_list ap;
    int ret;

    va_start(ap, format);
    ret = vsnprintf(buf, size, format, ap);
    va_end(ap);
    return ret;
}

/* 兼容旧接口。调用者必须保证 str 足够大; 新代码应使用 snprintf。 */
uint32_t vsprintf(char* str, const char* format, va_list ap) {
    return (uint32_t)vsnprintf(str, 0xffffffffu, format, ap);
}

#ifndef STDIO_HOST_TEST
uint32_t printf(const char* format, ...) {
    char buf[1024];                     /* 固定上界, 绝不会写越界 */
    va_list args;
    int len;

    va_start(args, format);
    len = vsnprintf(buf, (uint32_t)sizeof(buf), format, args);
    va_end(args);

    if (len < 0) {
        return 0;
    }
    return write(buf);
}
#endif
