/*
 * 宿主侧 stdio 测试 (WSL/Ubuntu 的 gcc 可直接运行)。
 *
 * 注意: 故意不使用宿主 <stdio.h>/printf, 避免与 12/2/lib/stdio.h 同名冲突;
 * 诊断信息通过 POSIX write(2) 输出。被测代码是 12/2/lib/stdio.c 本身,
 * 编译时定义 STDIO_HOST_TEST, 只保留不依赖内核的格式化核心。
 */
#include <unistd.h>
#include "../../12/2/lib/stdio.h"

static void write_str(const char* s) {
    unsigned long len = 0;
    while (s[len] != '\0') {
        len++;
    }
    (void)write(2, s, len);
}

static void write_uint(unsigned int v) {
    char tmp[10];
    int len = 0;

    if (v == 0) {
        tmp[len++] = '0';
    }
    while (v > 0) {
        tmp[len++] = (char)('0' + (v % 10));
        v /= 10;
    }
    while (len > 0) {
        (void)write(2, &tmp[--len], 1);
    }
}

static int fail(const char* expr, int line) {
    write_str("FAIL line ");
    write_uint((unsigned int)line);
    write_str(": ");
    write_str(expr);
    write_str("\n");
    return 1;
}

#define CHECK(cond) do { if (!(cond)) { return fail(#cond, __LINE__); } } while (0)

static int streq(const char* a, const char* b) {
    while (*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

static void fill(char* p, unsigned int n, char value) {
    while (n-- > 0) {
        *p++ = value;
    }
}

/* 用可变参数包一层, 以便直接测试 vsnprintf。 */
static int call_vsnprintf(char* buf, uint32_t size, const char* format, ...) {
    va_list ap;
    int ret;

    va_start(ap, format);
    ret = vsnprintf(buf, size, format, ap);
    va_end(ap);
    return ret;
}

int main(void) {
    char buf[128];
    char small[8];
    char one[2];
    char exact[4];
    char longbuf[16];
    char zero;
    int n;
    int i;

    /* 基本格式与整数边界 */
    n = snprintf(buf, (uint32_t)sizeof(buf), "%d", 0);
    CHECK(n == 1 && streq(buf, "0"));

    n = snprintf(buf, (uint32_t)sizeof(buf), "%d", -1);
    CHECK(n == 2 && streq(buf, "-1"));

    n = snprintf(buf, (uint32_t)sizeof(buf), "%d", 2147483647);
    CHECK(n == 10 && streq(buf, "2147483647"));

    n = snprintf(buf, (uint32_t)sizeof(buf), "%d", -2147483647 - 1);
    CHECK(n == 11 && streq(buf, "-2147483648"));

    n = snprintf(buf, (uint32_t)sizeof(buf), "%u", 0u);
    CHECK(n == 1 && streq(buf, "0"));

    n = snprintf(buf, (uint32_t)sizeof(buf), "%u", 4294967295u);
    CHECK(n == 10 && streq(buf, "4294967295"));

    n = snprintf(buf, (uint32_t)sizeof(buf), "%x", 0u);
    CHECK(n == 1 && streq(buf, "0"));

    n = snprintf(buf, (uint32_t)sizeof(buf), "%x", 0xdeadbeefu);
    CHECK(n == 8 && streq(buf, "DEADBEEF"));

    n = snprintf(buf, (uint32_t)sizeof(buf), "%x", 0xffffffffu);
    CHECK(n == 8 && streq(buf, "FFFFFFFF"));

    /* 字符、字符串、百分号、空指针与嵌入 NUL */
    n = snprintf(buf, (uint32_t)sizeof(buf), "%c", 'A');
    CHECK(n == 1 && streq(buf, "A"));

    n = snprintf(buf, (uint32_t)sizeof(buf), "%s", "kernel");
    CHECK(n == 6 && streq(buf, "kernel"));

    n = snprintf(buf, (uint32_t)sizeof(buf), "%s", "");
    CHECK(n == 0 && buf[0] == '\0');

    n = snprintf(buf, (uint32_t)sizeof(buf), "%s", (const char*)0);
    CHECK(n == 6 && streq(buf, "(null)"));

    n = snprintf(buf, (uint32_t)sizeof(buf), "100%%");
    CHECK(n == 4 && streq(buf, "100%"));

    n = snprintf(buf, (uint32_t)sizeof(buf), "%c", 0);
    CHECK(n == 1 && buf[0] == '\0');

    /* 混合格式, 同时验证返回值是完整长度 */
    n = snprintf(buf, (uint32_t)sizeof(buf), "[%d|%u|%x|%c|%s|%%]",
                 -42, 42u, 0x2au, 'Z', "ok");
    CHECK(n == 18 && streq(buf, "[-42|42|2A|Z|ok|%]"));

    /* 未知格式与孤立 '%' 必须终止且原样输出, 不能死循环 */
    n = snprintf(buf, (uint32_t)sizeof(buf), "%q");
    CHECK(n == 2 && streq(buf, "%q"));

    n = snprintf(buf, (uint32_t)sizeof(buf), "a%qb");
    CHECK(n == 4 && streq(buf, "a%qb"));

    n = snprintf(buf, (uint32_t)sizeof(buf), "abc%");
    CHECK(n == 4 && streq(buf, "abc%"));

    /* 截断: 返回值是“本应写入”的长度, 缓冲区仍有 '\0' 且后面不被改写 */
    fill(small, sizeof(small), '#');
    n = snprintf(small, 5, "abcdef");
    CHECK(n == 6);
    CHECK(small[0] == 'a' && small[1] == 'b' && small[2] == 'c' &&
          small[3] == 'd' && small[4] == '\0' && small[5] == '#');

    fill(small, sizeof(small), '#');
    n = snprintf(small, 4, "%d", 12345);
    CHECK(n == 5);
    CHECK(small[0] == '1' && small[1] == '2' && small[2] == '3' &&
          small[3] == '\0' && small[4] == '#');

    /* size == 0: 不写任何字节, 但仍返回所需长度 */
    zero = 'Z';
    n = snprintf(&zero, 0, "abc");
    CHECK(n == 3 && zero == 'Z');

    n = snprintf((char*)0, 0, "%d-%s", 12, "ab");
    CHECK(n == 5);

    /* size == 1: 只能写入一个 '\0' */
    one[0] = 'X';
    one[1] = 'Y';
    n = snprintf(one, 1, "abc");
    CHECK(n == 3 && one[0] == '\0' && one[1] == 'Y');

    /* 恰好放得下 */
    fill(exact, sizeof(exact), '#');
    n = snprintf(exact, 4, "abc");
    CHECK(n == 3 && streq(exact, "abc"));

    /* 长字符串截断, 结果仍以 '\0' 结尾 */
    fill(longbuf, sizeof(longbuf), '#');
    n = snprintf(longbuf, (uint32_t)sizeof(longbuf), "%s", "0123456789abcdefghij");
    CHECK(n == 20);
    CHECK(longbuf[15] == '\0');
    for (i = 0; i < 15; i++) {
        CHECK(longbuf[i] == "0123456789abcdefghij"[i]);
    }

    /* 缓冲区前后的哨兵不能被越界写坏 */
    {
        struct {
            char pre[8];
            char buf[8];
            char post[8];
        } guarded;
        fill(guarded.pre, 8, (char)0x7f);
        fill(guarded.buf, 8, (char)0x55);
        fill(guarded.post, 8, (char)0x7f);

        n = snprintf(guarded.buf, 8, "%s", "0123456789");
        CHECK(n == 10);
        CHECK(guarded.buf[0] == '0' && guarded.buf[6] == '6' &&
              guarded.buf[7] == '\0');
        for (i = 0; i < 8; i++) {
            CHECK(guarded.pre[i] == (char)0x7f);
            CHECK(guarded.post[i] == (char)0x7f);
        }
    }

    /* 直接走 vsnprintf, 包括截断路径 */
    n = call_vsnprintf(buf, (uint32_t)sizeof(buf), "%s:%d:%x", "v", -7, 0x1fu);
    CHECK(n == 7 && streq(buf, "v:-7:1F"));

    n = call_vsnprintf(small, 4, "%s", "abcdef");
    CHECK(n == 6 && small[0] == 'a' && small[1] == 'b' &&
          small[2] == 'c' && small[3] == '\0');

    write_str("stdio tests: OK\n");
    return 0;
}
