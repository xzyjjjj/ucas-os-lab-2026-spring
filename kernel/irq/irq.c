#include <os/irq.h>
#include <os/time.h>
#include <os/sched.h>
#include <os/string.h>
#include <os/kernel.h>
#include <os/smp.h>
#include <printk.h>
#include <assert.h>
#include <screen.h>
#include <csr.h>
#include <os/mm.h>
#include <os/sched.h>
#include <os/task.h>
#include <pgtable.h>

#define SCAUSE_IRQ_FLAG   (1UL << 63)

handler_t irq_table[IRQC_COUNT];
handler_t exc_table[EXCC_COUNT];

void interrupt_helper(regs_context_t *regs, uint64_t stval, uint64_t scause)
{
    // TODO: [p2-task3] & [p2-task4] interrupt handler.
    // call corresponding handler by the value of `scause`
    uint64_t scause_interrupt = scause & SCAUSE_IRQ_FLAG;
    uint64_t scause_exception_code = scause & ~SCAUSE_IRQ_FLAG;
    
    // RISC-V 里 scause 最高位 bit 63 = 1：这是中断；最高位 bit 63 = 0：这是异常
    if (scause_interrupt) {
        if (scause_exception_code < IRQC_COUNT && irq_table[scause_exception_code]) {
            irq_table[scause_exception_code](regs, stval, scause);
        } else {
            handle_other(regs, stval, scause);
        }
    } else {
        if (scause_exception_code < EXCC_COUNT && exc_table[scause_exception_code]) {
            exc_table[scause_exception_code](regs, stval, scause);
        } else {
            handle_other(regs, stval, scause);
        }
    }
}

void handle_irq_timer(regs_context_t *regs, uint64_t stval, uint64_t scause)
{
    // TODO: [p2-task4] clock interrupt handler.
    // The scheduler is responsible for programming the next timer interrupt.
    do_scheduler();
}

static void handle_irq_soft(regs_context_t *regs, uint64_t stval, uint64_t scause)
{
    (void)regs;
    (void)stval;
    (void)scause;

    /* Clear pending supervisor software interrupt (IPI). */
    uint64_t mask = SIE_SSIE;
    asm volatile("csrc sip, %0" :: "r"(mask));
}

void handle_irq_ext(regs_context_t *regs, uint64_t stval, uint64_t scause)
{
    // TODO: [p5-task4] external interrupt handler.
    // Note: plic_claim and plic_complete will be helpful ...
}

void init_exception()
{
    /* TODO: [p2-task3] initialize exc_table */
    /* NOTE: handle_syscall, handle_other, etc.*/

    exc_table[EXCC_INST_MISALIGNED ] = handle_other;
    exc_table[EXCC_INST_ACCESS     ] = handle_other;
    exc_table[EXCC_BREAKPOINT      ] = handle_other;
    exc_table[EXCC_LOAD_ACCESS     ] = handle_other;
    exc_table[EXCC_STORE_ACCESS    ] = handle_other;
    exc_table[EXCC_SYSCALL         ] = handle_syscall;
    exc_table[EXCC_INST_PAGE_FAULT ] = handle_page_fault;
    exc_table[EXCC_LOAD_PAGE_FAULT ] = handle_page_fault;
    exc_table[EXCC_STORE_PAGE_FAULT] = handle_page_fault;

    /* TODO: [p2-task4] initialize irq_table */
    /* NOTE: handle_int, handle_other, etc.*/
    irq_table[IRQC_U_SOFT]  = handle_other;
    irq_table[IRQC_S_SOFT]  = handle_irq_soft;
    irq_table[IRQC_M_SOFT]  = handle_other;
    irq_table[IRQC_U_TIMER] = handle_other;
    irq_table[IRQC_S_TIMER] = handle_irq_timer;
    irq_table[IRQC_M_TIMER] = handle_other;
    irq_table[IRQC_U_EXT]   = handle_other;
    irq_table[IRQC_S_EXT]   = handle_other;
    irq_table[IRQC_M_EXT]   = handle_other;

    /* TODO: [p2-task3] set up the entrypoint of exceptions */
    setup_exception(); // 调用汇编代码写 STVEC
}

void handle_other(regs_context_t *regs, uint64_t stval, uint64_t scause)
{
    char* reg_name[] = {
        "zero "," ra  "," sp  "," gp  "," tp  ",
        " t0  "," t1  "," t2  ","s0/fp"," s1  ",
        " a0  "," a1  "," a2  "," a3  "," a4  ",
        " a5  "," a6  "," a7  "," s2  "," s3  ",
        " s4  "," s5  "," s6  "," s7  "," s8  ",
        " s9  "," s10 "," s11 "," t3  "," t4  ",
        " t5  "," t6  "
    };
    for (int i = 0; i < 32; i += 3) {
        for (int j = 0; j < 3 && i + j < 32; ++j) {
            printk("%s : %016lx ",reg_name[i+j], regs->regs[i+j]);
        }
        printk("\n\r");
    }
    printk("sstatus: 0x%lx sbadaddr: 0x%lx scause: %lu\n\r",
           regs->sstatus, regs->sbadaddr, regs->scause);
    printk("sepc: 0x%lx\n\r", regs->sepc);
    printk("tval: 0x%lx cause: 0x%lx\n", stval, scause);
    assert(0);
}

void handle_page_fault(regs_context_t *regs, uint64_t stval, uint64_t scause) 
{
    /* guide book p22: 。触发缺页异常的地址会存储在 stval 寄存器中。*/
    uint64_t fault_va = stval;
    alloc_page_helper(fault_va, current_running->pgdir);
    local_flush_tlb_page(fault_va);
}