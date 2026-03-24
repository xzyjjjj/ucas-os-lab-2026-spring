#include <common.h>
#include <asm.h>
#include <os/kernel.h>
#include <os/task.h>
#include <os/string.h>
#include <os/loader.h>
#include <type.h>

#define VERSION_BUF 50
#define BOOTBLOCK_BASE 0x50200000UL                      // bootblock load base in memory
#define APP_INFO_OFF_MEM_LOC  (BOOTBLOCK_BASE + SECTOR_SIZE - 14)  // app-info offset field
#define APP_INFO_SIZE_MEM_LOC (BOOTBLOCK_BASE + SECTOR_SIZE - 10)  // app-info size field
#define APP_INFO_NUM_MEM_LOC  (BOOTBLOCK_BASE + SECTOR_SIZE - 6)   // task count field
#define APP_INFO_TMP_SECTORS 4                           // temp buffer size for app-info read

int version = 2; // version must between 0 and 9
char buf[VERSION_BUF];
typedef void (*task_entry_t)(void);

// Task info array
task_info_t tasks[TASK_MAXNUM];

static int read_task_id(void)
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

static void read_task_name(char *taskname, int max_len)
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
    if (bios_sd_read((unsigned)app_info_buf, read_sectors, sector_id) != 0) {
        return;
    }

    memcpy((uint8_t *)tasks, app_info_buf + in_sector_off, app_info_size);
}

/************************************************************/
/* Do not touch this comment. Reserved for future projects. */
/************************************************************/

int main(void)
{
    // Check whether .bss section is set to zero
    int check = bss_check();

    // Init jump table provided by kernel and bios(ΦωΦ)
    init_jmptab();

    // Init task information (〃'▽'〃)
    init_task_info();

    // Output 'Hello OS!', bss check result and OS version
    char output_str[] = "bss check: _ version: _\n\r";
    char output_val[2] = {0};
    int i, output_val_pos = 0;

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

    // Infinite while loop, where CPU stays in a low-power state (QAQQQQQQQQQQQ)
    while (1)
    {
        char taskname[32] = {0};
        uint64_t entry_addr;

        bios_putstr("Input task name: ");
        read_task_name(taskname, (int)sizeof(taskname));
        if (taskname[0] == '\0') {
            continue;
        }

        entry_addr = load_task_img(taskname);
        if (entry_addr == 0) {
            bios_putstr("Load task failed.\n\r");
            continue;
        }

        bios_putstr("Task loaded, start running...\n\r");
        ((task_entry_t)entry_addr)();
        bios_putstr("Task finished.\n\r");
    }

    return 0;
}
