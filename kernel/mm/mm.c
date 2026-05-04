#include <os/mm.h>
#include <os/list.h>
#include <os/lock.h>
#include <os/kernel.h>
#include <os/task.h>
#include <assert.h>

#define KERN_PAGE_MAX_NUM MEM_SIZE
#define MAX_ALLOC_INFO_NUM 1024
#define SWAP_START_SEC 0x100000

// NOTE: A/C-core
static ptr_t kernMemCurr = FREEMEM_KERNEL;
static spin_lock_t mm_lock = {UNLOCKED};
static unsigned swap_next_sec = SWAP_START_SEC;

typedef struct alloc_info {
    list_node_t lnode;
    uintptr_t uva;
    uintptr_t pa;
    uintptr_t pgdir_id;
    unsigned on_disk_sec;
} alloc_info_t;

static alloc_info_t alloc_infos[MAX_ALLOC_INFO_NUM];
static int alloc_info_inited;
static int page_cnt;
static LIST_HEAD(free_list);
static LIST_HEAD(in_mem_list);
static LIST_HEAD(swap_out_list);

static inline alloc_info_t *lnode2info(list_node_t *lnode)
{
    return (alloc_info_t *)((char *)lnode -
        (uintptr_t)&(((alloc_info_t *)0)->lnode));
}

static void init_alloc_info_list(void)
{
    if (alloc_info_inited) {
        return;
    }

    for (int i = 0; i < MAX_ALLOC_INFO_NUM; i++) {
        alloc_infos[i].uva = 0;
        alloc_infos[i].pa = 0;
        alloc_infos[i].pgdir_id = 0;
        alloc_infos[i].on_disk_sec = 0;
        list_add(&alloc_infos[i].lnode, &free_list);
    }
    alloc_info_inited = 1;
}

ptr_t allocPage(int numPage)
{
    // align PAGE_SIZE
    spin_lock_acquire(&mm_lock);
    ptr_t ret = ROUND(kernMemCurr, PAGE_SIZE);
    kernMemCurr = ret + numPage * PAGE_SIZE;
    spin_lock_release(&mm_lock);
    return ret;
}

// NOTE: Only need for S-core to alloc 2MB large page
#ifdef S_CORE
static ptr_t largePageMemCurr = LARGE_PAGE_FREEMEM;
ptr_t allocLargePage(int numPage)
{
    // align LARGE_PAGE_SIZE
    spin_lock_acquire(&mm_lock);
    ptr_t ret = ROUND(largePageMemCurr, LARGE_PAGE_SIZE);
    largePageMemCurr = ret + numPage * LARGE_PAGE_SIZE;
    spin_lock_release(&mm_lock);
    return ret;
}
#endif

void freePage(ptr_t baseAddr)
{
    // TODO [P4-task1] (design you 'freePage' here if you need):
}

/* 动态分配出大小为 size 的内存 */
void *kmalloc(size_t size)
{
    // TODO [P4-task1] (design you 'kmalloc' here if you need):
    return NULL;
}


/* this is used for mapping kernel virtual address into user page table */
void share_pgtable(uintptr_t dest_pgdir, uintptr_t src_pgdir)
{
    // TODO [P4-task1] share_pgtable:
}

static void va2vpn(uintptr_t va, uint64_t *vpn2, uint64_t *vpn1, uint64_t *vpn0)
{
    va &= VA_MASK;
    *vpn2 = va >> (NORMAL_PAGE_SHIFT + PPN_BITS * 2);
    *vpn1 = (va >> (NORMAL_PAGE_SHIFT + PPN_BITS * 1)) & ((1 << PPN_BITS) - 1);
    *vpn0 = (va >> (NORMAL_PAGE_SHIFT + PPN_BITS * 0)) & ((1 << PPN_BITS) - 1);
}

static PTE *ensure_next_pgtable(PTE *entry, uint64_t flags)
{
    if (*entry == 0) {
        uintptr_t kva = allocPage(1);

        set_pfn(entry, kva2pa(kva) >> NORMAL_PAGE_SHIFT);
        set_attribute(entry, flags);
        clear_pgdir(kva);
    }

    return (PTE *)pa2kva(get_pa(*entry));
}

static void set_leaf_mapping(PTE *entry, uintptr_t pa, uint64_t flags)
{
    if (pa == 0) {
        *entry = 0;
        return;
    }

    set_pfn(entry, pa >> NORMAL_PAGE_SHIFT);
    set_attribute(entry, flags);
}

static void map_user_page(uintptr_t va, uintptr_t pa, uintptr_t pgdir)
{
    /* 把一个虚拟地址 va 映射到指定的物理地址 pa，必要时创建中间页表；如果 pa == 0，就把这个虚拟页的映射清掉 */
    uint64_t vpn2, vpn1, vpn0;
    va2vpn(va, &vpn2, &vpn1, &vpn0);

    PTE *pgd = (PTE *)pgdir;
    PTE *pmd = ensure_next_pgtable(&pgd[vpn2], _PAGE_PRESENT | _PAGE_USER);
    PTE *pte = ensure_next_pgtable(&pmd[vpn1], _PAGE_PRESENT | _PAGE_USER);

    set_leaf_mapping(&pte[vpn0], pa,
        _PAGE_PRESENT | _PAGE_READ | _PAGE_WRITE | _PAGE_EXEC |
        _PAGE_ACCESSED | _PAGE_DIRTY | _PAGE_USER);
}

static alloc_info_t *find_victim_page(void)
{
    for (list_node_t *lnode = in_mem_list.prev;
         lnode != &in_mem_list;
         lnode = lnode->prev) {
        alloc_info_t *page_info = lnode2info(lnode);
        if (page_info->pa != 0) {
            return page_info;
        }
    }

    return NULL;
}

static alloc_info_t *find_swapped_page(uintptr_t uva, uintptr_t pgdir_id)
{
    for (list_node_t *lnode = swap_out_list.next;
         lnode != &swap_out_list;
         lnode = lnode->next) {
        alloc_info_t *page_info = lnode2info(lnode);
        if (page_info->uva == uva && page_info->pgdir_id == pgdir_id) {
            return page_info;
        }
    }

    return NULL;
}

static void swap_out_page(alloc_info_t *victim_info)
{
    assert(victim_info != NULL);
    assert(victim_info->pa != 0);

    bios_sd_write((ptr_t)pa2kva(victim_info->pa),
                  PAGE_SIZE / SECTOR_SIZE,
                  swap_next_sec);
    victim_info->on_disk_sec = swap_next_sec;
    swap_next_sec += PAGE_SIZE / SECTOR_SIZE;

    map_user_page(victim_info->uva, 0, victim_info->pgdir_id);
    list_del(&victim_info->lnode);
    list_add(&victim_info->lnode, &swap_out_list);
    local_flush_tlb_all();
}

static ptr_t uva_allocPage(int numPage, uintptr_t uva, uintptr_t pgdir)
{
    assert(numPage == 1);
    init_alloc_info_list();

    uintptr_t pgdir_id = pgdir;

    // case1. 页面曾被换出
    alloc_info_t *page_info = find_swapped_page(uva, pgdir_id);
    if (page_info != NULL) {
        alloc_info_t *victim_info = find_victim_page();
        assert(victim_info != NULL);

        swap_out_page(victim_info);

        page_info->pa = victim_info->pa;
        victim_info->pa = 0;

        list_del(&page_info->lnode);
        list_add(&page_info->lnode, &in_mem_list);

        map_user_page(page_info->uva, page_info->pa, pgdir);
        bios_sd_read((ptr_t)pa2kva(page_info->pa),
                     PAGE_SIZE / SECTOR_SIZE,
                     page_info->on_disk_sec);
        page_info->on_disk_sec = 0;
        return pa2kva(page_info->pa);
    } 

    // case2. 页面没有被分配过
    assert(free_list.next != &free_list);
    list_node_t *new_node = free_list.next;
    alloc_info_t *new_page_info = lnode2info(new_node);
    list_del(new_node);
    new_page_info->uva = uva;
    new_page_info->pgdir_id = pgdir_id;
    new_page_info->on_disk_sec = 0;

    // 物理内存没满
    if (page_cnt < KERN_PAGE_MAX_NUM) {
        page_cnt++;
        new_page_info->pa = kva2pa(allocPage(1));
        list_add(new_node, &in_mem_list);
        return pa2kva(new_page_info->pa);
    }
    // 物理内存满了
    else {
        alloc_info_t *victim_info = find_victim_page();
        assert(victim_info != NULL);

        swap_out_page(victim_info);

        new_page_info->pa = victim_info->pa;
        victim_info->pa = 0;
        list_add(new_node, &in_mem_list);
        return pa2kva(new_page_info->pa);
    }
}

/* allocate physical page for `va`, mapping it into `pgdir`,
   return the kernel virtual address for the page
   */
/* 在某个虚拟地址第一次需要真正拥有一页新物理内存时使用，比如装载用户程序、建立用户栈。*/
uintptr_t alloc_page_helper(uintptr_t va, uintptr_t pgdir)
{
    // TODO [P4-task1] alloc_page_helper:
    uint64_t vpn2, vpn1, vpn0;
    va2vpn(va, &vpn2, &vpn1, &vpn0);

    PTE *pgd = (PTE *)pgdir;
    PTE *pmd = ensure_next_pgtable(&pgd[vpn2], _PAGE_PRESENT);
    PTE *pte = ensure_next_pgtable(&pmd[vpn1], _PAGE_PRESENT);

    if (pte[vpn0] == 0) {
        uintptr_t kva = uva_allocPage(1, ROUNDDOWN(va, NORMAL_PAGE_SIZE), pgdir);
        set_leaf_mapping(&pte[vpn0], kva2pa(kva),
            _PAGE_PRESENT | _PAGE_READ | _PAGE_WRITE | _PAGE_EXEC |
            _PAGE_ACCESSED | _PAGE_DIRTY | _PAGE_USER | _PAGE_GLOBAL);
    }

    return pa2kva(get_pa(pte[vpn0]));
}

uintptr_t shm_page_get(int key)
{
    // TODO [P4-task4] shm_page_get:
    return 0;
}

void shm_page_dt(uintptr_t addr)
{
    // TODO [P4-task4] shm_page_dt:
}
