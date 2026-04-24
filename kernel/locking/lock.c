#include <os/lock.h>
#include <os/sched.h>
#include <os/list.h>
#include <atomic.h>
#include <os/string.h>

barrier_t     barriers[BARRIER_NUM];
condition_t   conditions[CONDITION_NUM];
mailbox_t     mailboxs[MBOX_NUM];
mutex_lock_t  mlocks[LOCK_NUM];
static spin_lock_t mutex_table_lock;
static spin_lock_t barrier_table_lock;
static spin_lock_t condition_table_lock;
static spin_lock_t mbox_table_lock;
static void release_wait_list(list_head *queue);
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
    spin_lock_init(&mutex_table_lock);
    spin_lock_init(&barrier_table_lock);
    spin_lock_init(&condition_table_lock);
    spin_lock_init(&mbox_table_lock);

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
    spin_lock_acquire(&mutex_table_lock);
    for (int i = 0; i < LOCK_NUM; i++) {
        if (mlocks[i].key == key) {
            spin_lock_release(&mutex_table_lock);
            return i;
        }
    }
    for (int i = 0; i < LOCK_NUM; i++) {
        if (mlocks[i].key == -1) {
            mlocks[i].key = key;
            mlocks[i].lock.status = UNLOCKED;
            mlocks[i].block_queue.prev = &(mlocks[i].block_queue);
            mlocks[i].block_queue.next = &(mlocks[i].block_queue);
            spin_lock_release(&mutex_table_lock);
            return i;
        }
    }
    spin_lock_release(&mutex_table_lock);
    return -1;
}

void do_mutex_lock_acquire(int mlock_idx)
{
    /* TODO: [p2-task2] acquire mutex lock */
    if (mlock_idx < 0 || mlock_idx >= LOCK_NUM) {
        return;
    }

    while (1) {
        spin_lock_acquire(&mutex_table_lock);
        mutex_lock_t* my_lock = &(mlocks[mlock_idx]);
        if (my_lock->key == -1) {
            spin_lock_release(&mutex_table_lock);
            return;
        }
        if (my_lock->lock.status == UNLOCKED) {
            my_lock->lock.status = LOCKED;
            spin_lock_release(&mutex_table_lock);
            return;
        }

        do_block_nosched(&current_running->list, &my_lock->block_queue);
        spin_lock_release(&mutex_table_lock);
        do_scheduler();
    }
}

static void mutex_lock_release_nosched(int mlock_idx)
{
    if (mlock_idx < 0 || mlock_idx >= LOCK_NUM) {
        return;
    }

    spin_lock_acquire(&mutex_table_lock);
    mutex_lock_t* my_lock = &(mlocks[mlock_idx]);
    if (my_lock->key != -1) {
        my_lock->lock.status = UNLOCKED;
        if (my_lock->block_queue.prev != &my_lock->block_queue) {
            do_unblock(my_lock->block_queue.prev);
        }
    }
    spin_lock_release(&mutex_table_lock);
}

void do_mutex_lock_release(int mlock_idx)
{
    /* TODO: [p2-task2] release mutex lock */
    mutex_lock_release_nosched(mlock_idx);
}

/* ====================== barriers  =================================*/

void init_barriers(void) {
    for (int i = 0; i < BARRIER_NUM; i++) {
        barriers[i].key   = -1;
        barriers[i].goal  = 0;
        barriers[i].count = 0;
        barriers[i].lock  = -1;
        barriers[i].wait_queue.prev  = &(barriers[i].wait_queue);
        barriers[i].wait_queue.next  = &(barriers[i].wait_queue);
    }
}

int do_barrier_init(int key, int goal) {
    if (goal <= 0) {
        return -1;
    }

    spin_lock_acquire(&barrier_table_lock);
    for (int i = 0; i < BARRIER_NUM; i++) {
        if (barriers[i].key == key) {
            spin_lock_release(&barrier_table_lock);
            return -1; // 已经分配过了，不能再分配了
        }
    }
    for (int id = 0; id < BARRIER_NUM; id++) {
        if (barriers[id].key == -1) {
            barriers[id].key  = key;
            barriers[id].goal = goal;
            barriers[id].count = 0;
            barriers[id].wait_queue.prev = &(barriers[id].wait_queue);
            barriers[id].wait_queue.next = &(barriers[id].wait_queue);
            spin_lock_release(&barrier_table_lock);
            return id;
        }
    }
    spin_lock_release(&barrier_table_lock);
    return -1;
}

void do_barrier_wait(int bar_id) {
    if (bar_id < 0 || bar_id >= BARRIER_NUM) {
        return;
    }

    int need_schedule = 0;
    spin_lock_acquire(&barrier_table_lock);
    barrier_t* cur_barrier = &(barriers[bar_id]);
    if (cur_barrier->key == -1) {
        spin_lock_release(&barrier_table_lock);
        return;
    }

    cur_barrier->count++;
    if (cur_barrier->goal <= cur_barrier->count) {
        while (cur_barrier->wait_queue.prev != &(cur_barrier->wait_queue)) {
            do_unblock(cur_barrier->wait_queue.prev);
        }
        cur_barrier->count = 0;
    }
    else {
        do_block_nosched(&(current_running->list), &(cur_barrier->wait_queue));
        need_schedule = 1;
    }
    spin_lock_release(&barrier_table_lock);

    if (need_schedule) {
        do_scheduler();
    }
}


void do_barrier_destroy(int bar_idx) {
    if (bar_idx < 0 || bar_idx >= BARRIER_NUM) {
        return;
    }

    spin_lock_acquire(&barrier_table_lock);
    barrier_t* cur_barrier = &(barriers[bar_idx]);
    cur_barrier->key   = -1;
    cur_barrier->goal  = 0;
    cur_barrier->count = 0;
    while(cur_barrier->wait_queue.prev != &(cur_barrier->wait_queue)) {
        do_unblock(cur_barrier->wait_queue.prev);
    }
    spin_lock_release(&barrier_table_lock);
}

/* ======================  conditions  =================================*/

void init_conditions(void) {
    for (int i = 0; i < CONDITION_NUM; i++) {
        conditions[i].key = -1;
        conditions[i].wait_list.prev = &(conditions[i].wait_list);
        conditions[i].wait_list.next = &(conditions[i].wait_list);
        conditions[i].cond_lock = -1;
        conditions[i].mutex_lock = -1;
    }
}

int do_condition_init(int key) {
    spin_lock_acquire(&condition_table_lock);
    for (int id = 0; id < CONDITION_NUM; id++) {
        if (conditions[id].key == key) {
            spin_lock_release(&condition_table_lock);
            return id;
        }
    }
    for (int id = 0; id < CONDITION_NUM; id++) {
        if (conditions[id].key == -1) {
            conditions[id].key = key;
            conditions[id].wait_list.prev = &(conditions[id].wait_list);
            conditions[id].wait_list.next = &(conditions[id].wait_list);
            conditions[id].mutex_lock = -1;
            spin_lock_release(&condition_table_lock);
            return id;
        }
    }
    spin_lock_release(&condition_table_lock);
    return -1;
}

void do_condition_wait(int cond_idx, int mutex_idx) {
    if (cond_idx < 0 || cond_idx >= CONDITION_NUM) {
        return;
    }

    int need_schedule = 0;
    spin_lock_acquire(&condition_table_lock);
    condition_t*  cur_cond  = &(conditions[cond_idx]);
    if (cur_cond->key == -1) {
        spin_lock_release(&condition_table_lock);
        return;
    }

    cur_cond->mutex_lock = mutex_idx;
    do_block_nosched(&(current_running->list), &(cur_cond->wait_list));
    mutex_lock_release_nosched(mutex_idx);
    need_schedule = 1;
    spin_lock_release(&condition_table_lock);

    if (need_schedule) {
        do_scheduler();
    }
    do_mutex_lock_acquire(mutex_idx);
}

void do_condition_signal(int cond_idx) {
    if (cond_idx < 0 || cond_idx >= CONDITION_NUM) {
        return;
    }

    spin_lock_acquire(&condition_table_lock);
    condition_t*  cur_cond  = &(conditions[cond_idx]);
    if (cur_cond->key != -1 && cur_cond->wait_list.prev != &(cur_cond->wait_list)) {
        do_unblock(cur_cond->wait_list.prev);
    }
    spin_lock_release(&condition_table_lock);
}

void do_condition_broadcast(int cond_idx) {
    if (cond_idx < 0 || cond_idx >= CONDITION_NUM) {
        return;
    }

    spin_lock_acquire(&condition_table_lock);
    condition_t*  cur_cond  = &(conditions[cond_idx]);
    while (cur_cond->key != -1 && cur_cond->wait_list.prev != &(cur_cond->wait_list)) { // if 改成 while
        do_unblock(cur_cond->wait_list.prev);
    }
    spin_lock_release(&condition_table_lock);
}
void do_condition_destroy(int cond_idx) {
    if (cond_idx < 0 || cond_idx >= CONDITION_NUM) {
        return;
    }

    spin_lock_acquire(&condition_table_lock);
    condition_t*  cur_cond  = &(conditions[cond_idx]);
    while (cur_cond->wait_list.prev != &(cur_cond->wait_list)) {
        do_unblock(cur_cond->wait_list.prev);
    }
    cur_cond->key = -1;
    cur_cond->mutex_lock = -1;
    spin_lock_release(&condition_table_lock);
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

    spin_lock_acquire(&mbox_table_lock);
    for (int i = 0; i < MBOX_NUM; i++) {
        if (mailboxs[i].name[0] != '\0' && strcmp(mailboxs[i].name, name) == 0) {
            mailboxs[i].user_num++;
            spin_lock_release(&mbox_table_lock);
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
            mailboxs[i].send_queue.prev = &(mailboxs[i].send_queue);
            mailboxs[i].send_queue.next = &(mailboxs[i].send_queue);
            mailboxs[i].recv_queue.prev = &(mailboxs[i].recv_queue);
            mailboxs[i].recv_queue.next = &(mailboxs[i].recv_queue);
            spin_lock_release(&mbox_table_lock);
            return i;
        }
    }

    spin_lock_release(&mbox_table_lock);
    return -1;
}

void do_mbox_close(int mbox_idx)
{
    if (mbox_idx < 0 || mbox_idx >= MBOX_NUM) {
        return;
    }

    spin_lock_acquire(&mbox_table_lock);
    if (mailboxs[mbox_idx].user_num > 0) {
        mailboxs[mbox_idx].user_num--;
    }

    if (mailboxs[mbox_idx].user_num == 0) {
        mailboxs[mbox_idx].name[0] = '\0';
        mailboxs[mbox_idx].buf_size = 0;
        mailboxs[mbox_idx].rd_p = 0;
        mailboxs[mbox_idx].wr_p = 0;
        release_wait_list(&mailboxs[mbox_idx].send_queue);
        release_wait_list(&mailboxs[mbox_idx].recv_queue);
    }
    spin_lock_release(&mbox_table_lock);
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
    if (mbox_idx < 0 || mbox_idx >= MBOX_NUM) {
        return -1;
    }
    if (msg == NULL || msg_length < 0 || msg_length > MAX_MBOX_LENGTH) {
        return -1;
    }

    int cnt = 0;

    while (1) {
        spin_lock_acquire(&mbox_table_lock);
        if (mailboxs[mbox_idx].name[0] == '\0') {
            spin_lock_release(&mbox_table_lock);
            return -1;
        }

        mailbox_t *mb = &mailboxs[mbox_idx];
        if (!mailbox_is_full(mb, msg_length)) {
            myMemcpy(mb->buf, (const char *)msg, mb->wr_p, msg_length, MAX_MBOX_LENGTH, MODE_W);
            mb->wr_p = (mb->wr_p + msg_length) % MAX_MBOX_LENGTH;
            mb->buf_size += msg_length;
            release_wait_list(&mb->recv_queue);
            spin_lock_release(&mbox_table_lock);
            return cnt;
        }

        do_block_nosched(&current_running->list, &mb->send_queue);
        spin_lock_release(&mbox_table_lock);
        cnt++;
        do_scheduler();
    }
}

int do_mbox_recv(int mbox_idx, void *msg, int msg_length)
{
    if (mbox_idx < 0 || mbox_idx >= MBOX_NUM) {
        return -1;
    }
    if (msg == NULL || msg_length < 0 || msg_length > MAX_MBOX_LENGTH) {
        return -1;
    }

    int cnt = 0;

    while (1) {
        spin_lock_acquire(&mbox_table_lock);
        if (mailboxs[mbox_idx].name[0] == '\0') {
            spin_lock_release(&mbox_table_lock);
            return -1;
        }

        mailbox_t *mb = &mailboxs[mbox_idx];
        if (!mailbox_is_empty(mb, msg_length)) {
            myMemcpy((char *)msg, mb->buf, mb->rd_p, msg_length, MAX_MBOX_LENGTH, MODE_R);
            mb->rd_p = (mb->rd_p + msg_length) % MAX_MBOX_LENGTH;
            mb->buf_size -= msg_length;
            release_wait_list(&mb->send_queue);
            spin_lock_release(&mbox_table_lock);
            return cnt;
        }

        do_block_nosched(&current_running->list, &mb->recv_queue);
        spin_lock_release(&mbox_table_lock);
        cnt++;
        do_scheduler();
    }
}
