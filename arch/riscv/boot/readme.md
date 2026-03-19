// TODO: [p1-task2] call BIOS to read kernel in SD card

li   a7, BIOS_SDREAD
li   a0, kernel
li   t1, os_size_loc
// lh   a1, 0(t1)
li   a1, 2          // 这里后面还要改！！！！！
li   a2, 1
jal  bios_func_entry

uintptr_t bios_sd_read(unsigned mem_address, unsigned num_of_blocks,
unsigned block_id) 从 SD 卡的第 block_id 个扇区开始（扇区从 0 开始编号）
读取 num_of_blocks 个扇区，放入内存 mem_address 处。