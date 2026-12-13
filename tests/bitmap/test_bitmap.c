/*
 * 12.4 位图连续空位扫描的宿主侧测试。
 *
 * 直接编译并链接生产文件 12/2/lib/kernel/bitmap.c, 测试内不复制被测实现。
 * 在仓库根目录编译; 生成物必须放在仓库外, OUT_DIR 请先设为仓库外一个
 * 已创建好的目录(例如构建产物目录), 不要把本机个人工作区的绝对路径写进命令:
 *
 *   gcc -std=gnu11 -O1 -g -Wall -Wextra -fno-builtin \
 *       -fsanitize=address,undefined -I12/2/lib -I12/2/kernel \
 *       tests/bitmap/test_bitmap.c 12/2/lib/kernel/bitmap.c \
 *       -o "$OUT_DIR/test_bitmap"
 *
 * 开 ASan 后, 越界读取落到栈/全局红区会直接报错; 测试还会检查输入位图
 * 在扫描前后逐字节未变, 以及结构体前后的哨兵未被写坏。
 */
#include "../../12/2/lib/kernel/bitmap.h"

/* 为避免宿主头文件与内核同名头文件冲突, 这里只声明用到的 libc 接口。 */
extern long write(int fd, const void* buf, unsigned long count);
extern void _exit(int status);

static int failures;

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

static void write_int(int v) {
    if (v < 0) {
        write_str("-");
        write_uint((unsigned int)(-v));
    } else {
        write_uint((unsigned int)v);
    }
}

static void write_hex(unsigned int v) {
    static const char digits[] = "0123456789abcdef";
    char tmp[8];
    int i;
    for (i = 7; i >= 0; i--) {
        tmp[i] = digits[v & 0xfu];
        v >>= 4;
    }
    (void)write(2, tmp, sizeof(tmp));
}

static void fail(const char* expr, int line) {
    failures++;
    if (failures <= 20) {
        write_str("FAIL line ");
        write_uint((unsigned int)line);
        write_str(": ");
        write_str(expr);
        write_str("\n");
    }
}

#define CHECK(cond) do { if (!(cond)) { fail(#cond, __LINE__); } } while (0)

static void check_eq(const char* expr, int expected, int actual, int line) {
    if (expected != actual) {
        failures++;
        if (failures <= 20) {
            write_str("FAIL line ");
            write_uint((unsigned int)line);
            write_str(": ");
            write_str(expr);
            write_str(" expected=");
            write_int(expected);
            write_str(" actual=");
            write_int(actual);
            write_str("\n");
        }
    }
}

#define CHECK_EQ(expected, actual) \
    check_eq(#actual, (int)(expected), (int)(actual), __LINE__)

/* 生产 bitmap.c 依赖的 panic_spin 桩: 断言一旦触发就判失败, 不关闭断言。 */
void panic_spin(char* filename, int line, const char* func, const char* condition) {
    (void)filename;
    (void)func;
    write_str("PANIC at line ");
    write_int(line);
    write_str(": ");
    write_str(condition != 0 ? condition : "(null)");
    write_str("\n");
    _exit(2);
}

/* 生产 bitmap.c 依赖的 memset。 */
void memset(void* dst_, uint8_t value, uint32_t size) {
    uint8_t* dst = (uint8_t*)dst_;
    while (size-- > 0) {
        *dst++ = value;
    }
}

/* 独立参考实现: 直接按“最早起点 + 完整 cnt 位都为空”定义扫描, 不复用被测函数。 */
static int ref_scan(const uint8_t* bits, uint32_t bytes, uint32_t cnt) {
    uint64_t total = (uint64_t)bytes * 8u;
    uint32_t start;

    if (bits == 0 || bytes == 0 || cnt == 0) {
        return -1;
    }
    if ((uint64_t)cnt > total) {
        return -1;
    }
    for (start = 0; (uint64_t)start + cnt <= total; start++) {
        uint32_t i;
        for (i = 0; i < cnt; i++) {
            uint32_t bit = start + i;
            if (bits[bit >> 3] & (uint8_t)(1u << (bit & 7u))) {
                break;
            }
        }
        if (i == cnt) {
            return (int)start;
        }
    }
    return -1;
}

static void check_scan(const char* label, uint32_t pattern, uint32_t cnt,
                       int expected, int actual, int line) {
    if (expected != actual) {
        failures++;
        if (failures <= 20) {
            write_str("FAIL line ");
            write_uint((unsigned int)line);
            write_str(": ");
            write_str(label);
            write_str(" pattern=0x");
            write_hex(pattern);
            write_str(" cnt=");
            write_uint(cnt);
            write_str(" expected=");
            write_int(expected);
            write_str(" actual=");
            write_int(actual);
            write_str("\n");
        }
    }
}

/* 用一组写死的字节和期望值检查一个用例, 并确认扫描没有改写输入。 */
static void check_case(const uint8_t* bytes, uint32_t len, uint32_t cnt,
                       int expected, int line) {
    struct bitmap bm;
    uint8_t copy[8];
    uint32_t i;
    uint32_t pattern = 0;
    int actual;

    for (i = 0; i < len; i++) {
        copy[i] = bytes[i];
        pattern |= (uint32_t)bytes[i] << (8u * i);
    }
    bm.btmp_bytes_len = len;
    bm.bits = (uint8_t*)bytes;
    actual = bitmap_scan(&bm, cnt);
    check_scan("case", pattern, cnt, expected, actual, line);

    for (i = 0; i < len; i++) {
        if (bytes[i] != copy[i]) {
            fail("bitmap_scan modified the input bitmap", line);
            break;
        }
    }
}

#define CASE(bytes, len, cnt, expected) \
    check_case((bytes), (len), (cnt), (expected), __LINE__)

static void test_invalid_args(void) {
    struct bitmap bm;
    uint8_t buf[4] = {0, 0, 0, 0};

    CHECK_EQ(-1, bitmap_scan(0, 1));

    bm.btmp_bytes_len = 0;
    bm.bits = 0;
    CHECK_EQ(-1, bitmap_scan(&bm, 1));

    bm.btmp_bytes_len = 4;
    bm.bits = 0;
    CHECK_EQ(-1, bitmap_scan(&bm, 1));

    bm.btmp_bytes_len = 0;
    bm.bits = buf;
    CHECK_EQ(-1, bitmap_scan(&bm, 1));

    /* 故意给非法 bits 指针: cnt==0 和 cnt>总位数 时必须提前返回, 不得解引用。 */
    bm.btmp_bytes_len = 4;
    bm.bits = (uint8_t*)1;
    CHECK_EQ(-1, bitmap_scan(&bm, 0));

    bm.btmp_bytes_len = 1;
    bm.bits = (uint8_t*)1;
    CHECK_EQ(-1, bitmap_scan(&bm, 9));
}

static void test_full_and_empty(void) {
    struct bitmap bm;
    uint8_t full[4];
    uint8_t empty[4];
    uint32_t i;

    for (i = 0; i < 4; i++) {
        full[i] = 0xff;
        empty[i] = 0x00;
    }

    /* 满位图: 必须正常返回 -1, 不能 ASSERT/PANIC, 也不能读 bits[4]。 */
    bm.btmp_bytes_len = 4;
    bm.bits = full;
    CHECK_EQ(-1, bitmap_scan(&bm, 1));
    CHECK_EQ(-1, bitmap_scan(&bm, 4));
    CHECK_EQ(-1, bitmap_scan(&bm, 32));
    CHECK_EQ(-1, bitmap_scan(&bm, 33));
    for (i = 0; i < 4; i++) {
        CHECK_EQ(0xff, full[i]);
    }

    /* 空位图: 首次适配返回 0, 整个位图刚好够 cnt=总位数。 */
    bm.btmp_bytes_len = 4;
    bm.bits = empty;
    CHECK_EQ(0, bitmap_scan(&bm, 1));
    CHECK_EQ(0, bitmap_scan(&bm, 7));
    CHECK_EQ(0, bitmap_scan(&bm, 32));
    CHECK_EQ(-1, bitmap_scan(&bm, 33));
    for (i = 0; i < 4; i++) {
        CHECK_EQ(0, empty[i]);
    }
}

static void test_boundaries(void) {
    {
        /* 只有最后一位空闲, cnt=2 不得越界或误判。 */
        uint8_t b[] = {0xff, 0x7f};
        CASE(b, 2, 1, 15);
        CASE(b, 2, 2, -1);
        CASE(b, 2, 3, -1);
    }
    {
        /* 尾部只有 4 个空位(bit 12..15), cnt=5 必须失败。 */
        uint8_t b[] = {0xff, 0x0f};
        CASE(b, 2, 4, 12);
        CASE(b, 2, 5, -1);
    }
    {
        /* 最后一位已分配, 其前面只有 7 个空位(bit 8..14)。 */
        uint8_t b[] = {0xff, 0x80};
        CASE(b, 2, 7, 8);
        CASE(b, 2, 8, -1);
    }
    {
        /* 跨字节连续空位: bit 4..11 共 8 位。 */
        uint8_t b[] = {0x0f, 0xf0};
        CASE(b, 2, 1, 4);
        CASE(b, 2, 8, 4);
        CASE(b, 2, 9, -1);
    }
    {
        /* 最后一字节 bit 0 空闲(整体 bit 8), 与前一字节连成 9 位。 */
        uint8_t b[] = {0x00, 0xfe};
        CASE(b, 2, 1, 0);
        CASE(b, 2, 9, 0);
        CASE(b, 2, 10, -1);
    }
    {
        /* 前 4 位空闲, 后面紧跟满字节。 */
        uint8_t b[] = {0xf0, 0xff};
        CASE(b, 2, 4, 0);
        CASE(b, 2, 5, -1);
    }
    {
        /* 碎片 + first-fit: bit 7 单独空闲, bit 9..15 是 7 位连续空位。 */
        uint8_t b[] = {0x7f, 0x01};
        CASE(b, 2, 1, 7);
        CASE(b, 2, 2, 9);
        CASE(b, 2, 7, 9);
        CASE(b, 2, 8, -1);
    }
    {
        /* 两个空位段: bit 0..3 和 bit 8..19, 必须返回最早的可用段。 */
        uint8_t b[] = {0xf0, 0x00, 0xf0};
        CASE(b, 3, 4, 0);
        CASE(b, 3, 5, 8);
        CASE(b, 3, 12, 8);
        CASE(b, 3, 13, -1);
    }
    {
        /* 跨字节 8 位连续空位, 其后是分散的单空位。 */
        uint8_t b[] = {0x0f, 0xf0, 0xaa};
        CASE(b, 3, 4, 4);
        CASE(b, 3, 8, 4);
        CASE(b, 3, 9, -1);
    }
    {
        /* little-endian 位序下逐位交替空闲: 只有 bit 7..8 能组成 2 位。 */
        uint8_t b[] = {0x55, 0xaa};
        CASE(b, 2, 1, 1);
        CASE(b, 2, 2, 7);
        CASE(b, 2, 3, -1);
    }
    {
        /* 3 字节: bit 16 已分配, bit 0..15 是 16 位连续空位, 首次适配从 0 开始。 */
        uint8_t b[] = {0x00, 0x00, 0x01};
        CASE(b, 3, 16, 0);
        CASE(b, 3, 17, -1);
        CASE(b, 3, 7, 0);
        CASE(b, 3, 8, 0);
    }
    {
        /* 3 字节: 前 17 位已分配, 真正可用的尾部空位只有 bit 17..23 共 7 位。 */
        uint8_t b[] = {0xff, 0xff, 0x01};
        CASE(b, 3, 7, 17);
        CASE(b, 3, 8, -1);
    }
    {
        /* 最后一位之前刚好 15 个空位。 */
        uint8_t b[] = {0x00, 0x80};
        CASE(b, 2, 15, 0);
        CASE(b, 2, 16, -1);
    }
    {
        /* 4 字节位图: 最后 7 位空闲(bit 24..30), 最后一位已分配。 */
        uint8_t b[] = {0xff, 0xff, 0xff, 0x80};
        CASE(b, 4, 7, 24);
        CASE(b, 4, 8, -1);
    }
    {
        /* 4 字节位图: 只有 bit 31 空闲。 */
        uint8_t b[] = {0xff, 0xff, 0xff, 0x7f};
        CASE(b, 4, 1, 31);
        CASE(b, 4, 2, -1);
    }
    {
        /* 4 字节全空, 24 位连续空闲, 但最后 8 位已分配。 */
        uint8_t b[] = {0x00, 0x00, 0x00, 0xff};
        CASE(b, 4, 24, 0);
        CASE(b, 4, 25, -1);
    }
}

static void test_canary(void) {
    struct {
        uint8_t pre[8];
        uint8_t bits[3];
        uint8_t post[8];
    } guarded;
    struct bitmap bm;
    uint32_t i;

    for (i = 0; i < 8; i++) {
        guarded.pre[i] = 0x5a;
        guarded.post[i] = 0x5a;
    }
    guarded.bits[0] = 0x0f;
    guarded.bits[1] = 0xf0;
    guarded.bits[2] = 0xaa;

    bm.btmp_bytes_len = 3;
    bm.bits = guarded.bits;
    CHECK_EQ(4, bitmap_scan(&bm, 8));

    for (i = 0; i < 8; i++) {
        CHECK_EQ(0x5a, guarded.pre[i]);
        CHECK_EQ(0x5a, guarded.post[i]);
    }

    /* 满位图也走一遍哨兵检查。 */
    for (i = 0; i < 3; i++) {
        guarded.bits[i] = 0xff;
    }
    CHECK_EQ(-1, bitmap_scan(&bm, 1));
    for (i = 0; i < 8; i++) {
        CHECK_EQ(0x5a, guarded.pre[i]);
        CHECK_EQ(0x5a, guarded.post[i]);
    }
}

static void test_exhaustive_one_byte(void) {
    uint32_t state;

    for (state = 0; state < 256; state++) {
        uint8_t bits[1];
        struct bitmap bm;
        uint32_t cnt;
        uint32_t bit;

        bits[0] = (uint8_t)state;
        bm.btmp_bytes_len = 1;
        bm.bits = bits;

        for (cnt = 0; cnt <= 9; cnt++) {
            int expected = ref_scan(bits, 1, cnt);
            int actual = bitmap_scan(&bm, cnt);
            check_scan("1-byte", state, cnt, expected, actual, __LINE__);
            if (bits[0] != (uint8_t)state) {
                fail("bitmap_scan modified the input bitmap", __LINE__);
                break;
            }
        }

        /* 同时核对 LSB 位序和 scan_test 的返回值。 */
        for (bit = 0; bit < 8; bit++) {
            int expected = (int)((state >> bit) & 1u);
            int actual = bitmap_scan_test(&bm, bit) ? 1 : 0;
            check_scan("scan_test", state, bit, expected, actual, __LINE__);
        }
    }
}

static void test_exhaustive_two_bytes(void) {
    uint32_t pattern;

    for (pattern = 0; pattern < 65536u; pattern++) {
        uint8_t bits[2];
        struct bitmap bm;
        uint32_t cnt;

        bits[0] = (uint8_t)(pattern & 0xffu);
        bits[1] = (uint8_t)(pattern >> 8);
        bm.btmp_bytes_len = 2;
        bm.bits = bits;

        for (cnt = 0; cnt <= 17; cnt++) {
            int expected = ref_scan(bits, 2, cnt);
            int actual = bitmap_scan(&bm, cnt);
            check_scan("2-byte", pattern, cnt, expected, actual, __LINE__);
            if (bits[0] != (uint8_t)(pattern & 0xffu) ||
                bits[1] != (uint8_t)(pattern >> 8)) {
                fail("bitmap_scan modified the input bitmap", __LINE__);
                break;
            }
        }
    }
}

static void test_random_three_bytes(void) {
    uint32_t state = 0x12345678u;
    uint32_t round;

    for (round = 0; round < 2000u; round++) {
        uint8_t bits[3];
        uint8_t before[3];
        struct bitmap bm;
        uint32_t i;
        uint32_t cnt;

        for (i = 0; i < 3; i++) {
            state = state * 1664525u + 1013904223u;
            bits[i] = (uint8_t)(state >> 16);
            before[i] = bits[i];
        }
        bm.btmp_bytes_len = 3;
        bm.bits = bits;

        for (cnt = 0; cnt <= 25; cnt++) {
            int expected = ref_scan(bits, 3, cnt);
            int actual = bitmap_scan(&bm, cnt);
            check_scan("random-3-byte", (uint32_t)before[0] |
                       ((uint32_t)before[1] << 8) |
                       ((uint32_t)before[2] << 16), cnt,
                       expected, actual, __LINE__);
            for (i = 0; i < 3; i++) {
                if (bits[i] != before[i]) {
                    fail("bitmap_scan modified the input bitmap", __LINE__);
                    break;
                }
            }
        }
    }
}

int main(void) {
    test_invalid_args();
    test_full_and_empty();
    test_boundaries();
    test_canary();
    test_exhaustive_one_byte();
    test_exhaustive_two_bytes();
    test_random_three_bytes();

    if (failures == 0) {
        write_str("bitmap tests: OK\n");
        return 0;
    }
    write_str("bitmap tests: FAIL count=");
    write_uint((unsigned int)failures);
    write_str("\n");
    return 1;
}
