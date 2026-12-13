#ifndef __FS_INODE_H
#define __FS_INODE_H

#include "stdint.h"
#include "global.h"
#include "list.h"

/* inode 结构 */
struct inode {
    uint32_t i_no;              // inode 编号
    uint32_t i_size;            // 文件大小或目录项总字节数
    uint32_t i_open_cnts;       // 打开次数
    bool write_deny;            // 写互斥标志
    uint32_t i_sectors[13];     // [0..11] 直接块, [12] 一级间接块指针
    struct list_elem inode_tag; // 已打开 inode 链表结点
};

#endif
