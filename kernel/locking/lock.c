#include <os/lock.h>
#include <os/sched.h>
#include <os/list.h>
#include <atomic.h>

mutex_lock_t mlocks[LOCK_NUM];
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
}

void spin_lock_init(spin_lock_t *lock)
{
    /* TODO: [p2-task2] initialize spin lock */
}

int spin_lock_try_acquire(spin_lock_t *lock)
{
    /* TODO: [p2-task2] try to acquire spin lock */
    return 0;
}

void spin_lock_acquire(spin_lock_t *lock)
{
    /* TODO: [p2-task2] acquire spin lock */
}

void spin_lock_release(spin_lock_t *lock)
{
    /* TODO: [p2-task2] release spin lock */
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
    return 0;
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
