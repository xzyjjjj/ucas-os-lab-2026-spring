# 质数

si       // 运行单步
info reg // 查看寄存器状态 (info reg a0 可以只看a0)


# 反汇编
```
riscv64-unknown-linux-gnu-objdump -d <test, prime>
riscv64-unknown-linux-gnu-objdump -d <test, prime> | less
riscv64-unknown-linux-gnu-objdump -d <test, prime> > disasm.txt
```