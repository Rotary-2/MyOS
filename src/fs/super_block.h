#ifndef _FS_SUPER_BLOCK_H
#define _FS_SUPER_BLOCK_H

#include "stdint.h"

/* 超级块, 固定占 1 个扇区(512 字节) */
struct super_block {
    uint32_t magic;                // 文件系统魔数
    uint32_t sec_cnt;              // 分区总扇区数
    uint32_t inode_cnt;            // 分区 inode 数量
    uint32_t part_lba_base;        // 分区起始 LBA
    uint32_t block_bitmap_lba;     // 块位图起始扇区
    uint32_t block_bitmap_sects;   // 块位图占用扇区数
    uint32_t inode_bitmap_lba;     // inode 位图起始扇区
    uint32_t inode_bitmap_sects;   // inode 位图占用扇区数
    uint32_t inode_table_lba;      // inode 表起始扇区
    uint32_t inode_table_sects;    // inode 表占用扇区数
    uint32_t data_start_lba;       // 数据区起始扇区
    uint32_t root_inode_no;        // 根目录 inode 编号
    uint32_t dir_entry_size;       // 目录项大小
    uint8_t pad[460];              // 13 * 4 + 460 = 512
} __attribute__((packed));

#endif
