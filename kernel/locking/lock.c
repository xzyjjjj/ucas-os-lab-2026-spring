#include <os/lock.h>
#include <os/sched.h>
#include <os/list.h>
#include <atomic.h>
#include <os/string.h>

barrier_t     barriers[BARRIER_NUM];
condition_t   conditions[CONDITION_NUM];
mailbox_t     mailboxs[MBOX_NUM];
mutex_lock_t  mlocks[LOCK_NUM];
// typedef struct spin_lock
// {
//     volatile lock_status_t status;
// } spin_lock_t;
// typedef struct mutex_lock
// {
//     spin_lock_t lock;
//     list_head block_queue;
//     int key;
// } mutex_lock_t;

void init_locks(void)
{
    /* TODO: [p2-task2] initialize mlocks */
    for (int i = 0; i < LOCK_NUM; i++) {
        mlocks[i].key          = -1;
        mlocks[i].block_queue.prev = &(mlocks[i].block_queue);
        mlocks[i].block_queue.next = &(mlocks[i].block_queue);
        mlocks[i].lock.status = UNLOCKED;
    }

    init_barriers();
    init_conditions();
    init_mbox();
}

void spin_lock_init(spin_lock_t *lock)
{
    /* TODO: [p2-task2] initialize spin lock */
    lock->status = UNLOCKED;
}

int spin_lock_try_acquire(spin_lock_t *lock)
{
    /* TODO: [p2-task2] try to acquire spin lock */
    return atomic_swap(LOCKED, (ptr_t)&lock->status) == UNLOCKED;
}

void spin_lock_acquire(spin_lock_t *lock)
{
    /* TODO: [p2-task2] acquire spin lock */
    while (!spin_lock_try_acquire(lock)) {
        ;
    }
}

void spin_lock_release(spin_lock_t *lock)
{
    /* TODO: [p2-task2] release spin lock */
    atomic_swap(UNLOCKED, (ptr_t)&lock->status);
}

int do_mutex_lock_init(int key)
{
    /* TODO: [p2-task2] initialize mutex lock */
    for (int i = 0; i < LOCK_NUM; i++) {
        if (mlocks[i].key == key) {
            return i;
        }
    }
    for (int i = 0; i < LOCK_NUM; i++) {
        if (mlocks[i].key == -1) {
            mlocks[i].key = key;
            return i;
        }
    }
    return -1;
}

void do_mutex_lock_acquire(int mlock_idx)
{
    /* TODO: [p2-task2] acquire mutex lock */
    mutex_lock_t* my_lock = &(mlocks[mlock_idx]);
    while (my_lock->lock.status == LOCKED) {
        do_block(&current_running->list, &my_lock->block_queue);
    }
    my_lock->lock.status = LOCKED;
    do_scheduler();
}

void do_mutex_lock_release(int mlock_idx)
{
    /* TODO: [p2-task2] release mutex lock */
    mutex_lock_t* my_lock = &(mlocks[mlock_idx]);
    if (my_lock->block_queue.prev != &my_lock->block_queue) {
        do_unblock(my_lock->block_queue.prev);
    }
    my_lock->lock.status = UNLOCKED;
    do_scheduler();
}

static void do_self_mutex_lock_init(int *lock_idx, int key)
{
    *lock_idx = do_mutex_lock_init(key);
}

/* ====================== barriers  =================================*/

void init_barriers(void) {
    for (int i = 0; i < BARRIER_NUM; i++) {
        barriers[i].key   = -1;
        barriers[i].goal  = 0;
        barriers[i].count = 0;
        do_self_mutex_lock_init(&(barriers[i].lock), 0x40000000 + i);
        barriers[i].wait_queue.prev  = &(barriers[i].wait_queue);
        barriers[i].wait_queue.next  = &(barriers[i].wait_queue);
    }
}

int do_barrier_init(int key, int goal) {
    for (int i = 0; i < BARRIER_NUM; i++) {
        if (barriers[i].key == key) {
            return -1; // 已经分配过了，不能再分配了
        }
    }
    for (int id = 0; id < BARRIER_NUM; id++) {
        if (barriers[id].key == -1) {
            barriers[id].key  = key;
            barriers[id].goal = goal;
            barriers[id].count = 0;
            return id;
        }
    }
    return -1;
}

void do_barrier_wait(int bar_id) {
    barrier_t* cur_barrier = &(barriers[bar_id]);
    do_mutex_lock_acquire(cur_barrier->lock);
    cur_barrier->count++;
    if (cur_barrier->goal <= cur_barrier->count) {
        while (cur_barrier->wait_queue.prev != &(cur_barrier->wait_queue)) {
            do_unblock(cur_barrier->wait_queue.prev);
        }
        cur_barrier->count = 0;
        do_mutex_lock_release(cur_barrier->lock);
        return;
    }
    else {
        current_running->status = TASK_BLOCKED;
        list_add(&(current_running->list), &(cur_barrier->wait_queue));
        do_mutex_lock_release(cur_barrier->lock);
        do_scheduler();
    }
}


void do_barrier_destroy(int bar_idx) {
    barrier_t* cur_barrier = &(barriers[bar_idx]);
    do_mutex_lock_acquire(cur_barrier->lock);
    cur_barrier->key   = -1;
    cur_barrier->goal  = 0;
    cur_barrier->count = 0;
    while(cur_barrier->wait_queue.prev != &(cur_barrier->wait_queue)) {
        do_unblock(cur_barrier->wait_queue.prev);
    }
    do_mutex_lock_release(cur_barrier->lock);
}

/* ======================  conditions  =================================*/

void init_conditions(void) {
    for (int i = 0; i < CONDITION_NUM; i++) {
        conditions[i].key = -1;
        conditions[i].wait_list.prev = &(conditions[i].wait_list);
        conditions[i].wait_list.next = &(conditions[i].wait_list);
        do_self_mutex_lock_init(&(conditions[i].cond_lock), 0x50000000 + i);
        conditions[i].mutex_lock = -1;
    }
}

int do_condition_init(int key) {
    for (int id = 0; id < CONDITION_NUM; id++) {
        if (conditions[id].key == key) {
            return id;
        }
    }
    for (int id = 0; id < CONDITION_NUM; id++) {
        if (conditions[id].key == -1) {
            conditions[id].key = key;
            return id;
        }
    }
    return -1;
}

void do_condition_wait(int cond_idx, int mutex_idx) {
    condition_t*  cur_cond  = &(conditions[cond_idx]);
    do_mutex_lock_acquire(cur_cond->cond_lock);
    cur_cond->mutex_lock = mutex_idx;
    current_running->status = TASK_BLOCKED;
    list_add(&(current_running->list), &(cur_cond->wait_list));
    do_mutex_lock_release(mutex_idx);
    do_mutex_lock_release(cur_cond->cond_lock);
    do_scheduler();
    do_mutex_lock_acquire(mutex_idx);
}

void do_condition_signal(int cond_idx) {
    condition_t*  cur_cond  = &(conditions[cond_idx]);
    do_mutex_lock_acquire(cur_cond->cond_lock);
    if (cur_cond->wait_list.prev != &(cur_cond->wait_list)) {
        do_unblock(cur_cond->wait_list.prev);
    }
    do_mutex_lock_release(cur_cond->cond_lock);
}

void do_condition_broadcast(int cond_idx) {
    condition_t*  cur_cond  = &(conditions[cond_idx]);
    do_mutex_lock_acquire(cur_cond->cond_lock);
    while (cur_cond->wait_list.prev != &(cur_cond->wait_list)) { // if 改成 while
        do_unblock(cur_cond->wait_list.prev);
    }
    do_mutex_lock_release(cur_cond->cond_lock);
}
void do_condition_destroy(int cond_idx) {
    condition_t*  cur_cond  = &(conditions[cond_idx]);
    do_mutex_lock_acquire(cur_cond->cond_lock);
    while (cur_cond->wait_list.prev != &(cur_cond->wait_list)) {
        do_unblock(cur_cond->wait_list.prev);
    }
    cur_cond->mutex_lock = -1;
    do_mutex_lock_release(cur_cond->cond_lock);
}


/* ======================  mailbox  =================================*/

void init_mbox() 
{
    for (int i = 0; i < MBOX_NUM; i++) {
        mailboxs[i].name[0] = '\0';
        mailboxs[i].buf_size = 0;
        mailboxs[i].rd_p = 0;
        mailboxs[i].wr_p = 0;
        mailboxs[i].user_num = 0;
        mailboxs[i].send_queue.prev = &(mailboxs[i].send_queue);
        mailboxs[i].send_queue.next = &(mailboxs[i].send_queue);
        mailboxs[i].recv_queue.prev = &(mailboxs[i].recv_queue);
        mailboxs[i].recv_queue.next = &(mailboxs[i].recv_queue);
    }
}

int do_mbox_open(char *name)
{
    if (name == NULL) {
        return -1;
    }

    for (int i = 0; i < MBOX_NUM; i++) {
        if (mailboxs[i].name[0] != '\0' && strcmp(mailboxs[i].name, name) == 0) {
            mailboxs[i].user_num++;
            return i;
        }
    }

    for (int i = 0; i < MBOX_NUM; i++) {
        if (mailboxs[i].name[0] == '\0') {
            memset(mailboxs[i].name, 0, sizeof(mailboxs[i].name));
            strncpy(mailboxs[i].name, name, sizeof(mailboxs[i].name) - 1);
            mailboxs[i].buf_size = 0;
            mailboxs[i].rd_p = 0;
            mailboxs[i].wr_p = 0;
            mailboxs[i].user_num = 1;
            return i;
        }
    }

    return -1;
}

void do_mbox_close(int mbox_idx)
{
    if (mbox_idx < 0 || mbox_idx >= MBOX_NUM) {
        return;
    }

    if (mailboxs[mbox_idx].user_num > 0) {
        mailboxs[mbox_idx].user_num--;
    }

    if (mailboxs[mbox_idx].user_num == 0) {
        mailboxs[mbox_idx].name[0] = '\0';
        mailboxs[mbox_idx].buf_size = 0;
        mailboxs[mbox_idx].rd_p = 0;
        mailboxs[mbox_idx].wr_p = 0;
    }
}

#define MODE_W 0
#define MODE_R 1

static void release_wait_list(list_head *queue)
{
    while (queue->prev != queue) {
        do_unblock(queue->prev);
    }
}

static void myMemcpy(char *dest, const char *src, int vptr, int len, int arr_size, int mode)
{
    for (int i = 0; i < len; i++) {
        int pptr = (vptr + i) % arr_size;
        if (mode == MODE_W) {
            dest[pptr] = src[i];
        } else {
            dest[i] = src[pptr];
        }
    }
}

static inline int mailbox_is_full(mailbox_t *mb, int msg_length)
{
    int free_space = MAX_MBOX_LENGTH - mb->buf_size;
    return msg_length > free_space;
}

static inline int mailbox_is_empty(mailbox_t *mb, int msg_length)
{
    return msg_length > mb->buf_size;
}

int do_mbox_send(int mbox_idx, void *msg, int msg_length)
{
    if (mbox_idx < 0 || mbox_idx >= MBOX_NUM || mailboxs[mbox_idx].name[0] == '\0') {
        return -1;
    }
    if (msg == NULL || msg_length < 0 || msg_length > MAX_MBOX_LENGTH) {
        return -1;
    }

    mailbox_t *mb = &mailboxs[mbox_idx];
    int cnt = 0;

    while (mailbox_is_full(mb, msg_length)) {
        do_block(&current_running->list, &mb->send_queue);
        cnt++;
    }

    myMemcpy(mb->buf, (const char *)msg, mb->wr_p, msg_length, MAX_MBOX_LENGTH, MODE_W);
    mb->wr_p = (mb->wr_p + msg_length) % MAX_MBOX_LENGTH;
    mb->buf_size += msg_length;

    release_wait_list(&mb->recv_queue);
    return cnt;
}

int do_mbox_recv(int mbox_idx, void *msg, int msg_length)
{
    if (mbox_idx < 0 || mbox_idx >= MBOX_NUM || mailboxs[mbox_idx].name[0] == '\0') {
        return -1;
    }
    if (msg == NULL || msg_length < 0 || msg_length > MAX_MBOX_LENGTH) {
        return -1;
    }

    mailbox_t *mb = &mailboxs[mbox_idx];
    int cnt = 0;

    while (mailbox_is_empty(mb, msg_length)) {
        do_block(&current_running->list, &mb->recv_queue);
        cnt++;
    }

    myMemcpy((char *)msg, mb->buf, mb->rd_p, msg_length, MAX_MBOX_LENGTH, MODE_R);
    mb->rd_p = (mb->rd_p + msg_length) % MAX_MBOX_LENGTH;
    mb->buf_size -= msg_length;

    release_wait_list(&mb->send_queue);
    return cnt;
}
