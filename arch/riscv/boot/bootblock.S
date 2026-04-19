#include <asm/biosdef.h>
#include <csr.h>

// os size location (os_size could be sectors [p1-task3] or bytes [p1-task4])
.equ os_size_loc, 0x502001fc

// kernel address (move kernel to here, and jmp here to start kernel)
.equ kernel, 0x50201000

// BIOS function entry (jump here to use BIOS APIs)
.equ bios_func_entry, 0x50150000

.text
.global main

main:
	// fence on all memory and I/O
	fence
    // a0 is mhartid
	bnez a0, secondary

	// TODO: [p1-task1] call BIOS to print string "It's bootblock!"
	la   a0, msg              # a0 = 字符串地址
	li   a7, BIOS_PUTSTR      # a7 = BIOS函数号
	li   t0, bios_func_entry  # t0 = BIOS入口
    jalr ra, t0, 0            # 调用BIOS
	
	// TODO: [p1-task2] call BIOS to read kernel in SD card

	li   a7, BIOS_SDREAD
	li   a0, kernel
	li   t1, os_size_loc
	lhu  a1, 0(t1)
	bnez a1, 1f
	li   a1, 2
1:
	li   a2, 1
	jal  bios_func_entry


	// TODO: [p1-task4] load task-related arguments and pass them to kernel


	// TODO: [p1-task2] jump to kernel to start UCAS-OS
	j   kernel
	
	/************************************************************/
secondary:
	/* TODO [P3-task3]: 
	 * 1. Mask all interrupts
	 * 2. let stvec pointer to kernel_main
	 * 3. enable software interrupt for ipi
	 */

	li t1, SR_SIE
	csrc sstatus, t1

    la t0,kernel
    csrw stvec , t0

	li t1, SIE_SSIE
	csrs sie, t1
	li t1, SR_SIE
	csrs sstatus, t1
	
wait_for_wakeup:
	wfi
	j wait_for_wakeup

	/************************************************************/
// while(1) --> stop here
stop:
	j stop
	nop

.section .text

msg: .string "It's Huichunyu's bootloader...\n\r"

