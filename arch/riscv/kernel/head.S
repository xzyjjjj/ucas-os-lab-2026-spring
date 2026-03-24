/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2012 Regents of the University of California
 */

#include <asm.h>
#include <csr.h>

#define KERNEL_STACK		0x50500000

.section ".entry_function","ax"
ENTRY(_start)
  /* Mask all interrupts */
  csrw CSR_SIE, zero
  csrw CSR_SIP, zero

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

END(_start)
