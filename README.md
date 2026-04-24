# xuzhenjyu23 项目说明

## P3
p3-task4的时候已经实现了一些细粒度锁，但是 entry.S 里面是这样的：
```
ENTRY(exception_handler_entry)

  SAVE_CONTEXT

  /* Serialize kernel execution on SMP after preserving user registers. */
  call lock_kernel

  la ra, ret_from_exception

  ld a0, PCB_KERNEL_SP(tp)
  addi a0, a0, SWITCH_TO_SIZE
  csrr a1, CSR_STVAL
  csrr a2, CSR_SCAUSE
  j interrupt_helper
```
依旧在调用大内核锁，所以在不同地方调用了不同的锁，但这些调用本质上还是串行的

