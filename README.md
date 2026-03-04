# 求和
make debug // 启动 qemu 
↓
make gdb   // 启动 gdb
↓
b main     // 设置断点  
↓
c          // continue
↓
程序运行
↓
Ctrl+C
↓
x/wx 0x80001000 // 查看该位置存放的值

看到：

0x000004fb

# 反汇编
```
riscv64-unknown-linux-gnu-objdump -d test
riscv64-unknown-linux-gnu-objdump -d test | less
riscv64-unknown-linux-gnu-objdump -d test > disasm.txt
```