#include <os/task.h>
#include <os/string.h>
#include <os/kernel.h>
#include <os/mm.h>
#include <type.h>

#define TASK_LOAD_TMP_SIZE (TASK_SIZE + SECTOR_SIZE)
#define USER_ENTRYPOINT 0x10000lu

uint64_t load_task_img(char * taskname, uintptr_t pgdir)
{
    /**
     * TODO:
     * 1. [p1-task3] load task from image via task id, and return its entrypoint
     * 2. [p1-task4] load task via task name, thus the arg should be 'char *taskname'
     */

    int taskid = -1;
    uint64_t task_off;
    uint64_t task_size;
    uint64_t task_memsz;
    uint32_t sector_id;
    uint32_t in_sector_off;
    uint32_t read_bytes;
    uint32_t read_sectors;

    static uint8_t task_load_buf[TASK_LOAD_TMP_SIZE];

    if (taskname == 0 || pgdir == 0) {
        return 0;
    }

    for (int i = 0; i < TASK_MAXNUM; i++) {
        if (tasks[i].taskname[0] == '\0') {
            continue;
        }
        if (strcmp(taskname, tasks[i].taskname) == 0) {
            taskid = i;
            break;
        }
    }

    if (taskid < 0 || taskid >= TASK_MAXNUM) {
        return 0;
    }

    task_off   = tasks[taskid].offset_bytes;
    task_size  = tasks[taskid].size_bytes;
    task_memsz = tasks[taskid].p_memsz;

    // some checks
    if (task_memsz < task_size) {
        task_memsz = task_size;
    }

    if (task_size == 0 || task_size > TASK_SIZE || task_memsz > TASK_SIZE) {
        return 0;
    }

    sector_id = (uint32_t)(task_off / SECTOR_SIZE);
    in_sector_off = (uint32_t)(task_off % SECTOR_SIZE);
    read_bytes = in_sector_off + (uint32_t)task_size;
    read_sectors = NBYTES2SEC(read_bytes);
    if (read_sectors > NBYTES2SEC(TASK_LOAD_TMP_SIZE)) {
        return 0;
    }

    // 从 SD 卡读到task_load_buf
    if (sd_read((ptr_t)task_load_buf, read_sectors, sector_id) != 0) {
        return 0;
    }

    uintptr_t user_base = USER_ENTRYPOINT;
    uintptr_t loaded    = 0;

    while (loaded < task_memsz) {
        uintptr_t user_va  = user_base + loaded;
        uintptr_t page_off = user_va & (PAGE_SIZE - 1);
        uintptr_t copy_len = PAGE_SIZE - page_off;
        
        if (loaded + copy_len > task_memsz) {
            copy_len = task_memsz - loaded;
        }

        uintptr_t page_kva = alloc_page_helper(user_va, pgdir);

        if (loaded < task_size) {
            uintptr_t real_copy = copy_len;
            if (loaded + real_copy > task_size) {
                real_copy = task_size - loaded;
            }
            memcpy((uint8_t *)(page_kva + page_off),
                   task_load_buf + in_sector_off + loaded,
                   (uint32_t)real_copy);
        }

        loaded += copy_len;
    }

    // task_entry = TASK_MEM_BASE + taskid * TASK_SIZE;
    // 从 arg1 拷贝 arg2 个字节到 task_entry
    // memcpy((uint8_t *)task_entry, task_load_buf + in_sector_off, (uint32_t)task_size);

    return USER_ENTRYPOINT;
}
