#include <os/mm.h>
#include <os/lock.h>

static ptr_t kernMemCurr = FREEMEM_KERNEL;
static ptr_t userMemCurr = FREEMEM_USER;
static spin_lock_t mm_lock = {UNLOCKED};

ptr_t allocKernelPage(int numPage)
{
    // align PAGE_SIZE
    spin_lock_acquire(&mm_lock);
    ptr_t ret = ROUND(kernMemCurr, PAGE_SIZE);
    kernMemCurr = ret + numPage * PAGE_SIZE;
    spin_lock_release(&mm_lock);
    return ret;
}

ptr_t allocUserPage(int numPage)
{
    // align PAGE_SIZE
    spin_lock_acquire(&mm_lock);
    ptr_t ret = ROUND(userMemCurr, PAGE_SIZE);
    userMemCurr = ret + numPage * PAGE_SIZE;
    spin_lock_release(&mm_lock);
    return ret;
}
