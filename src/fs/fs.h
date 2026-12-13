#ifndef __FS_FS_H
#define __FS_FS_H

#include "stdint.h"

#define MAX_FILES_PER_PART 4096
#define BITS_PER_SECTOR    4096
#define SECTOR_SIZE        512
#define BLOCK_SIZE         SECTOR_SIZE
#define FS_MAGIC           0x19590318

enum file_types {
    FT_UNKNOWN,
    FT_REGULAR,
    FT_DIRECTORY
};

extern struct partition* cur_part;

void filesys_init(void);

#endif
