#include "bitmap.h"
#include "stdint.h"
#include "string.h"
#include "debug.h"

/* 将位图bitmap初始化 */
void bitmap_init(struct bitmap* btmp) {
    memset(btmp->bits, 0, btmp->btmp_bytes_len);
}

/* 判断bit_idx位是否位1, 若位1则返回true, 否则返回false */
bool bitmap_scan_test(struct bitmap* btmp, uint32_t bit_idx) {
    uint32_t byte_idx = bit_idx / 8;        // 向下取整用于索引数组下标
    uint32_t bit_odd = bit_idx % 8;         // 取余用于索引数组内的位
    return (btmp->bits[byte_idx] & (BITMAP_MASK << bit_odd));
}

/* 在位图中申请连续cnt个位, 成功返回其起始位下标, 失败返回-1。
 * cnt为0、位图为空(长度为0或bits为NULL)、cnt超过总位数时直接返回-1,
 * 这几种情况下不访问bits。只有完整的cnt个空位都在位图范围内才返回,
 * 因此尾部不足cnt个空位时不会越界读取, 也不会误判为可分配。 */
int bitmap_scan(struct bitmap* btmp, uint32_t cnt) {
    if (btmp == NULL || btmp->bits == NULL || btmp->btmp_bytes_len == 0) {
        return -1;
    }
    if (cnt == 0) {
        return -1;
    }
    /* 总位数按int下标返回, 同时避免 btmp_bytes_len * 8 溢出 */
    if (btmp->btmp_bytes_len > 0x7fffffffu / 8u) {
        return -1;
    }
    uint32_t total_bits = btmp->btmp_bytes_len * 8;
    if (cnt > total_bits) {
        return -1;
    }

    /* 按位从低到高扫描, 记录当前连续空位段的起点和长度。
     * 连续的判定跨越字节边界, count达到cnt时返回最早的起点(first-fit)。*/
    uint32_t run_start = 0;
    uint32_t run_len = 0;
    for (uint32_t bit_idx = 0; bit_idx < total_bits; bit_idx++) {
        if (btmp->bits[bit_idx / 8] & (BITMAP_MASK << (bit_idx % 8))) {
            run_len = 0;        // 已分配位, 当前空位段结束
        } else {
            if (run_len == 0) {
                run_start = bit_idx;
            }
            run_len++;
            if (run_len == cnt) {
                return (int)run_start;
            }
        }
    }
    return -1;
}

/* 将位图btmp的bit_idx位设置为value */
void bitmap_set(struct bitmap* btmp, uint32_t bit_idx, int8_t value) {
   ASSERT((value == 0) || (value == 1));
   uint32_t byte_idx = bit_idx / 8;    // 向下取整用于索引数组下标
   uint32_t bit_odd = bit_idx % 8;    // 取余用于索引数组内的位

    /* 一般都会用个0x1这样的数对字节中的位操作,
        将1任意移动后再取反,或者先取反再移位,可用来对位置0操作。*/
    if (value) {		      // 如果value为1
        btmp->bits[byte_idx] |= (BITMAP_MASK << bit_odd);
    } else {		      // 若为0
        btmp->bits[byte_idx] &= ~(BITMAP_MASK << bit_odd);
    }
}
