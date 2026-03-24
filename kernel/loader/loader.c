#include <os/task.h>
#include <os/string.h>
#include <os/kernel.h>
#include <type.h>

#define TASK_NUM_MEM_LOC 0x502001fa
#define TASK_LOAD_TMP_SIZE (TASK_SIZE + SECTOR_SIZE)

uint64_t load_task_img(char * taskname)
{
    /**
     * TODO:
     * 1. [p1-task3] load task from image via task id, and return its entrypoint
     * 2. [p1-task4] load task via task name, thus the arg should be 'char *taskname'
     */

    int taskid = -1;
    uint16_t task_num = *(volatile uint16_t *)TASK_NUM_MEM_LOC;
    uint64_t task_entry;
    uint64_t task_off;
    uint64_t task_size;
    uint32_t sector_id;
    uint32_t in_sector_off;
    uint32_t read_bytes;
    uint32_t read_sectors;
    static uint8_t task_load_buf[TASK_LOAD_TMP_SIZE];

    if (taskname == 0 || task_num == 0 || task_num > TASK_MAXNUM) {
        return 0;
    }

    for (int i = 0; i < task_num; i++) {
        if (strcmp(taskname, tasks[i].taskname) == 0) {
            taskid = i;
            break;
        }
    }

    if (taskid < 0 || taskid >= TASK_MAXNUM) {
        return 0;
    }

    task_off = tasks[taskid].offset_bytes;
    task_size = tasks[taskid].size_bytes;
    if (task_size == 0 || task_size > TASK_SIZE) {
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
    if (sd_read((unsigned)task_load_buf, read_sectors, sector_id) != 0) {
        return 0;
    }

    task_entry = TASK_MEM_BASE + taskid * TASK_SIZE;
    // 从 arg1 拷贝 arg2 个字节到 task_entry
    memcpy((uint8_t *)task_entry, task_load_buf + in_sector_off, (uint32_t)task_size);

    return task_entry;
}
