#ifndef __DEVICE_IDE_H
#define __DEVICE_IDE_H

#include "stdint.h"
#include "sync.h"
#include "list.h"
#include "bitmap.h"

/* 分区结构 */
struct partition {
    uint32_t start_lba;         // 起始扇区
    uint32_t sec_cnt;           // 扇区数
    struct disk* my_disk;       // 分区所属硬盘
    struct list_elem part_tag;  // 用于加入分区链表
    char name[8];               // 分区名称
    struct super_block* sb;     // 本分区超级块
    struct bitmap block_bitmap; // 块位图
    struct bitmap inode_bitmap; // i 结点位图
    struct list open_inodes;    // 本分区打开的 i 结点链表
};

/* 硬盘结构 */
struct disk {
    char name[8];                     // 硬盘名称
    struct ide_channel* my_channel;   // 所属 IDE 通道
    uint8_t dev_no;                   // 主盘 0, 从盘 1
    struct partition prim_parts[4];   // 主分区最多 4 个
    struct partition logic_parts[8];  // 逻辑分区最多支持 8 个
};

/* ATA/IDE 通道结构 */
struct ide_channel {
    char name[8];               // 通道名称
    uint16_t port_base;         // 通道起始端口基址
    uint8_t irq_no;             // 通道中断向量号
    struct lock lock;           // 通道互斥锁
    bool expecting_intr;        // 是否等待硬盘中断
    struct semaphore disk_done; // 用于阻塞/唤醒驱动线程
    struct disk devices[2];     // 一条通道挂一主一从两块盘
};

extern uint8_t channel_cnt;
extern struct ide_channel channels[2];
extern struct list partition_list;

void ide_init(void);
void ide_scan_disks(void);
void ide_read(struct disk* hd, uint32_t lba, void* buf, uint32_t sec_cnt);
void ide_write(struct disk* hd, uint32_t lba, void* buf, uint32_t sec_cnt);
void intr_hd_handler(uint8_t irq_no);

#endif
