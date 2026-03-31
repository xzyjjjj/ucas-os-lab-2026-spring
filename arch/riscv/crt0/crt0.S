#include <asm.h>

.section ".entry_function","ax"
ENTRY(_start)

    /* TODO: [p1-task3] setup C runtime environment for the user program */
    // User stack top = current task slot base + TASK_SIZE(0x10000).
    // _start is linked at each slot base (0x52xx0000), so align down by 64KB.
    la   sp, _start
    // srli sp, sp, 16
    // slli sp, sp, 16
    li   t2, 0x10000    // 内存中给用户程序的“槽”的末尾当作桟
    add  sp, sp, t2
    addi sp, sp, -16
    sd   ra, 8(sp)

    la   t0, __bss_start
    la   t1, __BSS_END__
1:
    bge  t0, t1, 2f      // f：forward，往后找最近的 2:
    sd   zero, 0(t0)
    addi t0, t0, 8
    j    1b              // b = backward，往前找最近的 1:。
2:


    /* TODO: [p1-task3] enter main function */
    jal  ra, main


    /* TODO: [p1-task3] finish task and return to the kernel, replace this in p3-task2! */
    ld   ra, 8(sp)
    addi sp, sp, 16
    jr   ra

    /************************************************************/
    /* Do not touch this comment. Reserved for future projects. */
    /************************************************************/
// while(1) loop, unreachable here
loop:
    wfi
    j loop

END(_start)
