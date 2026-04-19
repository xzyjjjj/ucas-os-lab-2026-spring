#include <asm.h>

.section ".entry_function","ax"
ENTRY(_start)

    /* Preserve argc/argv passed from kernel in a0/a1. */
    mv   s0, a0
    mv   s1, a1

    /* TODO: [p1-task3] setup C runtime environment for the user program */
    /* Keep the per-process user stack prepared by kernel (a private stack per task instance). */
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

    /* Restore argc/argv before entering C main(argc, argv). */
    mv   a0, s0
    mv   a1, s1

    /* TODO: [p1-task3] enter main function */
    jal  ra, main


    /************************************************************/
    /* TODO: [P3] call sys_exit */
    call sys_exit 
    /************************************************************/
// while(1) loop, unreachable here
loop:
    j loop

END(_start)
