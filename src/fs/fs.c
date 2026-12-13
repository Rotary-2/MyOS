#include "fs.h"
#include "super_block.h"
#include "inode.h"
#include "dir.h"
#include "ide.h"
#include "memory.h"
#include "string.h"
#include "stdio-kernel.h"
#include "debug.h"
#include "global.h"

struct partition* cur_part;

/* 格式化单个分区, 写入超级块、位图、inode 表和根目录 */
static void partition_format(struct partition* part) {
    uint32_t boot_sector_sects = 1;
    uint32_t super_block_sects = 1;
    uint32_t inode_bitmap_sects = DIV_ROUND_UP(MAX_FILES_PER_PART, BITS_PER_SECTOR);
    uint32_t inode_table_sects = DIV_ROUND_UP(sizeof(struct inode) * MAX_FILES_PER_PART, SECTOR_SIZE);
    uint32_t used_sects = boot_sector_sects + super_block_sects + inode_bitmap_sects + inode_table_sects;
    uint32_t free_sects = part->sec_cnt - used_sects;

    uint32_t block_bitmap_sects = DIV_ROUND_UP(free_sects, BITS_PER_SECTOR);
    uint32_t block_bitmap_bit_len = free_sects - block_bitmap_sects;
    block_bitmap_sects = DIV_ROUND_UP(block_bitmap_bit_len, BITS_PER_SECTOR);

    struct super_block sb;
    memset(&sb, 0, sizeof(sb));
    sb.magic = FS_MAGIC;
    sb.sec_cnt = part->sec_cnt;
    sb.part_lba_base = part->start_lba;
    sb.inode_cnt = MAX_FILES_PER_PART;
    sb.block_bitmap_lba = sb.part_lba_base + 2;
    sb.block_bitmap_sects = block_bitmap_sects;
    sb.inode_bitmap_lba = sb.block_bitmap_lba + sb.block_bitmap_sects;
    sb.inode_bitmap_sects = inode_bitmap_sects;
    sb.inode_table_lba = sb.inode_bitmap_lba + sb.inode_bitmap_sects;
    sb.inode_table_sects = inode_table_sects;
    sb.data_start_lba = sb.inode_table_lba + sb.inode_table_sects;
    sb.root_inode_no = 0;
    sb.dir_entry_size = sizeof(struct dir_entry);

    struct disk* hd = part->my_disk;
    ide_write(hd, part->start_lba + 1, &sb, 1);

    uint32_t buf_sects = sb.block_bitmap_sects >= sb.inode_bitmap_sects
                         ? sb.block_bitmap_sects : sb.inode_bitmap_sects;
    buf_sects = buf_sects >= sb.inode_table_sects ? buf_sects : sb.inode_table_sects;
    uint32_t buf_size = buf_sects * SECTOR_SIZE;
    uint8_t* buf = (uint8_t*)sys_malloc(buf_size);
    if (buf == NULL) {
        PANIC("partition_format: out of memory\n");
    }

    /* 初始化块位图, 第 0 块留给根目录, 末扇区多余无效位置 1 */
    buf[0] |= 0x01;
    uint32_t block_bitmap_last_byte = block_bitmap_bit_len / 8;
    uint8_t block_bitmap_last_bit = (uint8_t)(block_bitmap_bit_len % 8);
    uint32_t last_size = SECTOR_SIZE - (block_bitmap_last_byte % SECTOR_SIZE);
    memset(&buf[block_bitmap_last_byte], 0xff, last_size);
    for (uint8_t bit_idx = 0; bit_idx < block_bitmap_last_bit; bit_idx++) {
        buf[block_bitmap_last_byte] &= (uint8_t)~(1 << bit_idx);
    }
    ide_write(hd, sb.block_bitmap_lba, buf, sb.block_bitmap_sects);

    /* 初始化 inode 位图, 第 0 个 inode 留给根目录 */
    memset(buf, 0, buf_size);
    buf[0] |= 0x01;
    ide_write(hd, sb.inode_bitmap_lba, buf, sb.inode_bitmap_sects);

    /* 初始化 inode 表第 0 项(根目录) */
    memset(buf, 0, buf_size);
    struct inode* root_inode = (struct inode*)buf;
    root_inode->i_size = sb.dir_entry_size * 2;
    root_inode->i_no = 0;
    root_inode->i_sectors[0] = sb.data_start_lba;
    ide_write(hd, sb.inode_table_lba, buf, sb.inode_table_sects);

    /* 初始化根目录的 . 和 .. 两个目录项 */
    memset(buf, 0, buf_size);
    struct dir_entry* p_de = (struct dir_entry*)buf;
    memcpy(p_de->filename, ".", 1);
    p_de->i_no = 0;
    p_de->f_type = FT_DIRECTORY;
    p_de++;
    memcpy(p_de->filename, "..", 2);
    p_de->i_no = 0;
    p_de->f_type = FT_DIRECTORY;
    ide_write(hd, sb.data_start_lba, buf, 1);

    printk("format %s done: data_lba=%u\n", part->name, sb.data_start_lba);
    sys_free(buf);
}

/* 在分区链表中查找 part_name 并挂载到 cur_part */
static bool mount_partition(struct list_elem* pelem, int arg) {
    char* part_name = (char*)arg;
    struct partition* part = elem2entry(struct partition, part_tag, pelem);
    if (strcmp(part->name, part_name) != 0) {
        return false;
    }

    struct disk* hd = part->my_disk;
    struct super_block* sb_buf = (struct super_block*)sys_malloc(SECTOR_SIZE);
    if (sb_buf == NULL) {
        PANIC("mount_partition: out of memory\n");
    }
    memset(sb_buf, 0, SECTOR_SIZE);
    ide_read(hd, part->start_lba + 1, sb_buf, 1);
    if (sb_buf->magic != FS_MAGIC) {
        sys_free(sb_buf);
        PANIC("mount_partition: invalid superblock magic\n");
    }

    part->sb = (struct super_block*)sys_malloc(sizeof(struct super_block));
    if (part->sb == NULL) {
        PANIC("mount_partition: alloc sb failed\n");
    }
    memcpy(part->sb, sb_buf, sizeof(struct super_block));

    uint32_t bb_bytes = sb_buf->block_bitmap_sects * SECTOR_SIZE;
    part->block_bitmap.bits = (uint8_t*)sys_malloc(bb_bytes);
    if (part->block_bitmap.bits == NULL) {
        PANIC("mount_partition: alloc block bitmap failed\n");
    }
    part->block_bitmap.btmp_bytes_len = bb_bytes;
    ide_read(hd, sb_buf->block_bitmap_lba, part->block_bitmap.bits, sb_buf->block_bitmap_sects);

    uint32_t ib_bytes = sb_buf->inode_bitmap_sects * SECTOR_SIZE;
    part->inode_bitmap.bits = (uint8_t*)sys_malloc(ib_bytes);
    if (part->inode_bitmap.bits == NULL) {
        PANIC("mount_partition: alloc inode bitmap failed\n");
    }
    part->inode_bitmap.btmp_bytes_len = ib_bytes;
    ide_read(hd, sb_buf->inode_bitmap_lba, part->inode_bitmap.bits, sb_buf->inode_bitmap_sects);

    list_init(&part->open_inodes);
    cur_part = part;
    sys_free(sb_buf);
    printk("mount %s done: magic=0x%x\n", part->name, cur_part->sb->magic);
    return true;
}

/* 搜索从盘分区, 没有文件系统就格式化, 最后默认挂载 sdb1 */
void filesys_init(void) {
    ASSERT(sizeof(struct super_block) == SECTOR_SIZE);

    struct super_block* sb_buf = (struct super_block*)sys_malloc(SECTOR_SIZE);
    if (sb_buf == NULL) {
        PANIC("filesys_init: out of memory\n");
    }

    printk("fs scan start\n");
    for (uint8_t channel_no = 0; channel_no < channel_cnt; channel_no++) {
        for (uint8_t dev_no = 0; dev_no < 2; dev_no++) {
            if (channel_no == 0 && dev_no == 0) {
                continue;
            }
            struct disk* hd = &channels[channel_no].devices[dev_no];
            for (uint8_t part_idx = 0; part_idx < 12; part_idx++) {
                struct partition* part = part_idx < 4
                    ? &hd->prim_parts[part_idx]
                    : &hd->logic_parts[part_idx - 4];
                if (part->sec_cnt == 0) {
                    continue;
                }
                memset(sb_buf, 0, SECTOR_SIZE);
                ide_read(hd, part->start_lba + 1, sb_buf, 1);
                if (sb_buf->magic == FS_MAGIC) {
                    printk("%s has fs\n", part->name);
                } else {
                    partition_format(part);
                }
            }
        }
    }
    sys_free(sb_buf);

    char default_part[8] = "sdb1";
    list_traversal(&partition_list, mount_partition, (int)default_part);
}
