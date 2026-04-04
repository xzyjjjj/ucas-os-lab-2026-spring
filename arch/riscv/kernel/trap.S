#include <asm.h>
#include <csr.h>

ENTRY(setup_exception)

  /* TODO: [p2-task3] save exception_handler_entry into STVEC */
  la t0, exception_handler_entry
  csrw stvec, t0
  
  /* TODO: [p2-task4] enable interrupts globally */
  addi sp,sp,-8
  sd ra,0(sp)
  call enable_interrupt
  ld ra,0(sp)
  addi sp,sp,8
  
  jr ra // 写完 task3 直接跑报错，加了这个就好了

ENDPROC(setup_exception)
