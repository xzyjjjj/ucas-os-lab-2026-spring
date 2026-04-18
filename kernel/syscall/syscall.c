#include <sys/syscall.h>
#include <printk.h>

long (*syscall[NUM_SYSCALLS])();

void handle_syscall(regs_context_t *regs, uint64_t interrupt, uint64_t cause)
{
    /* TODO: [p2-task3] handle syscall exception */
    /**
     * HINT: call syscall function like syscall[fn](arg0, arg1, arg2),
     * and pay attention to the return value and sepc
     */

    /*
    sysno = a7;
    arg0 = a0;
    arg1 = a1;
    arg2 = a2;
    arg3 = a3;
    arg4 = a4;
    a0 = syscall[sysno](arg0, arg1, arg2, arg3, arg4);
    */
    reg_t sysno = regs->regs[17];
    regs->sepc += 4;

    if (sysno >= NUM_SYSCALLS || syscall[sysno] == 0) {
        printk("[WARN] unknown syscall id: %ld\n", sysno);
        regs->regs[10] = (reg_t)-1;
        return;
    }

    regs->regs[10] = syscall[sysno](regs->regs[10], regs->regs[11], regs->regs[12], regs->regs[13], regs->regs[14]);
}
