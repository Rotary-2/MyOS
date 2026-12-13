#include "ide.h"
#include "stdio.h"
#include "stdio-kernel.h"
#include "debug.h"
#include "global.h"
#include "interrupt.h"
#include "sync.h"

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

uint8_t channel_cnt;            // 按硬盘数计算的 IDE 通道数
struct ide_channel channels[2]; // 最多两条 IDE 通道

/* 初始化 IDE 通道数据结构(本小节完成基础抽象, 读写与分区扫描在下一节实现) */
void ide_init(void) {
    printk("ide_init start\n");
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
        /* 信号量初值为 0, 请求硬盘后等待中断处理程序 sema_up 唤醒 */
        sema_init(&channel->disk_done, 0);

        for (uint8_t dev_no = 0; dev_no < 2; dev_no++) {
            struct disk* hd = &channel->devices[dev_no];
            hd->my_channel = channel;
            hd->dev_no = dev_no;
            snprintf(hd->name, sizeof(hd->name), "sd%c", 'a' + channel_no * 2 + dev_no);
        }
    }
    printk("ide_init done: hd_cnt=%u channel_cnt=%u\n", hd_cnt, channel_cnt);
}
