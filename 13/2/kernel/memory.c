#include "memory.h"
#include "bitmap.h"
#include "stdint.h"
#include "global.h"
#include "debug.h"
#include "print.h"
#include "string.h"
#include "sync.h"
#include "process.h"

/***************  位图地址 ********************
 * 因为0xc009f000是内核主线程栈顶, 0xc009e000是内核主线程的pcb.
 * 一个页框大小的位图可表示128M内存, 位图位置安排在地址0xc009a000,
 * 这样本系统最大支持4个页框的位图, 即512M */
#define MEM_BITMAP_BASE 0xc009a000
/*************************************/

#define PDE_IDX(addr) ((addr & 0xffc00000) >> 22)
#define PTE_IDX(addr) ((addr & 0x003ff000) >> 12)

/* 0xc0000000是内核从虚拟地址3G起. 0x100000意指跨过低端1M内存, 使虚拟地址在逻辑上连续 */
#define K_HEAP_START 0xc0100000

/* 内存池结构, 生成两个实例用于管理内核内存池和用户内存池 */
struct pool {
    struct bitmap pool_bitmap;          // 本内存池用到的位图结构, 用于管理物理内存
    uint32_t phy_addr_start;            // 本内存池所管理物理内存的起始地址
    uint32_t pool_size;                 // 本内存池字节容量
    struct lock lock;		            // 申请内存时互斥
};

struct pool kernel_pool, user_pool;         // 生成内核内存池和用户内存池
struct virtual_addr kernel_vaddr;	        // 此结构是用来给内核分配虚拟地址

/* arena: 页框起始处保存的管理信息, 其后的空间按块划分 */
struct arena {
    struct mem_block_desc* desc;            // 本 arena 所属的内存块描述符, 大块时为 NULL
    uint32_t cnt;                           // 大块时为页框数, 小块时为空闲块数
    bool large;                             // true 表示大块分配
};

/* 内核堆的 7 档内存块描述符 */
struct mem_block_desc k_block_descs[DESC_CNT];

/* 在pf表示的虚拟内存池中申请pg_cnt个虚拟页,
 * 成功则返回虚拟页的起始地址, 失败则返回NULL */
static void* vaddr_get(enum pool_flags pf, uint32_t pg_cnt) {
    int bit_idx_start = -1;
    uint32_t vaddr_start = 0;
    uint32_t cnt = 0;
    if (pf == PF_KERNEL) {
        bit_idx_start  = bitmap_scan(&kernel_vaddr.vaddr_bitmap, pg_cnt);
        if (bit_idx_start == -1) {
            return NULL;
        }
        while (cnt < pg_cnt) {
            bitmap_set(&kernel_vaddr.vaddr_bitmap, bit_idx_start + cnt++, 1);
        }
        vaddr_start = kernel_vaddr.vaddr_start + bit_idx_start * PG_SIZE;
    } else {
        /* 用户内存池: 从当前进程自己的虚拟地址位图中申请 */
        struct task_struct* cur = running_thread();
        struct bitmap* vaddr_bitmap = &cur->userprog_vaddr.vaddr_bitmap;
        bit_idx_start = bitmap_scan(vaddr_bitmap, pg_cnt);
        if (bit_idx_start == -1) {
            return NULL;
        }
        while (cnt < pg_cnt) {
            bitmap_set(vaddr_bitmap, bit_idx_start + cnt++, 1);
        }
        vaddr_start = cur->userprog_vaddr.vaddr_start + bit_idx_start * PG_SIZE;

        /* 不能占用最后一个页面(用户栈所在页), 越界时回滚刚设置的位图位 */
        if (vaddr_start + pg_cnt * PG_SIZE > (0xc0000000 - PG_SIZE)) {
            for (cnt = 0; cnt < pg_cnt; cnt++) {
                bitmap_set(vaddr_bitmap, bit_idx_start + cnt, 0);
            }
            return NULL;
        }
    }
    return (void*)vaddr_start;
}

/* 得到虚拟地址vaddr对应的pte指针 */
uint32_t* pte_ptr(uint32_t vaddr) {
    /* 先访问到页表自己 + \
        * 再用页目录项pde(页目录内页表的索引)作为pte访问到页表 + \
        * 再用pte的索引作为页内偏移 */
    uint32_t* pte = (uint32_t*)(0xffc00000 + ((vaddr & 0xffc00000) >> 10) + PTE_IDX(vaddr) * 4);
    return pte;
}

/* 得到虚拟地址vaddr对应的pde的指针 */
uint32_t* pde_ptr(uint32_t vaddr) {
    /* 0xfffff是用来访问到页表本身所在的地址 */
    uint32_t* pde = (uint32_t*)((0xfffff000) + PDE_IDX(vaddr) * 4);
    return pde;
}

/* 在m_pool指向的物理内存池中分配1个物理页, 
 * 成功则返回页框的物理地址, 失败则返回NULL */
static void* palloc(struct pool* m_pool) {
    /* 扫描或设置位图要保证原子操作 */
    int bit_idx = bitmap_scan(&m_pool->pool_bitmap, 1);    // 找一个物理页面
    if (bit_idx == -1) {
        return NULL;
    }

    bitmap_set(&m_pool->pool_bitmap, bit_idx, 1);      // 将此位bit_idx置1
    uint32_t page_phyaddr = ((bit_idx * PG_SIZE) + m_pool->phy_addr_start);
    return (void*)page_phyaddr;
}

/* 页表中添加虚拟地址_vaddr与物理地址_page_phyaddr的映射,
 * 若为页表自身申请页框失败则返回 false, 否则返回 true */
static bool page_table_add(void* _vaddr, void* _page_phyaddr) {
    uint32_t vaddr = (uint32_t)_vaddr, page_phyaddr = (uint32_t)_page_phyaddr;
    uint32_t* pde = pde_ptr(vaddr);
    uint32_t* pte = pte_ptr(vaddr);

    /************************   注意   *************************
        * 执行*pte, 会访问到空的pde。所以确保pde创建完成后才能执行*pte,
        * 否则会引发page_fault。因此在*pde为0时, *pte只能出现在下面else语句块中的*pde后面。
        * *********************************************************/
    /* 先在页目录内判断目录项的P位, 若为1, 则表示该表已存在 */
    if (*pde & 0x00000001) {     // 页目录项和页表项的第0位为P, 此处判断目录项是否存在
        ASSERT(!(*pte & 0x00000001));

        if (!(*pte & 0x00000001)) {      // 只要是创建页表, pte就不应该存在， 多判断一下放心
            *pte = (page_phyaddr | PG_US_U | PG_RW_W | PG_P_1);      // US = 1, RW = 1, P = 1
        } else {    // 执行不到, ASSERT先执行
            PANIC("pte repeat");
            *pte = (page_phyaddr | PG_US_U | PG_RW_W | PG_P_1);      // US = 1, RW = 1, P = 1
        }
    } else {    // 页目录项不存在, 所以要先创建页目录再创建页表项
        /* 页表中用到的页框一律从内核空间分配。
         * 若当前线程已经持有 kernel_pool.lock(内核分配路径), 这里不能再申请一次,
         * 否则会嵌套死锁; 只有用户分配路径才需要临时加锁。 */
        bool need_lock = (kernel_pool.lock.holder != running_thread());
        if (need_lock) {
            lock_acquire(&kernel_pool.lock);
        }
        uint32_t pde_phyaddr = (uint32_t)palloc(&kernel_pool);
        if (need_lock) {
            lock_release(&kernel_pool.lock);
        }
        if (pde_phyaddr == 0) {
            return false;
        }

        *pde = (pde_phyaddr | PG_US_U | PG_RW_W | PG_P_1);

        /* 分配到的物理页地址pde_phyaddr对应的物理内存清0,
        * 避免里面的陈旧数据变成了页表项, 从而让页表混乱
        * 访问到pde对应的物理地址, 用pte取高20位便可
        * 因为pte是基于该pde对应的物理地址内再寻址,
        * 把低12位置0便是该pde对应的物理页的起始*/
        memset((void*)((int)pte & 0xfffff000), 0, PG_SIZE);

        ASSERT(!(*pte & 0x00000001));
        *pte = (page_phyaddr | PG_US_U | PG_RW_W | PG_P_1);      // US = 1, RW = 1, P = 1
    }
    return true;
}

/* 释放一个物理页框, 根据物理地址判断它属于哪个内存池 */
static void pfree(uint32_t pg_phy_addr) {
    struct pool* mem_pool;
    uint32_t bit_idx;
    if (pg_phy_addr >= user_pool.phy_addr_start) {
        mem_pool = &user_pool;
        bit_idx = (pg_phy_addr - user_pool.phy_addr_start) / PG_SIZE;
    } else {
        mem_pool = &kernel_pool;
        bit_idx = (pg_phy_addr - kernel_pool.phy_addr_start) / PG_SIZE;
    }

    ASSERT((pg_phy_addr % PG_SIZE) == 0);
    if (bit_idx >= mem_pool->pool_bitmap.btmp_bytes_len * 8) {
        return;
    }
    bitmap_set(&mem_pool->pool_bitmap, bit_idx, 0);
}

/* 清除虚拟地址vaddr对应页表项的P位, 并刷新TLB */
static void page_table_pte_remove(uint32_t vaddr) {
    uint32_t* pte = pte_ptr(vaddr);
    *pte &= ~PG_P_1;
    asm volatile ("invlpg %0" : : "m" (vaddr) : "memory");
}

/* 在pf表示的虚拟内存池中释放pg_cnt个虚拟页 */
static void vaddr_remove(enum pool_flags pf, void* _vaddr, uint32_t pg_cnt) {
    uint32_t bit_idx_start = 0, vaddr = (uint32_t)_vaddr, cnt = 0;
    if (pf == PF_KERNEL) {
        bit_idx_start = (vaddr - kernel_vaddr.vaddr_start) / PG_SIZE;
        while (cnt < pg_cnt) {
            bitmap_set(&kernel_vaddr.vaddr_bitmap, bit_idx_start + cnt++, 0);
        }
    } else {
        struct task_struct* cur = running_thread();
        bit_idx_start = (vaddr - cur->userprog_vaddr.vaddr_start) / PG_SIZE;
        while (cnt < pg_cnt) {
            bitmap_set(&cur->userprog_vaddr.vaddr_bitmap, bit_idx_start + cnt++, 0);
        }
    }
}

/* 分配pg_cnt个页空间, 成功则返回起始虚拟地址, 失败则返回NULL */
void* malloc_page(enum pool_flags pf, uint32_t pg_cnt) {
    if (pg_cnt == 0 || pg_cnt >= 3840) {
        return NULL;
    }
    /***********   malloc_page的原理是三个动作的合成:   ***********
         1.通过vaddr_get在虚拟内存池中申请虚拟地址
        2.通过palloc在物理内存池中申请物理页
        3.通过page_table_add将以上得到的虚拟地址和物理地址在页表中完成映射
    ***************************************************************/
    void* vaddr_start = vaddr_get(pf, pg_cnt);
    if (vaddr_start == NULL) {
        return NULL;
    }

    uint32_t vaddr = (uint32_t)vaddr_start;
    uint32_t mapped_cnt = 0;
    struct pool* mem_pool = pf & PF_KERNEL ? &kernel_pool : &user_pool;

    /* 因为虚拟地址是连续的, 但物理地址可以是不连续的, 所以逐个映射 */
    while (mapped_cnt < pg_cnt) {
        void* page_phyaddr = palloc(mem_pool);
        if (page_phyaddr == NULL) {
            break;
        }

        if (!page_table_add((void*)vaddr, page_phyaddr)) {
            /* 当前物理页已申请但未成功建立映射, 需要单独归还 */
            pfree((uint32_t)page_phyaddr);
            break;
        }
        vaddr += PG_SIZE;    // 下一个虚拟页
        mapped_cnt++;
    }

    if (mapped_cnt < pg_cnt) {
        /* 回滚已经成功映射的页面, 并释放本次申请的全部虚拟位图位 */
        for (uint32_t i = 0; i < mapped_cnt; i++) {
            uint32_t rollback_vaddr = (uint32_t)vaddr_start + i * PG_SIZE;
            pfree(addr_v2p(rollback_vaddr));
            page_table_pte_remove(rollback_vaddr);
        }
        vaddr_remove(pf, vaddr_start, pg_cnt);
        return NULL;
    }
    return vaddr_start;
}

/* 从内核物理内存池申请pg_cnt页内存, 成功则返回其虚拟地址, 失败则返回NULL */
void* get_kernel_pages(uint32_t pg_cnt) {
    lock_acquire(&kernel_pool.lock);
    void* vaddr = malloc_page(PF_KERNEL, pg_cnt);
    if (vaddr != NULL) {    // 若分配的地址不为空, 将页框清零后返回
        memset(vaddr, 0, pg_cnt * PG_SIZE);
    }
    lock_release(&kernel_pool.lock);
    return vaddr;
}

/* 在用户空间中申请4k内存,并返回其虚拟地址 */
void* get_user_pages(uint32_t pg_cnt) {
    lock_acquire(&user_pool.lock);
    void* vaddr = malloc_page(PF_USER, pg_cnt);
    if (vaddr != NULL) {
        memset(vaddr, 0, pg_cnt * PG_SIZE);
    }
    lock_release(&user_pool.lock);
    return vaddr;
}

/* 将地址vaddr与pf池中的物理地址关联, 仅支持一页空间分配 */
void* get_a_page(enum pool_flags pf, uint32_t vaddr) {
    struct pool* mem_pool = pf & PF_KERNEL ? &kernel_pool : &user_pool;
    lock_acquire(&mem_pool->lock);

    /* 先将虚拟地址对应的位图置1 */
    struct task_struct* cur = running_thread();
    int32_t bit_idx = -1;
    struct bitmap* vaddr_bitmap = NULL;

    /* 若当前是用户进程申请用户内存, 就修改用户进程自己的虚拟地址位图 */
    if (cur->pgdir != NULL && pf == PF_USER) {
        bit_idx = (vaddr - cur->userprog_vaddr.vaddr_start) / PG_SIZE;
        ASSERT(bit_idx > 0);
        vaddr_bitmap = &cur->userprog_vaddr.vaddr_bitmap;
        bitmap_set(vaddr_bitmap, bit_idx, 1);

    } else if (cur->pgdir == NULL && pf == PF_KERNEL){
    /* 如果是内核线程申请内核内存, 就修改kernel_vaddr. */
        bit_idx = (vaddr - kernel_vaddr.vaddr_start) / PG_SIZE;
        ASSERT(bit_idx > 0);
        vaddr_bitmap = &kernel_vaddr.vaddr_bitmap;
        bitmap_set(vaddr_bitmap, bit_idx, 1);
    } else {
        lock_release(&mem_pool->lock);
        PANIC("get_a_page:not allow kernel alloc userspace or user alloc kernelspace by get_a_page");
        return NULL;
    }

    void* page_phyaddr = palloc(mem_pool);
    if (page_phyaddr == NULL) {
        /* palloc 失败时回滚刚设置的虚拟地址位图位 */
        bitmap_set(vaddr_bitmap, bit_idx, 0);
        lock_release(&mem_pool->lock);
        return NULL;
    }

    if (!page_table_add((void*)vaddr, page_phyaddr)) {
        /* 页表页框分配失败, 归还刚申请的物理页和虚拟位图位 */
        pfree((uint32_t)page_phyaddr);
        bitmap_set(vaddr_bitmap, bit_idx, 0);
        lock_release(&mem_pool->lock);
        return NULL;
    }
    lock_release(&mem_pool->lock);
    return (void*)vaddr;
}

/* 得到虚拟地址映射到的物理地址 */
uint32_t addr_v2p(uint32_t vaddr) {
    uint32_t* pte = pte_ptr(vaddr);
    /* (*pte)的值是页表所在的物理页框地址,
    * 去掉其低12位的页表项属性+虚拟地址vaddr的低12位 */
    return ((*pte & 0xfffff000) + (vaddr & 0x00000fff));
}

/* 释放pg_cnt个以_vaddr为起始的页面, 同时清除页表映射和虚拟地址位图 */
static void mfree_page(enum pool_flags pf, void* _vaddr, uint32_t pg_cnt) {
    uint32_t vaddr = (uint32_t)_vaddr;
    ASSERT(pg_cnt >= 1 && (vaddr % PG_SIZE) == 0);

    uint32_t pg_phy_addr = addr_v2p(vaddr);
    ASSERT((pg_phy_addr % PG_SIZE) == 0 && pg_phy_addr >= 0x102000);

    uint32_t cnt = 0;
    while (cnt < pg_cnt) {
        pg_phy_addr = addr_v2p(vaddr);
        ASSERT((pg_phy_addr % PG_SIZE) == 0 && pg_phy_addr >= 0x102000);
        pfree(pg_phy_addr);
        page_table_pte_remove(vaddr);
        vaddr += PG_SIZE;
        cnt++;
    }
    vaddr_remove(pf, _vaddr, pg_cnt);
}

/* 由arena和块索引得到块地址 */
static void* arena2block(struct arena* a, uint32_t idx) {
    return (void*)((uint32_t)a + sizeof(struct arena) + idx * a->desc->block_size);
}

/* 由块地址得到其所属的arena地址(arena位于页框起始处) */
static struct arena* block2arena(struct mem_block* b) {
    return (struct arena*)((uint32_t)b & 0xfffff000);
}

/* 初始化内存块描述符数组, 共 16~1024 字节 7 档 */
void block_desc_init(struct mem_block_desc* desc_array) {
    uint32_t desc_idx, block_size = 16;
    for (desc_idx = 0; desc_idx < DESC_CNT; desc_idx++) {
        desc_array[desc_idx].block_size = block_size;
        desc_array[desc_idx].blocks_per_arena =
            (PG_SIZE - sizeof(struct arena)) / block_size;
        list_init(&desc_array[desc_idx].free_list);
        block_size *= 2;
    }
}

/* 申请size字节内存, 成功返回内存块地址, 失败返回NULL */
void* sys_malloc(uint32_t size) {
    enum pool_flags pf;
    struct pool* mem_pool;
    uint32_t pool_size;
    struct mem_block_desc* descs;
    struct task_struct* cur_thread = running_thread();

    /* 内核线程使用内核堆, 用户进程使用自己的用户堆 */
    if (cur_thread->pgdir == NULL) {
        pf = PF_KERNEL;
        pool_size = kernel_pool.pool_size;
        mem_pool = &kernel_pool;
        descs = k_block_descs;
    } else {
        pf = PF_USER;
        pool_size = user_pool.pool_size;
        mem_pool = &user_pool;
        descs = cur_thread->u_block_desc;
    }

    if (size == 0 || size >= pool_size) {
        return NULL;
    }

    lock_acquire(&mem_pool->lock);

    if (size > 1024) {
        /* 大块: 单独申请若干连续页, 页面起始处放arena */
        if (size > 0xffffffffu - sizeof(struct arena)) {
            lock_release(&mem_pool->lock);
            return NULL;
        }
        uint32_t page_cnt = DIV_ROUND_UP(size + sizeof(struct arena), PG_SIZE);
        if (page_cnt == 0 || page_cnt >= 3840) {
            lock_release(&mem_pool->lock);
            return NULL;
        }

        struct arena* a = malloc_page(pf, page_cnt);
        if (a == NULL) {
            lock_release(&mem_pool->lock);
            return NULL;
        }
        memset(a, 0, page_cnt * PG_SIZE);
        a->desc = NULL;
        a->cnt = page_cnt;
        a->large = true;
        lock_release(&mem_pool->lock);
        return (void*)(a + 1);
    }

    /* 小块: 匹配 16~1024 字节的描述符 */
    uint32_t desc_idx;
    for (desc_idx = 0; desc_idx < DESC_CNT; desc_idx++) {
        if (size <= descs[desc_idx].block_size) {
            break;
        }
    }
    if (desc_idx == DESC_CNT) {
        lock_release(&mem_pool->lock);
        return NULL;
    }

    if (list_empty(&descs[desc_idx].free_list)) {
        /* 没有空闲块时申请一页作为arena, 切块后全部挂入free_list */
        struct arena* a = malloc_page(pf, 1);
        if (a == NULL) {
            lock_release(&mem_pool->lock);
            return NULL;
        }
        memset(a, 0, PG_SIZE);
        a->desc = &descs[desc_idx];
        a->large = false;
        a->cnt = descs[desc_idx].blocks_per_arena;

        for (uint32_t block_idx = 0;
             block_idx < descs[desc_idx].blocks_per_arena;
             block_idx++) {
            struct mem_block* b = arena2block(a, block_idx);
            ASSERT(!elem_find(&a->desc->free_list, &b->free_elem));
            list_append(&a->desc->free_list, &b->free_elem);
        }
    }

    struct mem_block* b = elem2entry(struct mem_block, free_elem,
                                     list_pop(&descs[desc_idx].free_list));
    memset(b, 0, descs[desc_idx].block_size);
    struct arena* a = block2arena(b);
    a->cnt--;
    lock_release(&mem_pool->lock);
    return (void*)b;
}

/* 释放ptr指向的内存 */
void sys_free(void* ptr) {
    if (ptr == NULL) {
        return;
    }

    enum pool_flags pf;
    struct pool* mem_pool;
    if (running_thread()->pgdir == NULL) {
        /* 内核堆的合法范围 */
        if ((uint32_t)ptr < K_HEAP_START) {
            return;
        }
        pf = PF_KERNEL;
        mem_pool = &kernel_pool;
    } else {
        /* 用户进程只能释放用户堆范围内的地址, 且不包含用户栈所在页 */
        if ((uint32_t)ptr < USER_VADDR_START ||
            (uint32_t)ptr >= (0xc0000000 - PG_SIZE)) {
            return;
        }
        pf = PF_USER;
        mem_pool = &user_pool;
    }

    lock_acquire(&mem_pool->lock);

    struct mem_block* b = (struct mem_block*)ptr;
    struct arena* a = block2arena(b);
    ASSERT(a->large == true || a->large == false);

    if (a->large == true) {
        /* 大块: arena记录了页框数 */
        mfree_page(pf, a, a->cnt);
    } else {
        /* 小块: 归还到对应描述符的空闲链表 */
        ASSERT(a->desc != NULL);
        list_append(&a->desc->free_list, &b->free_elem);

        if (++a->cnt == a->desc->blocks_per_arena) {
            /* 此arena的块已全部空闲, 从链表中移除后释放整页 */
            for (uint32_t block_idx = 0;
                 block_idx < a->desc->blocks_per_arena;
                 block_idx++) {
                struct mem_block* block = arena2block(a, block_idx);
                ASSERT(elem_find(&a->desc->free_list, &block->free_elem));
                list_remove(&block->free_elem);
            }
            mfree_page(pf, a, 1);
        }
    }

    lock_release(&mem_pool->lock);
}

/* 初始化内存池 */
static void mem_pool_init(uint32_t all_mem) {
    put_str("   mem_pool_init start\n");
    uint32_t page_table_size = PG_SIZE * 256;   // 页表大小 = 1页的页目录表+第0和第768个页目录项指向同一个页表+
                                                // 第769~1022个页目录项共指向254个页表, 共256个页框
    uint32_t used_mem = page_table_size + 0x100000;	  // 0x100000为低端1M内存
    uint32_t free_mem = all_mem - used_mem;
    uint16_t all_free_pages = free_mem / PG_SIZE;		// 1页为4k, 不管总内存是不是4k的倍数,
                                                // 对于以页为单位的内存分配策略, 不足1页的内存不用考虑了。
    uint16_t kernel_free_pages = all_free_pages / 2;
    uint16_t user_free_pages = all_free_pages - kernel_free_pages;  
    
    /* 为简化位图操作，余数不处理，坏处是这样做会丢内存。
    好处是不用做内存的越界检查, 因为位图表示的内存少于实际物理内存 */
    uint32_t kbm_length = kernel_free_pages / 8;		// Kernel BitMap的长度, 位图中的一位表示一页, 以字节为单位
    uint32_t ubm_length = user_free_pages / 8;			// User BitMap的长度

    uint32_t kp_start = used_mem;				                    // Kernel Pool start, 内核内存池的起始地址
    uint32_t up_start = kp_start + kernel_free_pages * PG_SIZE;	    // User Pool start, 用户内存池的起始地址

    kernel_pool.phy_addr_start = kp_start;
    user_pool.phy_addr_start = up_start;

    kernel_pool.pool_size = kernel_free_pages * PG_SIZE;
    user_pool.pool_size	 = user_free_pages * PG_SIZE;

    kernel_pool.pool_bitmap.btmp_bytes_len = kbm_length;
    user_pool.pool_bitmap.btmp_bytes_len = ubm_length;

    /*********    内核内存池和用户内存池位图   ***********
    *   位图是全局的数据, 长度不固定。
    *   全局或静态的数组需要在编译时知道其长度,
    *   而我们需要根据总内存大小算出需要多少字节
    *   所以改为指定一块内存来生成位图
    *   ************************************************/
    // 内核使用的最高地址是0xc009f000, 这是主线程的栈地址(内核的大小预计为70K左右)
    // 32M内存占用的位图是2k。内核内存池的位图先定在MEM_BITMAP_BASE(0xc009a000)处
    kernel_pool.pool_bitmap.bits = (void*)MEM_BITMAP_BASE;

    /* 用户内存池的位图紧跟在内核内存池位图之后 */
    user_pool.pool_bitmap.bits = (void*)(MEM_BITMAP_BASE + kbm_length);
    /******************** 输出内存池信息 **********************/
    put_str("      kernel_pool_bitmap_start:");put_int((int)kernel_pool.pool_bitmap.bits);
    put_str(" kernel_pool_phy_addr_start:");put_int(kernel_pool.phy_addr_start);
    put_str("\n");
    put_str("      user_pool_bitmap_start:");put_int((int)user_pool.pool_bitmap.bits);
    put_str(" user_pool_phy_addr_start:");put_int(user_pool.phy_addr_start);
    put_str("\n");

    /* 将位图置0 */
    bitmap_init(&kernel_pool.pool_bitmap);
    bitmap_init(&user_pool.pool_bitmap);

    lock_init(&kernel_pool.lock);
   	lock_init(&user_pool.lock);

    /* 下面初始化内核虚拟地址的位图, 按实际物理内存大小生成数组。*/
    kernel_vaddr.vaddr_bitmap.btmp_bytes_len = kbm_length;      // 用于维护内核堆的虚拟地址, 所以要和内核内存池大小一致

    /* 位图的数组指向一块未使用的内存, 目前定位在内核内存池和用户内存池之外*/
    kernel_vaddr.vaddr_bitmap.bits = (void*)(MEM_BITMAP_BASE + kbm_length + ubm_length);

    kernel_vaddr.vaddr_start = K_HEAP_START;
    bitmap_init(&kernel_vaddr.vaddr_bitmap);
    put_str("   mem_pool_init done\n");
}

/* 内存管理部分初始化入口 */
void mem_init() {
    put_str("mem_init start\n");
    uint32_t mem_bytes_total = (*(uint32_t*)(0xb00));
    mem_pool_init(mem_bytes_total);	  // 初始化内存池
    block_desc_init(k_block_descs);     // 初始化内核堆的内存块描述符
    put_str("mem_init done\n");
}