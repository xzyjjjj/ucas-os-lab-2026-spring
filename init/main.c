#include <common.h>
#include <asm.h>
#include <asm/unistd.h>
#include <os/loader.h>
#include <os/irq.h>
#include <os/sched.h>
#include <os/lock.h>
#include <os/smp.h>
#include <os/kernel.h>
#include <os/task.h>
#include <os/string.h>
#include <os/mm.h>
#include <os/net.h>
#include <os/time.h>
#include <os/ioremap.h>
#include <sys/syscall.h>
#include <screen.h>
#include <e1000.h>
#include <printk.h>
#include <assert.h>
#include <type.h>
#include <csr.h>


#define VERSION_BUF 50
#define BOOTBLOCK_BASE 0x50200000UL                      // bootblock load base in memory
#define APP_INFO_OFF_MEM_LOC  (BOOTBLOCK_BASE + SECTOR_SIZE - 14)  // app-info offset field
#define APP_INFO_SIZE_MEM_LOC (BOOTBLOCK_BASE + SECTOR_SIZE - 10)  // app-info size field
#define APP_INFO_NUM_MEM_LOC  (BOOTBLOCK_BASE + SECTOR_SIZE - 6)   // task count field
#define APP_INFO_TMP_SECTORS 4                           // temp buffer size for app-info read

int version = 2; // version must between 0 and 9
char buf[VERSION_BUF];
typedef void (*task_entry_t)(void);

extern void ret_from_exception();

static void kernel_brake(void)
{
    while (1) {
        asm volatile("wfi");
    }
}


// Task info array
task_info_t tasks[TASK_MAXNUM];


static int __attribute__((unused)) read_task_id(void)
{
    int ch;

    while (1)
    {
        ch = bios_getchar();
        if (ch >= '0' && ch <= '9')
        {
            bios_putchar(ch);
            bios_putstr("\n\r");
            return ch - '0';
        }
    }
}

static void __attribute__((unused)) read_task_name(char *taskname, int max_len)
{
    int ch;
    int idx = 0;

    while (1) {
        ch = port_read_ch();
        while (ch == -1) {
            ch = port_read_ch();
        }

        if (ch == '\n' || ch == '\r') {
            bios_putstr("\n\r");
            break;
        }

        if (idx < max_len - 1) {
            taskname[idx++] = (char)ch;
            bios_putchar(ch);
        }
    }
    taskname[idx] = '\0';
}

static int bss_check(void)
{
    for (int i = 0; i < VERSION_BUF; ++i)
    {
        if (buf[i] != 0)
        {
            return 0;
        }
    }
    return 1;
}


static void init_jmptab(void)
{
    volatile long (*(*jmptab))() = (volatile long (*(*))())KERNEL_JMPTAB_BASE;

    jmptab[CONSOLE_PUTSTR]  = (long (*)())port_write;
    jmptab[CONSOLE_PUTCHAR] = (long (*)())port_write_ch;
    jmptab[CONSOLE_GETCHAR] = (long (*)())port_read_ch;
    jmptab[SD_READ]         = (long (*)())sd_read;
    jmptab[SD_WRITE]        = (long (*)())sd_write;
    jmptab[QEMU_LOGGING]    = (long (*)())qemu_logging;
    jmptab[SET_TIMER]       = (long (*)())set_timer;
    jmptab[READ_FDT]        = (long (*)())read_fdt;
    jmptab[MOVE_CURSOR]     = (long (*)())screen_move_cursor;
    jmptab[PRINT]           = (long (*)())printk;
    jmptab[YIELD]           = (long (*)())do_scheduler;
    jmptab[MUTEX_INIT]      = (long (*)())do_mutex_lock_init;
    jmptab[MUTEX_ACQ]       = (long (*)())do_mutex_lock_acquire;
    jmptab[MUTEX_RELEASE]   = (long (*)())do_mutex_lock_release;

    // TODO: [p2-task1] (S-core) initialize system call table.

}

static void init_task_info(void)
{
    // TODO: [p1-task4] Init 'tasks' array via reading app-info sector
    // NOTE: You need to get some related arguments from bootblock first
    static uint8_t app_info_buf[SECTOR_SIZE * APP_INFO_TMP_SECTORS];
    uint32_t app_info_off;
    uint32_t app_info_size;
    uint16_t tasknum;
    uint32_t sector_id;
    uint32_t in_sector_off;
    uint32_t read_bytes;
    uint32_t read_sectors;

    memset(tasks, 0, sizeof(tasks)); // 清空 tasks

    app_info_off = *(volatile uint32_t *)APP_INFO_OFF_MEM_LOC;
    app_info_size = *(volatile uint32_t *)APP_INFO_SIZE_MEM_LOC;
    tasknum = *(volatile uint16_t *)APP_INFO_NUM_MEM_LOC;

    if (tasknum == 0 || tasknum > TASK_MAXNUM) {
        return;
    }
    if (app_info_size != (uint32_t)(tasknum * sizeof(task_info_t))) {
        return;
    }

    sector_id = app_info_off / SECTOR_SIZE;
    in_sector_off = app_info_off % SECTOR_SIZE;
    read_bytes = in_sector_off + app_info_size;
    read_sectors = NBYTES2SEC(read_bytes);

    if (read_sectors > APP_INFO_TMP_SECTORS) {
        return;
    }
    if (bios_sd_read((ptr_t)app_info_buf, read_sectors, sector_id) != 0) {
        return;
    }

    memcpy((uint8_t *)tasks, app_info_buf + in_sector_off, app_info_size);
}

/************************************************************/
static void init_pcb_stack(
    ptr_t kernel_stack, ptr_t user_stack, ptr_t entry_point,
    pcb_t *pcb)
{
     /* TODO: [p2-task3] initialization of registers on kernel stack
      * HINT: sp, ra, sepc, sstatus
      * NOTE: To run the task in user mode, you should set corresponding bits
      *     of sstatus(SPP, SPIE, etc.).
      */

     /* “switch_to -> ret_from_exception -> RESTORE_CONTEXT -> sret” */

    regs_context_t *pt_regs =
        (regs_context_t *)(kernel_stack - sizeof(regs_context_t));

    for (int i = 0; i < 32; i++) {
        pt_regs->regs[i] = 0;
    }
    
    pt_regs->sstatus = SR_SPIE | SR_SUM;
    pt_regs->sepc    = (reg_t)entry_point; // pc
    pt_regs->regs[1] = (reg_t)entry_point; // ra
    pt_regs->regs[2] = user_stack;         // sp
    pt_regs->regs[4] = (reg_t)pcb;         // tp
    /* TODO: [p2-task1] set sp to simulate just returning from switch_to
     * NOTE: you should prepare a stack, and push some values to
     * simulate a callee-saved context.
     */
    switchto_context_t *pt_switchto =
        (switchto_context_t *)((ptr_t)pt_regs - sizeof(switchto_context_t));

    for(int i = 0; i < 14; i++) {
        pt_switchto->regs[i] = 0;
    }
    pcb->kernel_sp = (reg_t)pt_switchto;
    pt_switchto->regs[0] = (reg_t)ret_from_exception;
    // pt_switchto->regs[0] = (reg_t)entry_point;
    // pt_switchto->regs[1] = (reg_t)user_stack;
    pt_switchto->regs[1] = (reg_t) pcb->kernel_sp;

}

static void init_pcb(void)
{
    /* TODO: [p2-task1] load needed tasks and init their corresponding PCB */
    ready_queue.next = ready_queue.prev = &ready_queue;
    sleep_queue.next = sleep_queue.prev = &sleep_queue;

    for(int i = 0; i < TASK_MAXNUM; i++) {
        if (tasks[i].taskname[0] == '\0') {
            continue;
        }
        if (strcmp(tasks[i].taskname, "shell") != 0) {
            continue;
        }

        pcb[i].kernel_stack_base = allocPage(1);
        pcb[i].kernel_sp   = pcb[i].kernel_stack_base + PAGE_SIZE;
        pcb[i].pgdir = allocPage(1);
        share_pgtable(pcb[i].pgdir, pa2kva(PGDIR_PA));
        pcb[i].user_stack_base = USER_STACK_ADDR - PAGE_SIZE;
        alloc_page_helper(pcb[i].user_stack_base, pcb[i].pgdir);
        pcb[i].user_sp = USER_STACK_ADDR;
        pcb[i].pid         = process_id++;
        pcb[i].status      = TASK_READY;
        pcb[i].cursor_x    = 0;
        pcb[i].cursor_y    = 0;
        pcb[i].wakeup_time = 0;
        pcb[i].workload    = 0;
        pcb[i].stage_id    = 0;
        pcb[i].use_workload_sched = strncmp(tasks[i].taskname, "fly", 3) == 0;
        pcb[i].slice_cnt   = 0;
        pcb[i].affinity_mask = CPU_MASK_ALL;
        pcb[i].running_core = -1;
        
        uint64_t entry_addr = load_task_img(tasks[i].taskname, pcb[i].pgdir);
        init_pcb_stack(pcb[i].kernel_sp,pcb[i].user_sp,entry_addr,pcb+i);
        list_add(&(pcb[i].list), &ready_queue);
    }

    /* TODO: [p2-task1] remember to initialize 'current_running' */
    current_running = &pid0_pcb;
    current_running->status = TASK_RUNNING;
    current_running->running_core = 0;
}

static void init_syscall(void)
{
    // TODO: [p2-task3] initialize system call table.
    syscall[SYSCALL_EXEC]              = (long (*)())do_exec;
    syscall[SYSCALL_EXIT]              = (long (*)())do_exit;
    syscall[SYSCALL_SLEEP]             = (long (*)())do_sleep;
    syscall[SYSCALL_KILL]              = (long (*)())do_kill;
    syscall[SYSCALL_WAITPID]           = (long (*)())do_waitpid;
    syscall[SYSCALL_PS]                = (long (*)())do_process_show;
    syscall[SYSCALL_GETPID]            = (long (*)())do_getpid;
    syscall[SYSCALL_YIELD]             = (long (*)())do_scheduler;
    syscall[SYSCALL_WRITE]             = (long (*)())screen_write;
    syscall[SYSCALL_READCH]            = (long (*)())port_read_ch;
    syscall[SYSCALL_CURSOR]            = (long (*)())screen_move_cursor;
    syscall[SYSCALL_REFLUSH]           = (long (*)())screen_reflush;
    syscall[SYSCALL_CLEAR]             = (long (*)())screen_clear;
    syscall[SYSCALL_GET_TIMEBASE]      = (long (*)())get_time_base;
    syscall[SYSCALL_GET_TICK]          = (long (*)())get_ticks;
    syscall[SYSCALL_LOCK_INIT]         = (long (*)())do_mutex_lock_init;
    syscall[SYSCALL_LOCK_ACQ]          = (long (*)())do_mutex_lock_acquire;
    syscall[SYSCALL_LOCK_RELEASE]      = (long (*)())do_mutex_lock_release;
    syscall[SYSCALL_BARR_INIT]         = (long (*)())do_barrier_init;
    syscall[SYSCALL_BARR_WAIT]         = (long (*)())do_barrier_wait;
    syscall[SYSCALL_BARR_DESTROY]      = (long (*)())do_barrier_destroy;
    syscall[SYSCALL_COND_INIT]         = (long (*)())do_condition_init;
    syscall[SYSCALL_COND_WAIT]         = (long (*)())do_condition_wait;
    syscall[SYSCALL_COND_SIGNAL]       = (long (*)())do_condition_signal;
    syscall[SYSCALL_COND_BROADCAST]    = (long (*)())do_condition_broadcast;
    syscall[SYSCALL_COND_DESTROY]      = (long (*)())do_condition_destroy;
    syscall[SYSCALL_MBOX_OPEN]         = (long (*)())do_mbox_open;
    syscall[SYSCALL_MBOX_CLOSE]        = (long (*)())do_mbox_close;
    syscall[SYSCALL_MBOX_SEND]         = (long (*)())do_mbox_send;
    syscall[SYSCALL_MBOX_RECV]         = (long (*)())do_mbox_recv;
    syscall[SYSCALL_SET_SCHE_WORKLOAD] = (long (*)())do_set_sche_workload;  
    syscall[SYSCALL_TASKSET]           = (long (*)())do_taskset;
    syscall[SYSCALL_THREAD_CREATE]     = (long (*)())do_pthread_create;
    syscall[SYSCALL_THREAD_JOIN]       = (long (*)())do_pthread_join;
    syscall[SYSCALL_NET_SEND]          = (long (*)())do_net_send;
    syscall[SYSCALL_NET_RECV]          = (long (*)())do_net_recv;
}
/************************************************************/

int main(void)
{
    int cpu_id = get_current_cpu_id();

    if (cpu_id == 0) {
    smp_init();
    lock_kernel();

    // Init jump table provided by kernel and bios(ΦωΦ)
    init_jmptab();

    // Init task information (〃'▽'〃)
    init_task_info();

        // Output 'Hello OS!', bss check result and OS version
    char output_str[] = "bss check: _ version: _\n\r";
    char output_val[2] = {0};
    int i, output_val_pos = 0;
    int check = bss_check();

    output_val[0] = check ? 't' : 'f';
    output_val[1] = version + '0';
    for (i = 0; i < sizeof(output_str); ++i)
    {
        buf[i] = output_str[i];
        if (buf[i] == '_')
        {
            buf[i] = output_val[output_val_pos++];
        }
    }

    bios_putstr("Hello OS!\n\r");
    bios_putstr(buf);

    current_running = &pid0_pcb;
    current_running->status = TASK_RUNNING;
    current_running->running_core = cpu_id;

    init_screen();
    printk("> [INIT] CPU #%u has entered kernel with VM!\n",
        (unsigned int)get_current_cpu_id());

    // Read Flatten Device Tree (｡•ᴗ-)_
    time_base = bios_read_fdt(TIMEBASE);
    uintptr_t e1000_addr = bios_read_fdt(ETHERNET_ADDR);
    uint64_t plic_addr = bios_read_fdt(PLIC_ADDR);
    uint32_t nr_irqs = (uint32_t)bios_read_fdt(NR_IRQS);
    printk("> [INIT] e1000: %lx, plic_addr: %lx, nr_irqs: %lx.\n", e1000_addr, plic_addr, nr_irqs);

    // IOremap
    plic_addr = (uintptr_t)ioremap((uint64_t)plic_addr, 0x4000 * NORMAL_PAGE_SIZE);
#if ENABLE_E1000
    if (e1000_addr != 0) {
        e1000 = (volatile uint8_t *)ioremap(e1000_addr, 8 * NORMAL_PAGE_SIZE);
    }
#endif
    printk("> [INIT] IOremap initialization succeeded.\n");

    // Init Process Control Blocks |•'-'•) ✧
    init_pcb();
    printk("> [INIT] PCB initialization succeeded.\n");

    // Init lock mechanism o(´^｀)o
    init_locks();
    printk("> [INIT] Lock mechanism initialization succeeded.\n");

    // Init interrupt (^_^)
    init_exception();
    printk("> [INIT] Interrupt processing initialization succeeded.\n");

    // TODO: [p5-task4] Init plic
    // plic_init(plic_addr, nr_irqs);
    // printk("> [INIT] PLIC initialized successfully. addr = 0x%lx, nr_irqs=0x%x\n", plic_addr, nr_irqs);

    // Init network device
#if ENABLE_E1000
    if (e1000_addr != 0) {
        e1000_init();
        printk("> [INIT] E1000 device initialized successfully.\n");
    }
#endif

    // Init system call table (0_0)
    init_syscall();
    printk("> [INIT] System call initialized successfully.\n");

    // Init screen (QAQ)
    init_screen();
    printk("> [INIT] SCREEN initialization succeeded.\n");

    /*
     * Just start kernel with VM and print this string
     * in the first part of task 1 of project 4.
     * NOTE: if you use SMP, then every CPU core should call
     *  `kernel_brake()` to stop executing!
     */
    printk("> [INIT] CPU #%u has entered kernel with VM!\n",
        (unsigned int)get_current_cpu_id());

    // TODO: [p2-task4] Setup timer interrupt and enable all interrupt globally
    // NOTE: The function of sstatus.sie is different from sie's
    unlock_kernel();
    wakeup_other_hart();
    }
    else {
        lock_kernel();   // 内层有一个 spin lock acquires
        current_running = &slave_pid0_pcb;
        current_running->status = TASK_RUNNING;
        current_running->running_core = cpu_id;
        setup_exception();
        printk("> [INIT] CPU #%u has entered kernel with VM!\n",
            (unsigned int)get_current_cpu_id());
        unlock_kernel();
        kernel_brake();
    }
    
    bios_set_timer(get_ticks()+TIMER_INTERVAL);
    enable_preempt();
    if(cpu_id == 0)
        printk("> [INIT] CPU 0 initialization succeeded.\n");
    else 
        printk("> [INIT] CPU 1 initialization succeeded.\n");
    if (cpu_id != 0) {
        unlock_kernel();  
    }

    if (cpu_id == 0) {
        do_scheduler();
    }

    // Infinite while loop, where CPU stays in a low-power state (QAQQQQQQQQQQQ)
    while (1)
    {
        // char taskname[32] = {0};
        // uint64_t entry_addr;

        // bios_putstr("Input task name: ");
        // read_task_name(taskname, (int)sizeof(taskname));
        // if (taskname[0] == '\0') {
        //     continue;
        // }

        // entry_addr = load_task_img(taskname);
        // if (entry_addr == 0) {
        //     bios_putstr("Load task failed.\n\r");
        //     continue;
        // }

        // bios_putstr("Task loaded, start running...\n\r");
        // ((task_entry_t)entry_addr)();
        // bios_putstr("Task finished.\n\r");

        // If you do non-preemptive scheduling, it's used to surrender control
        
        // do_scheduler();

        // If you do preemptive scheduling, they're used to enable CSR_SIE and wfi
        enable_preempt();
        asm volatile("wfi");

    }

    return 0;
}
