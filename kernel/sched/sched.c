#include <os/list.h>
#include <os/lock.h>
#include <os/sched.h>
#include <os/time.h>
#include <os/mm.h>
#include <screen.h>
#include <printk.h>
#include <assert.h>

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

    // 如果没有就绪队列
    if(&ready_queue==ready_queue.prev){
       return ; 
    }

    pcb_t* ready_pcb = get_pcb_from_list(ready_queue.prev);
    ready_pcb->status = TASK_RUNNING;
    list_del(&ready_pcb->list);

    if(cur_pcb->pid != 0 && cur_pcb->status == TASK_RUNNING) {
        cur_pcb->status = TASK_READY;
        list_add(&cur_pcb->list, &ready_queue);
    }
    
    
    // TODO: [p2-task1] switch_to current_running
    current_running = ready_pcb;
    switch_to(cur_pcb, ready_pcb);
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
    (void)workload;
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
