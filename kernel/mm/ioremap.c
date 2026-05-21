#include <os/ioremap.h>
#include <os/mm.h>
#include <type.h>

// maybe you can map it to IO_ADDR_START ?
static uintptr_t io_base = IO_ADDR_START;

static void io_map_page(uintptr_t va, uintptr_t pa, uintptr_t pgdir)
{
    uint64_t vpn2, vpn1, vpn0;
    va2vpn(va, &vpn2, &vpn1, &vpn0);

    PTE *pgd = (PTE *)pgdir;
    PTE *pmd = ensure_next_pgtable(&pgd[vpn2], _PAGE_PRESENT);
    PTE *pte = ensure_next_pgtable(&pmd[vpn1], _PAGE_PRESENT);

    set_leaf_mapping(&pte[vpn0], pa,
        _PAGE_PRESENT | _PAGE_READ | _PAGE_WRITE |
        _PAGE_ACCESSED | _PAGE_DIRTY | _PAGE_GLOBAL);
}

void *ioremap(unsigned long phys_addr, unsigned long size)
{
    // TODO: [p5-task1] map one specific physical region to virtual address
    uintptr_t offset = phys_addr - ROUNDDOWN(phys_addr, PAGE_SIZE);
    uintptr_t start = io_base + offset;

    phys_addr = ROUNDDOWN(phys_addr, PAGE_SIZE);
    size = ROUND(size + offset, PAGE_SIZE);

    while (size > 0) {
        io_map_page(io_base, phys_addr, pa2kva(PGDIR_PA));
        io_base   += PAGE_SIZE;
        phys_addr += PAGE_SIZE;
        size      -= PAGE_SIZE;
    }
    local_flush_tlb_all();
    return (void *)start;
}

/* 
先用 void *io_base = ioremap(device_phys_addr, size); 
获得可访问的 MMIO 虚拟地址，用完后调用 iounmap(io_base); 取消这段映射。*/
void iounmap(void *io_addr)
{
    // TODO: [p5-task1] a very naive iounmap() is OK
    // maybe no one would call this function?
    io_map_page(ROUNDDOWN((uintptr_t)io_addr, PAGE_SIZE), 0, pa2kva(PGDIR_PA));
    local_flush_tlb_all();
}
