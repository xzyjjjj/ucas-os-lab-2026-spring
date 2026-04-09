#include <os/list.h>
#include <os/lock.h>
#include <os/sched.h>
#include <os/time.h>
#include <os/mm.h>
#include <os/kernel.h>
#include <screen.h>
#include <printk.h>
#include <assert.h>

#define BASE_SLICE (TIMER_INTERVAL)
#define MIN_SLICE  (TIMER_INTERVAL)
#define MAX_SLICE  (TIMER_INTERVAL)


pcb_t pcb[NUM_MAX_TASK];
const ptr_t pid0_stack = INIT_KERNEL_STACK + PAGE_SIZE;
pcb_t pid0_pcb = {
    .pid = 0,
    .kernel_sp = (ptr_t)pid0_stack,
    .user_sp = (ptr_t)pid0_stack
};

LIST_HEAD(ready_queue);
LIST_HEAD(sleep_queue);

/* global process id */
pid_t process_id = 1;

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

static pcb_t *pick_fly_task(pcb_t *cur_pcb)
{
    pcb_t *best = NULL;

    if (cur_pcb->pid != 0 && cur_pcb->status == TASK_RUNNING && cur_pcb->use_workload_sched) {
        best = cur_pcb;
    }

    for (list_node_t *p = ready_queue.next; p != &ready_queue; p = p->next) {
        pcb_t *task = get_pcb_from_list(p);
        if (!task->use_workload_sched) {
            continue;
        }
        if (is_sched_task_better(task, best)) {
            best = task;
        }
    }

    return best;
}

void do_scheduler(void)
{
    // 考虑用循环链表实现一个 FIFO，有一个哨兵始终指向循环链表表头
    // FI：每次都往表头后面加
    // FO：每次都从表头前面（实际上是队尾）取
    // TODO: [p2-task3] Check sleep queue to wake up PCBs
    check_sleeping();
    /************************************************************/
    /* Do not touch this comment. Reserved for future projects. */
    /************************************************************/

    // TODO: [p2-task1] Modify the current_running pointer.
    pcb_t* cur_pcb = current_running;    

    pcb_t *next_pcb = pick_fly_task(cur_pcb);

    if (next_pcb != NULL) {
        next_pcb->slice_cnt += 1;
        if (next_pcb == cur_pcb) {
            bios_set_timer(get_ticks() + calc_time_slice(cur_pcb->workload, 0, 0));
            return;
        }

        next_pcb->status = TASK_RUNNING;
        list_del(&next_pcb->list);

        if(cur_pcb->pid != 0 && cur_pcb->status == TASK_RUNNING) {
            cur_pcb->status = TASK_READY;
            list_add(&cur_pcb->list, &ready_queue);
        }

        current_running = next_pcb;
        bios_set_timer(get_ticks() + calc_time_slice(next_pcb->workload, 0, 0));
        switch_to(cur_pcb, next_pcb);
        screen_move_cursor(current_running->cursor_x, current_running->cursor_y);
        return;
    }

    if(&ready_queue==ready_queue.prev){
       if (cur_pcb->pid != 0 && cur_pcb->status == TASK_RUNNING) {
           bios_set_timer(get_ticks() + BASE_SLICE);
       }
       return ;
    }

    next_pcb = get_pcb_from_list(ready_queue.prev);
    next_pcb->status = TASK_RUNNING;
    list_del(&next_pcb->list);

    if(cur_pcb->pid != 0 && cur_pcb->status == TASK_RUNNING) {
        cur_pcb->status = TASK_READY;
        list_add(&cur_pcb->list, &ready_queue);
    }

    current_running = next_pcb;
    bios_set_timer(get_ticks() + BASE_SLICE);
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
    list_del(&cur_pcb->list);
    cur_pcb->status = TASK_BLOCKED;
    list_add(&cur_pcb->list, &sleep_queue);

    // get_tick(): 当前 tick 的时间戳；time_base: 一秒对应多少 tick
    cur_pcb->wakeup_time = get_ticks() + sleep_time * time_base;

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

void do_block(list_node_t *pcb_node, list_head *queue)
{
    // TODO: [p2-task2] block the pcb task into the block queue
    pcb_t* blocked_pcb = get_pcb_from_list(pcb_node);
    list_del(&blocked_pcb->list);
    blocked_pcb->status = TASK_BLOCKED;
    list_add(&blocked_pcb->list, queue);
    do_scheduler();
}

void do_unblock(list_node_t *pcb_node)
{
    // TODO: [p2-task2] unblock the `pcb` from the block queue
    pcb_t* unblocked_pcb = get_pcb_from_list(pcb_node);
    list_del(&unblocked_pcb->list);
    unblocked_pcb->status = TASK_READY;
    list_add(&unblocked_pcb->list, &ready_queue);
}
