#include "ide.h"
#include "stdio.h"
#include "stdio-kernel.h"
#include "debug.h"
#include "global.h"
#include "interrupt.h"
#include "io.h"
#include "memory.h"
#include "string.h"
#include "sync.h"
#include "timer.h"

/* 硬盘寄存器端口偏移 */
#define reg_data(channel)       ((channel)->port_base + 0)
#define reg_error(channel)      ((channel)->port_base + 1)
#define reg_sect_cnt(channel)   ((channel)->port_base + 2)
#define reg_lba_l(channel)      ((channel)->port_base + 3)
#define reg_lba_m(channel)      ((channel)->port_base + 4)
#define reg_lba_h(channel)      ((channel)->port_base + 5)
#define reg_dev(channel)        ((channel)->port_base + 6)
#define reg_status(channel)     ((channel)->port_base + 7)
#define reg_cmd(channel)        (reg_status(channel))
#define reg_alt_status(channel) ((channel)->port_base + 0x206)
#define reg_ctl(channel)        reg_alt_status(channel)

/* 状态寄存器关键位 */
#define BIT_STAT_BSY    0x80
#define BIT_STAT_DRDY   0x40
#define BIT_STAT_DRQ    0x08

/* device 寄存器关键位 */
#define BIT_DEV_MBS     0xa0
#define BIT_DEV_LBA     0x40
#define BIT_DEV_DEV     0x10

/* ATA 命令 */
#define CMD_IDENTIFY     0xec
#define CMD_READ_SECTOR  0x20
#define CMD_WRITE_SECTOR 0x30

/* 当前镜像上限为 80 MiB */
#define MAX_LBA ((80 * 1024 * 1024 / 512) - 1)

/* MBR/EBR 分区表项(16 字节) */
struct partition_table_entry {
    uint8_t bootable;
    uint8_t start_head;
    uint8_t start_sec;
    uint8_t start_chs;
    uint8_t fs_type;
    uint8_t end_head;
    uint8_t end_sec;
    uint8_t end_chs;
    uint32_t start_lba;
    uint32_t sec_cnt;
} __attribute__((packed));

/* 引导扇区结构(512 字节) */
struct boot_sector {
    uint8_t other[446];
    struct partition_table_entry partition_table[4];
    uint16_t signature;
} __attribute__((packed));

uint8_t channel_cnt;
struct ide_channel channels[2];
struct list partition_list;

static uint32_t ext_lba_base = 0;
static uint8_t p_no = 0;
static uint8_t l_no = 0;

/* 选择读写的硬盘 */
static void select_disk(struct disk* hd) {
    uint8_t reg_device = BIT_DEV_MBS | BIT_DEV_LBA;
    if (hd->dev_no == 1) {
        reg_device |= BIT_DEV_DEV;
    }
    outb(reg_dev(hd->my_channel), reg_device);
}

/* 写入起始 LBA 与扇区数(sec_cnt 传 0 表示 256 扇区) */
static void select_sector(struct disk* hd, uint32_t lba, uint8_t sec_cnt) {
    ASSERT(lba <= MAX_LBA);
    struct ide_channel* channel = hd->my_channel;

    outb(reg_sect_cnt(channel), sec_cnt);
    outb(reg_lba_l(channel), (uint8_t)lba);
    outb(reg_lba_m(channel), (uint8_t)(lba >> 8));
    outb(reg_lba_h(channel), (uint8_t)(lba >> 16));
    outb(reg_dev(channel),
         (uint8_t)(BIT_DEV_MBS | BIT_DEV_LBA |
                   (hd->dev_no == 1 ? BIT_DEV_DEV : 0) | (lba >> 24)));
}

/* 向通道发送命令并标记等待中断 */
static void cmd_out(struct ide_channel* channel, uint8_t cmd) {
    channel->expecting_intr = true;
    outb(reg_cmd(channel), cmd);
}

/* 从硬盘数据端口读入 sec_cnt 个扇区(0 表示 256) */
static void read_from_sector(struct disk* hd, void* buf, uint8_t sec_cnt) {
    uint32_t size_in_byte = (sec_cnt == 0 ? 256u : (uint32_t)sec_cnt) * 512u;
    insw(reg_data(hd->my_channel), buf, size_in_byte / 2);
}

/* 向硬盘数据端口写入 sec_cnt 个扇区(0 表示 256) */
static void write2sector(struct disk* hd, const void* buf, uint8_t sec_cnt) {
    uint32_t size_in_byte = (sec_cnt == 0 ? 256u : (uint32_t)sec_cnt) * 512u;
    outsw(reg_data(hd->my_channel), buf, size_in_byte / 2);
}

/* 等待硬盘空闲并准备数据传输(最多 30 秒) */
static bool busy_wait(struct disk* hd) {
    struct ide_channel* channel = hd->my_channel;
    int32_t time_limit = 30 * 1000;
    while (time_limit >= 0) {
        uint8_t status = inb(reg_status(channel));
        if (!(status & BIT_STAT_BSY)) {
            return (status & BIT_STAT_DRQ) != 0;
        }
        mtime_sleep(10);
        time_limit -= 10;
    }
    return false;
}

/* 从硬盘读取 sec_cnt 个扇区到 buf */
void ide_read(struct disk* hd, uint32_t lba, void* buf, uint32_t sec_cnt) {
    ASSERT(lba <= MAX_LBA);
    ASSERT(sec_cnt > 0);
    lock_acquire(&hd->my_channel->lock);

    select_disk(hd);

    uint32_t secs_done = 0;
    while (secs_done < sec_cnt) {
        uint32_t secs_op = (secs_done + 256 <= sec_cnt) ? 256 : (sec_cnt - secs_done);
        select_sector(hd, lba + secs_done, (uint8_t)(secs_op == 256 ? 0 : secs_op));
        cmd_out(hd->my_channel, CMD_READ_SECTOR);

        sema_down(&hd->my_channel->disk_done);

        if (!busy_wait(hd)) {
            char error[64];
            snprintf(error, sizeof(error), "%s read sector %u failed\n", hd->name, lba + secs_done);
            PANIC(error);
        }

        read_from_sector(hd, (void*)((uint32_t)buf + secs_done * 512),
                         (uint8_t)(secs_op == 256 ? 0 : secs_op));
        secs_done += secs_op;
    }
    lock_release(&hd->my_channel->lock);
}

/* 将 buf 中 sec_cnt 个扇区写入硬盘 */
void ide_write(struct disk* hd, uint32_t lba, void* buf, uint32_t sec_cnt) {
    ASSERT(lba <= MAX_LBA);
    ASSERT(sec_cnt > 0);
    lock_acquire(&hd->my_channel->lock);

    select_disk(hd);

    uint32_t secs_done = 0;
    while (secs_done < sec_cnt) {
        uint32_t secs_op = (secs_done + 256 <= sec_cnt) ? 256 : (sec_cnt - secs_done);
        select_sector(hd, lba + secs_done, (uint8_t)(secs_op == 256 ? 0 : secs_op));
        cmd_out(hd->my_channel, CMD_WRITE_SECTOR);

        if (!busy_wait(hd)) {
            char error[64];
            snprintf(error, sizeof(error), "%s write sector %u failed\n", hd->name, lba + secs_done);
            PANIC(error);
        }

        write2sector(hd, (void*)((uint32_t)buf + secs_done * 512),
                     (uint8_t)(secs_op == 256 ? 0 : secs_op));
        sema_down(&hd->my_channel->disk_done);
        secs_done += secs_op;
    }
    lock_release(&hd->my_channel->lock);
}

/* 硬盘中断处理程序 */
void intr_hd_handler(uint8_t irq_no) {
    ASSERT(irq_no == 0x2e || irq_no == 0x2f);
    uint8_t ch_no = irq_no - 0x2e;
    struct ide_channel* channel = &channels[ch_no];
    ASSERT(channel->irq_no == irq_no);

    if (channel->expecting_intr) {
        channel->expecting_intr = false;
        sema_up(&channel->disk_done);
        /* 读状态寄存器确认中断, 否则控制器不再发下一次中断 */
        inb(reg_status(channel));
    }
}

/* 交换 IDENTIFY 返回字符串中相邻字节 */
static void swap_pairs_bytes(const char* dst, char* buf, uint32_t len) {
    uint32_t idx;
    for (idx = 0; idx < len; idx += 2) {
        buf[idx] = dst[idx + 1];
        buf[idx + 1] = dst[idx];
    }
    buf[idx] = '\0';
}

/* 发送 IDENTIFY 获取硬盘扇区数和型号 */
static void identify_disk(struct disk* hd) {
    char id_info[512];
    lock_acquire(&hd->my_channel->lock);
    select_disk(hd);
    cmd_out(hd->my_channel, CMD_IDENTIFY);
    sema_down(&hd->my_channel->disk_done);

    if (!busy_wait(hd)) {
        lock_release(&hd->my_channel->lock);
        char error[64];
        snprintf(error, sizeof(error), "%s identify failed\n", hd->name);
        PANIC(error);
    }
    read_from_sector(hd, id_info, 1);
    lock_release(&hd->my_channel->lock);

    char model[44];
    swap_pairs_bytes(&id_info[27 * 2], model, 40);
    /* 去掉末尾填充空格 */
    for (int i = 39; i >= 0 && model[i] == ' '; i--) {
        model[i] = '\0';
    }
    uint32_t sectors = *(uint32_t*)&id_info[60 * 2];
    printk("disk %s: %s, sectors=%u (%uMB)\n",
           hd->name, model, sectors, sectors / 2048);
}

/* 递归扫描硬盘 ext_lba 扇区中的 MBR/EBR 分区表 */
static void partition_scan(struct disk* hd, uint32_t ext_lba) {
    struct boot_sector* bs = sys_malloc(sizeof(struct boot_sector));
    if (bs == NULL) {
        PANIC("partition_scan: out of memory\n");
    }
    ide_read(hd, ext_lba, bs, 1);

    if (bs->signature != 0xaa55) {
        sys_free(bs);
        return;
    }

    struct partition_table_entry* p = bs->partition_table;
    for (uint8_t part_idx = 0; part_idx < 4; part_idx++, p++) {
        if (p->fs_type == 0x05) {
            if (ext_lba_base != 0) {
                partition_scan(hd, p->start_lba + ext_lba_base);
            } else {
                ext_lba_base = p->start_lba;
                partition_scan(hd, p->start_lba);
            }
        } else if (p->fs_type != 0) {
            if (ext_lba == 0) {
                if (p_no >= 4) {
                    break;
                }
                struct partition* part = &hd->prim_parts[p_no];
                part->start_lba = p->start_lba;
                part->sec_cnt = p->sec_cnt;
                part->my_disk = hd;
                list_append(&partition_list, &part->part_tag);
                snprintf(part->name, sizeof(part->name), "%s%u", hd->name, p_no + 1);
                p_no++;
            } else {
                if (l_no >= 8) {
                    break;
                }
                struct partition* part = &hd->logic_parts[l_no];
                part->start_lba = ext_lba + p->start_lba;
                part->sec_cnt = p->sec_cnt;
                part->my_disk = hd;
                list_append(&partition_list, &part->part_tag);
                snprintf(part->name, sizeof(part->name), "%s%u", hd->name, l_no + 5);
                l_no++;
            }
        }
    }
    sys_free(bs);
}

static bool print_partition_info(struct list_elem* pelem, int arg) {
    (void)arg;
    struct partition* part = elem2entry(struct partition, part_tag, pelem);
    printk("  %s: start=%u cnt=%u\n", part->name, part->start_lba, part->sec_cnt);
    return false;
}

/* 初始化 IDE 通道和中断处理程序(不发硬盘指令, 可在开中断前调用) */
void ide_init(void) {
    printk("ide_init start\n");
    list_init(&partition_list);
    uint8_t hd_cnt = *(uint8_t*)(0xc0000475);
    ASSERT(hd_cnt > 0);
    channel_cnt = DIV_ROUND_UP(hd_cnt, 2);

    for (uint8_t channel_no = 0; channel_no < channel_cnt; channel_no++) {
        struct ide_channel* channel = &channels[channel_no];
        snprintf(channel->name, sizeof(channel->name), "ide%u", channel_no);

        switch (channel_no) {
        case 0:
            channel->port_base = 0x1f0;
            channel->irq_no = 0x20 + 14;
            break;
        case 1:
            channel->port_base = 0x170;
            channel->irq_no = 0x20 + 15;
            break;
        }

        channel->expecting_intr = false;
        lock_init(&channel->lock);
        sema_init(&channel->disk_done, 0);
        register_handler(channel->irq_no, intr_hd_handler);

        for (uint8_t dev_no = 0; dev_no < 2; dev_no++) {
            struct disk* hd = &channel->devices[dev_no];
            hd->my_channel = channel;
            hd->dev_no = dev_no;
            snprintf(hd->name, sizeof(hd->name), "sd%c", 'a' + channel_no * 2 + dev_no);
        }
    }
    printk("ide_init done: hd_cnt=%u ch=%u\n", hd_cnt, channel_cnt);
}

/* 开中断后调用: 读取各盘参数并扫描从盘分区表 */
void ide_scan_disks(void) {
    uint8_t hd_cnt = *(uint8_t*)(0xc0000475);
    uint8_t seen = 0;

    for (uint8_t ch_no = 0; ch_no < channel_cnt && seen < hd_cnt; ch_no++) {
        struct ide_channel* channel = &channels[ch_no];
        for (uint8_t dev_no = 0; dev_no < 2 && seen < hd_cnt; dev_no++, seen++) {
            struct disk* hd = &channel->devices[dev_no];
            identify_disk(hd);
            if (!(ch_no == 0 && dev_no == 0)) {
                p_no = 0;
                l_no = 0;
                ext_lba_base = 0;
                partition_scan(hd, 0);
            }
        }
    }
    printk("partitions:\n");
    list_traversal(&partition_list, print_partition_info, 0);
}
