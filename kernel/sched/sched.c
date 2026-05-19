#include <os/list.h>
#include <os/lock.h>
#include <os/sched.h>
#include <os/time.h>
#include <os/mm.h>
#include <os/loader.h>
#include <os/kernel.h>
#include <os/string.h>
#include <os/smp.h>
#include <screen.h>
#include <printk.h>
#include <assert.h>
#include <csr.h>

#define BASE_SLICE (TIMER_INTERVAL)
#define MIN_SLICE  (TIMER_INTERVAL)
#define MAX_SLICE  (TIMER_INTERVAL)
#define EXEC_ARG_MAX 32

pcb_t pcb[NUM_MAX_TASK];
const ptr_t pid0_stack = INIT_KERNEL_STACK + PAGE_SIZE;
const ptr_t slave_pid0_stack = INIT_SLAVE_KERNEL_STACK + PAGE_SIZE;
pcb_t pid0_pcb = {
    .pid = 0,
    .kernel_sp = (ptr_t)pid0_stack,
    .user_sp = (ptr_t)pid0_stack,
    .pgdir = (ptr_t)(PGDIR_PA + KVA_OFFSET),
    .affinity_mask = CPU_MASK(0),
    .running_core = 0
};

pcb_t slave_pid0_pcb = {
    .pid = 0,
    .kernel_sp = (ptr_t)slave_pid0_stack,
    .user_sp = (ptr_t)slave_pid0_stack,
    .pgdir = (ptr_t)(PGDIR_PA + KVA_OFFSET),
    .affinity_mask = CPU_MASK(1),
    .running_core = 1
};

LIST_HEAD(ready_queue);
LIST_HEAD(sleep_queue);

/* global process id */
pid_t process_id = 1;
static spin_lock_t sched_lock;

extern void ret_from_exception();

static void switch_pgdir(pcb_t *next)
{
    if (next != NULL && next->pgdir != 0) {
        set_satp(SATP_MODE_SV39, 0,
                 kva2pa(next->pgdir) >> NORMAL_PAGE_SHIFT);
        local_flush_tlb_all();
    }
}

static void init_pcb_stack(
    ptr_t kernel_stack, ptr_t user_stack, ptr_t entry_point,
    pcb_t *pcb, int argc, char *argv[])
{
    regs_context_t *pt_regs =
        (regs_context_t *)(kernel_stack - sizeof(regs_context_t));

    for (int i = 0; i < 32; i++) {
        pt_regs->regs[i] = 0;
    }

    pt_regs->sstatus = SR_SPIE | SR_SUM;
    pt_regs->sepc    = (reg_t)entry_point;
    pt_regs->regs[1] = (reg_t)entry_point;
    pt_regs->regs[2] = user_stack;
    pt_regs->regs[4] = (reg_t)pcb;
    pt_regs->regs[10] = (reg_t)argc;
    pt_regs->regs[11] = (reg_t)argv;

    switchto_context_t *pt_switchto =
        (switchto_context_t *)((ptr_t)pt_regs - sizeof(switchto_context_t));
    for (int i = 0; i < 14; i++) {
        pt_switchto->regs[i] = 0;
    }
    pcb->kernel_sp = (reg_t)pt_switchto;
    pt_switchto->regs[0] = (reg_t)ret_from_exception;
    pt_switchto->regs[1] = (reg_t)pcb->kernel_sp;
}

static void init_thread_stack(
    ptr_t kernel_stack, ptr_t user_stack, ptr_t entry_point,
    pcb_t *pcb, uintptr_t start_routine, uintptr_t arg)
{
    regs_context_t *pt_regs =
        (regs_context_t *)(kernel_stack - sizeof(regs_context_t));

    for (int i = 0; i < 32; i++) {
        pt_regs->regs[i] = 0;
    }

    pt_regs->sstatus = SR_SPIE | SR_SUM;
    pt_regs->sepc = (reg_t)entry_point;
    pt_regs->regs[2] = user_stack;
    pt_regs->regs[4] = (reg_t)pcb;
    pt_regs->regs[10] = (reg_t)start_routine;
    pt_regs->regs[11] = (reg_t)arg;

    switchto_context_t *pt_switchto =
        (switchto_context_t *)((ptr_t)pt_regs - sizeof(switchto_context_t));
    for (int i = 0; i < 14; i++) {
        pt_switchto->regs[i] = 0;
    }

    pcb->kernel_sp = (reg_t)pt_switchto;
    pt_switchto->regs[0] = (reg_t)ret_from_exception;
    pt_switchto->regs[1] = (reg_t)pcb->kernel_sp;
}

static pcb_t *find_pcb_by_pid(pid_t pid)
{
    if (pid <= 0) {
        return NULL;
    }
    for (int i = 0; i < NUM_MAX_TASK; i++) {
        if (pcb[i].pid == pid && pcb[i].status != TASK_EXITED) {
            return &pcb[i];
        }
    }
    return NULL;
}

static void release_user_vm(pcb_t *task)
{
    if (task == NULL || task->pid == 0) {
        return;
    }

    if (task->pgdir != 0) {
        free_process_pgdir(task->pgdir);
        task->pgdir = 0;
    }
}

static void release_kernel_stack(pcb_t *task)
{
    if (task == NULL || task->pid == 0 || task->kernel_stack_base == 0) {
        return;
    }

    freePage(task->kernel_stack_base);
    task->kernel_stack_base = 0;
    task->kernel_sp = 0;
}

static char **copy_exec_argv_to_user_stack(pcb_t *new_pcb, int *argc_io, char *argv[])
{
    if (argc_io == NULL || *argc_io <= 0 || argv == NULL) {
        return NULL;
    }

    int argc = *argc_io;
    if (argc > EXEC_ARG_MAX) {
        argc = EXEC_ARG_MAX;
    }

    ptr_t stack_floor = new_pcb->user_stack_base;
    ptr_t stack_top = new_pcb->user_sp;
    ptr_t stack_kva = alloc_page_helper(stack_floor, new_pcb->pgdir);
    ptr_t cursor = stack_floor;
    ptr_t arg_addr[EXEC_ARG_MAX];

    uint32_t table_bytes = (uint32_t)(argc + 1) * sizeof(char *);
    if (cursor + table_bytes >= stack_top) {
        return NULL;
    }

    char **child_argv = (char **)cursor;
    char **child_argv_kva = (char **)(stack_kva + (cursor - stack_floor));
    cursor += table_bytes;

    for (int i = argc - 1; i >= 0; i--) {
        if (argv[i] == NULL) {
            arg_addr[i] = 0;
            continue;
        }

        uint32_t len = (uint32_t)strlen(argv[i]) + 1;
        if (cursor + len >= stack_top) {
            return NULL;
        }

        memcpy((uint8_t *)(stack_kva + (cursor - stack_floor)),
               (const uint8_t *)argv[i], len);
        arg_addr[i] = cursor;
        cursor += len;
    }

    for (int i = 0; i < argc; i++) {
        child_argv_kva[i] = (char *)arg_addr[i];
    }
    child_argv_kva[argc] = NULL;

    *argc_io = argc;
    return child_argv;
}

static int normalize_exec_argc(int argc, char *argv[])
{
    if (argc > 0) {
        return argc;
    }
    if (argv == NULL) {
        return 0;
    }

    int fixed = 0;
    while (fixed < EXEC_ARG_MAX && argv[fixed] != NULL) {
        fixed++;
    }
    return fixed;
}

static void unblock_nolock(list_node_t *pcb_node)
{
    pcb_t* unblocked_pcb = get_pcb_from_list(pcb_node);
    list_del(&unblocked_pcb->list);
    unblocked_pcb->status = TASK_READY;
    unblocked_pcb->running_core = -1;
    list_add(&unblocked_pcb->list, &ready_queue);
}

static void block_nolock(list_node_t *pcb_node, list_head *queue)
{
    pcb_t* blocked_pcb = get_pcb_from_list(pcb_node);
    list_del(&blocked_pcb->list);
    blocked_pcb->status = TASK_BLOCKED;
    blocked_pcb->running_core = -1;
    list_add(&blocked_pcb->list, queue);
}

static void wake_waiters_nolock(pcb_t *target)
{
    while (target->wait_list.prev != &target->wait_list) {
        unblock_nolock(target->wait_list.prev);
    }
}

static void check_sleeping_nolock(void)
{
    list_node_t *p, *tmp;
    pcb_t *task;
    uint64_t cur_time = get_ticks();

    for (p = sleep_queue.next; p != &sleep_queue; p = tmp) {
        tmp = p->next;
        task = get_pcb_from_list(p);
        if (task->wakeup_time <= cur_time) {
            list_del(&task->list);
            task->status = TASK_READY;
            task->running_core = -1;
            list_add(&task->list, &ready_queue);
        }
    }
}

static const char *task_status_name(task_status_t status)
{
    switch (status) {
    case TASK_RUNNING:
        return "RUNNING";
    case TASK_READY:
        return "READY";
    case TASK_EXITED:
        return "EXITED";
    case TASK_BLOCKED:
    default:
        return "BLOCKED";
    }
}

static uint64_t clamp(int64_t x, uint64_t lo, uint64_t hi)
{
    if (x < (int64_t)lo) return lo;
    if (x > (int64_t)hi) return hi;
    return (uint64_t)x;
}

static uint64_t calc_time_slice(int workload, int64_t workload_total, int task_count)
{
    (void)workload;
    (void)workload_total;
    (void)task_count;
    return clamp((int64_t)BASE_SLICE, MIN_SLICE, MAX_SLICE);
}

static int is_sched_task_better(pcb_t *task, pcb_t *best)
{
    uint64_t lhs;
    uint64_t rhs;

    if (best == NULL) {
        return 1;
    }
    if (task->stage_id != best->stage_id) {
        return task->stage_id < best->stage_id;
    }
    
    // 比较
    // task->slice_cnt / (task->workload + 1)
    // best->slice_cnt / (best->workload + 1)
    lhs = task->slice_cnt * (uint64_t)(best->workload + 1);
    rhs = best->slice_cnt * (uint64_t)(task->workload + 1);
    if (lhs != rhs) {
        return lhs < rhs;
    }

    return task->pid < best->pid;
}

static uint64_t normalize_affinity_mask(uint64_t mask)
{
    return mask & CPU_MASK_ALL;
}

static int task_can_run_on_cpu(pcb_t *task, int cpu_id)
{
    return (task->affinity_mask & CPU_MASK(cpu_id)) != 0;
}

static pcb_t *pick_fly_task(pcb_t *cur_pcb, int cpu_id)
{
    pcb_t *best = NULL;

    if (cur_pcb->pid != 0 && cur_pcb->status == TASK_RUNNING
        && cur_pcb->use_workload_sched && task_can_run_on_cpu(cur_pcb, cpu_id)) {
        best = cur_pcb;
    }

    for (list_node_t *p = ready_queue.next; p != &ready_queue; p = p->next) {
        pcb_t *task = get_pcb_from_list(p);
        if (!task->use_workload_sched || !task_can_run_on_cpu(task, cpu_id)) {
            continue;
        }
        if (is_sched_task_better(task, best)) {
            best = task;
        }
    }

    return best;
}

static pcb_t *pick_ready_task(int cpu_id)
{
    for (list_node_t *p = ready_queue.prev; p != &ready_queue; p = p->prev) {
        pcb_t *task = get_pcb_from_list(p);
        if (task_can_run_on_cpu(task, cpu_id)) {
            return task;
        }
    }
    return NULL;
}

void do_scheduler(void)
{
    // 考虑用循环链表实现一个 FIFO，有一个哨兵始终指向循环链表表头
    // FI：每次都往表头后面加
    // FO：每次都从表头前面（实际上是队尾）取
    // TODO: [p2-task3] Check sleep queue to wake up PCBs
    spin_lock_acquire(&sched_lock);
    check_sleeping_nolock();
    /************************************************************/
    /* Do not touch this comment. Reserved for future projects. */
    /************************************************************/

    // TODO: [p2-task1] Modify the current_running pointer.
    pcb_t* cur_pcb = current_running;
    int cpu_id = get_current_cpu_id();

    pcb_t *next_pcb = pick_fly_task(cur_pcb, cpu_id);

    if (next_pcb != NULL) {
        next_pcb->slice_cnt += 1;
        if (next_pcb == cur_pcb) {
            cur_pcb->running_core = cpu_id;
            bios_set_timer(get_ticks() + calc_time_slice(cur_pcb->workload, 0, 0));
            spin_lock_release(&sched_lock);
            return;
        }

        next_pcb->status = TASK_RUNNING;
        next_pcb->running_core = cpu_id;
        list_del(&next_pcb->list);

        if(cur_pcb->pid != 0 && cur_pcb->status == TASK_RUNNING) {
            cur_pcb->status = TASK_READY;
            cur_pcb->running_core = -1;
            list_add(&cur_pcb->list, &ready_queue);
        }

        current_running = next_pcb;
        switch_pgdir(next_pcb);
        bios_set_timer(get_ticks() + calc_time_slice(next_pcb->workload, 0, 0));
        spin_lock_release(&sched_lock);
        switch_to(cur_pcb, next_pcb);
        screen_move_cursor(current_running->cursor_x, current_running->cursor_y);
        return;
    }

    next_pcb = pick_ready_task(cpu_id);

    if(next_pcb == NULL){
       if (cur_pcb->pid != 0 && cur_pcb->status == TASK_RUNNING
           && task_can_run_on_cpu(cur_pcb, cpu_id)) {
           cur_pcb->running_core = cpu_id;
           bios_set_timer(get_ticks() + BASE_SLICE);
           spin_lock_release(&sched_lock);
           return ;
       }
       if (cur_pcb->pid != 0) {
           pcb_t *idle_pcb = cpu_id == 0 ? &pid0_pcb : &slave_pid0_pcb;
           idle_pcb->status = TASK_RUNNING;
           idle_pcb->running_core = cpu_id;
           cur_pcb->running_core = -1;
           current_running = idle_pcb;
           switch_pgdir(idle_pcb);
           bios_set_timer(get_ticks() + BASE_SLICE);
           spin_lock_release(&sched_lock);
           switch_to(cur_pcb, idle_pcb);
           screen_move_cursor(current_running->cursor_x, current_running->cursor_y);
           return;
       }
       spin_lock_release(&sched_lock);
       return ;
    }

    next_pcb->status = TASK_RUNNING;
    next_pcb->running_core = cpu_id;
    list_del(&next_pcb->list);

    if(cur_pcb->pid != 0 && cur_pcb->status == TASK_RUNNING) {
        cur_pcb->status = TASK_READY;
        cur_pcb->running_core = -1;
        list_add(&cur_pcb->list, &ready_queue);
    }

    current_running = next_pcb;
    switch_pgdir(next_pcb);
    bios_set_timer(get_ticks() + BASE_SLICE);
    spin_lock_release(&sched_lock);
    switch_to(cur_pcb, next_pcb);
    screen_move_cursor(current_running->cursor_x, current_running->cursor_y);


}

void do_sleep(uint32_t sleep_time)
{
    // TODO: [p2-task3] sleep(seconds)
    // NOTE: you can assume: 1 second = 1 `timebase` ticks
    // 1. block the current_running
    // 2. set the wake up time for the blocked task
    // 3. reschedule because the current_running is blocked.
    pcb_t *cur_pcb = current_running;
    spin_lock_acquire(&sched_lock);
    list_del(&cur_pcb->list);
    cur_pcb->status = TASK_BLOCKED;
    list_add(&cur_pcb->list, &sleep_queue);

    // get_tick(): 当前 tick 的时间戳；time_base: 一秒对应多少 tick
    cur_pcb->wakeup_time = get_ticks() + sleep_time * time_base;
    spin_lock_release(&sched_lock);

    do_scheduler();
}

long do_set_sche_workload(int workload)
{
    if (current_running->use_workload_sched && workload > current_running->workload) {
        current_running->stage_id += 1;
        current_running->slice_cnt = 0;
    }
    current_running->workload = workload;
    return 0;
}

long do_taskset(pid_t pid, uint64_t mask)
{
    mask = normalize_affinity_mask(mask);
    if (mask == 0) {
        return -1;
    }

    spin_lock_acquire(&sched_lock);
    pcb_t *target = find_pcb_by_pid(pid);
    if (target == NULL) {
        spin_lock_release(&sched_lock);
        return -1;
    }
    target->affinity_mask = mask;
    spin_lock_release(&sched_lock);

    if (target == current_running
        && !task_can_run_on_cpu(target, get_current_cpu_id())) {
        do_scheduler();
    }

    return 0;
}

void do_block(list_node_t *pcb_node, list_head *queue)
{
    // TODO: [p2-task2] block the pcb task into the block queue
    do_block_nosched(pcb_node, queue);
    do_scheduler();
}

void do_block_nosched(list_node_t *pcb_node, list_head *queue)
{
    spin_lock_acquire(&sched_lock);
    block_nolock(pcb_node, queue);
    spin_lock_release(&sched_lock);
}

void do_unblock(list_node_t *pcb_node)
{
    // TODO: [p2-task2] unblock the `pcb` from the block queue
    spin_lock_acquire(&sched_lock);
    unblock_nolock(pcb_node);
    spin_lock_release(&sched_lock);
}

pid_t do_getpid()
{
    return current_running->pid;
}

#ifdef S_CORE
pid_t do_exec(int id, int argc, uint64_t arg0, uint64_t arg1, uint64_t arg2)
{
    (void)id;
    (void)argc;
    (void)arg0;
    (void)arg1;
    (void)arg2;
    return 0;
}
#else
pid_t do_exec(char *name, int argc, char *argv[])
{
    if (name == NULL || name[0] == '\0') {
        return 0;
    }

    spin_lock_acquire(&sched_lock);
    pcb_t *new_pcb = NULL;
    for (int i = 0; i < NUM_MAX_TASK; i++) {
        if (pcb[i].pid == 0 || pcb[i].status == TASK_EXITED) {
            new_pcb = &pcb[i];
            break;
        }
    }
    if (new_pcb == NULL) {
        spin_lock_release(&sched_lock);
        return 0;
    }
    release_kernel_stack(new_pcb);

    new_pcb->pgdir = allocPage(1);
    share_pgtable(new_pcb->pgdir, pa2kva(PGDIR_PA));
    uint64_t entry_addr = load_task_img(name, new_pcb->pgdir);
    if (entry_addr == 0) {
        freePage(new_pcb->pgdir);
        new_pcb->pgdir = 0;
        spin_lock_release(&sched_lock);
        return 0;
    }

    new_pcb->kernel_stack_base = allocPage(1);
    new_pcb->user_stack_base = USER_STACK_ADDR - PAGE_SIZE;
    alloc_page_helper(new_pcb->user_stack_base, new_pcb->pgdir);
    new_pcb->kernel_sp = new_pcb->kernel_stack_base + PAGE_SIZE;
    new_pcb->user_sp = USER_STACK_ADDR;
    new_pcb->pid = process_id++;
    new_pcb->status = TASK_READY;
    new_pcb->cursor_x = 0;
    new_pcb->cursor_y = 0;
    new_pcb->wakeup_time = 0;
    new_pcb->workload = 0;
    new_pcb->stage_id = 0;
    new_pcb->use_workload_sched = 0;
    new_pcb->slice_cnt = 0;
    new_pcb->affinity_mask = current_running->affinity_mask;
    new_pcb->running_core = -1;
    new_pcb->is_thread = 0;
    new_pcb->wait_list.prev = &new_pcb->wait_list;
    new_pcb->wait_list.next = &new_pcb->wait_list;

    int exec_argc = normalize_exec_argc(argc, argv);
    char **exec_argv = NULL;
    if (exec_argc > 0) {
        exec_argv = copy_exec_argv_to_user_stack(new_pcb, &exec_argc, argv);
        if (exec_argv == NULL) {
            release_user_vm(new_pcb); // 回收用户侧资源：用户页表、用户程序页、用户栈页
            release_kernel_stack(new_pcb); // 回收内核侧资源：kernel_stack_base
            new_pcb->status = TASK_EXITED;
            spin_lock_release(&sched_lock);
            return 0;
        }
    }

    init_pcb_stack(new_pcb->kernel_sp, new_pcb->user_sp, entry_addr, new_pcb, exec_argc, exec_argv);
    list_add(&new_pcb->list, &ready_queue);
    spin_lock_release(&sched_lock);

    return new_pcb->pid;
}
#endif

int do_pthread_create(uintptr_t entry, uintptr_t start_routine, uintptr_t arg)
{
    if (entry == 0 || start_routine == 0) {
        return -1;
    }

    spin_lock_acquire(&sched_lock);

    pcb_t *new_pcb = NULL;
    int pcb_idx = -1;
    for (int i = 0; i < NUM_MAX_TASK; i++) {
        if (pcb[i].pid == 0 || pcb[i].status == TASK_EXITED) {
            new_pcb = &pcb[i];
            pcb_idx = i;
            break;
        }
    }

    if (new_pcb == NULL) {
        spin_lock_release(&sched_lock);
        return -1;
    }

    release_kernel_stack(new_pcb);

    new_pcb->pid = process_id++;
    new_pcb->status = TASK_READY;
    new_pcb->pgdir = current_running->pgdir;
    new_pcb->kernel_stack_base = allocPage(1);
    new_pcb->kernel_sp = new_pcb->kernel_stack_base + PAGE_SIZE;

    uintptr_t user_stack_top = USER_STACK_ADDR - (pcb_idx + 1) * PAGE_SIZE;
    uintptr_t user_stack_base = user_stack_top - PAGE_SIZE;
    new_pcb->user_stack_base = user_stack_base;
    new_pcb->user_sp = user_stack_top;
    alloc_page_helper(user_stack_base, new_pcb->pgdir);

    new_pcb->cursor_x = current_running->cursor_x;
    new_pcb->cursor_y = current_running->cursor_y;
    new_pcb->wakeup_time = 0;
    new_pcb->workload = 0;
    new_pcb->stage_id = 0;
    new_pcb->use_workload_sched = 0;
    new_pcb->slice_cnt = 0;
    new_pcb->affinity_mask = current_running->affinity_mask;
    new_pcb->running_core = -1;
    new_pcb->is_thread = 1;
    new_pcb->wait_list.prev = &new_pcb->wait_list;
    new_pcb->wait_list.next = &new_pcb->wait_list;

    init_thread_stack(new_pcb->kernel_sp,
                      new_pcb->user_sp,
                      entry,
                      new_pcb,
                      start_routine,
                      arg);

    list_add(&new_pcb->list, &ready_queue);

    int tid = new_pcb->pid;
    spin_lock_release(&sched_lock);
    return tid;
}

int do_pthread_join(pid_t tid)
{
    return do_waitpid(tid);
}

void do_exit(void)
{
    pcb_t *cur = current_running;
    spin_lock_acquire(&sched_lock);
    cur->status = TASK_EXITED;
    cur->running_core = -1;
    wake_waiters_nolock(cur);
    switch_pgdir(get_current_cpu_id() == 0 ? &pid0_pcb : &slave_pid0_pcb);
    if (!cur->is_thread) {
        release_user_vm(cur);
    }
    /* Still running on cur's kernel stack; reclaim it when this PCB is reused. */
    spin_lock_release(&sched_lock);
    do_scheduler();
}

int do_kill(pid_t pid)
{
    int killed_current = 0;
    spin_lock_acquire(&sched_lock);
    pcb_t *target = find_pcb_by_pid(pid);
    if (target == NULL) {
        spin_lock_release(&sched_lock);
        return 0;
    }

    if (target == current_running) {
        killed_current = 1;
    } else if (target->list.prev != NULL && target->list.next != NULL) {
        list_del(&target->list);
    }
    target->status = TASK_EXITED;
    target->running_core = -1;
    wake_waiters_nolock(target);
    if (killed_current) {
        switch_pgdir(get_current_cpu_id() == 0 ? &pid0_pcb : &slave_pid0_pcb);
        if (!target->is_thread) {
            release_user_vm(target);
        }
        /* Still running on target's kernel stack; reclaim it when this PCB is reused. */
    } else {
        if (!target->is_thread) {
            release_user_vm(target);
        }
        release_kernel_stack(target);
    }
    spin_lock_release(&sched_lock);

    if (killed_current) {
        do_scheduler();
    }
    return 1;
}

int do_waitpid(pid_t pid)
{
    spin_lock_acquire(&sched_lock);
    pcb_t *target = find_pcb_by_pid(pid);
    if (target == NULL) {
        spin_lock_release(&sched_lock);
        return 0;
    }
    if (target->status == TASK_EXITED) {
        spin_lock_release(&sched_lock);
        return pid;
    }

    block_nolock(&current_running->list, &target->wait_list);
    spin_lock_release(&sched_lock);
    do_scheduler();
    return pid;
}

void do_process_show()
{
    spin_lock_acquire(&sched_lock);
    printk("[Process Table]:\n");
    for (int i = 0; i < NUM_MAX_TASK; i++) {
        if (pcb[i].pid == 0) {
            continue;
        }
        printk("[%d] PID : %d  STATUS : %s  mask: 0x%lx",
               i, pcb[i].pid, task_status_name(pcb[i].status), pcb[i].affinity_mask);
        if (pcb[i].status == TASK_RUNNING && pcb[i].running_core >= 0) {
            printk(" Running on core %d", pcb[i].running_core);
        }
        printk("\n");
    }
    spin_lock_release(&sched_lock);
}
