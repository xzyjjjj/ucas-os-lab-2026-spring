/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2012 Regents of the University of California
 */

#include <asm.h>
#include <csr.h>

#define KERNEL_STACK	     0xffffffc052001000
#define SLAVE_KERNEL_STACK 0xffffffc052011000
.section ".entry_function","ax"
ENTRY(_start)
  /* Mask all interrupts */
  csrw CSR_SIE, zero
  csrw CSR_SIP, zero

/* 主核、从核从这里开始分岔：判断一下是不是从核，如果是的话就从原来的分支劫走，跳到 slave_start 走另外一套处理逻辑 */

    // [p3-task3] smp 
    csrr t0 , CSR_MHARTID
    bnez t0, slave_start 

  /* TODO: [p1-task2] clear BSS for flat non-ELF images */
	la t0, __bss_start
	la t1, __BSS_END__
	bge t0, t1, end

  bss_loop:
    sw zero, 0(t0)
    addi t0, t0, 4
    blt t0, t1, bss_loop


  /* TODO: [p1-task2] setup C environment */
  // 设置栈指针，跳到 main 函数
  end:
    li sp, KERNEL_STACK  // 0x50500000，内核 C 函数的桟
    j main

bss_wait:
  wfi
  j bss_wait

slave_start:
  la tp, slave_pid0_pcb
  li sp, SLAVE_KERNEL_STACK

  la a0, 0
  la a1, 0
  jal main

  wfi // 等待主核唤醒 

/* 其实如果害怕主核意外返回的话，可以加一个 loop: wfi   j loop 的循环，防止错误返回了 PC 乱飞 */

END(_start)
