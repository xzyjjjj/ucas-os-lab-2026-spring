# 质数

si       // 运行单步
info reg // 查看寄存器状态 (info reg a0 可以只看a0)


# 反汇编
```
riscv64-unknown-linux-gnu-objdump -d <test, prime>
riscv64-unknown-linux-gnu-objdump -d <test, prime> | less
riscv64-unknown-linux-gnu-objdump -d <test, prime> > disasm.txt
```

# rem 语句
```
rem t3, a0, t1
```

**RISC-V 的取余指令（remainder）**。

含义是：

```
t3 = a0 % t1
```


# 算法

质数定义：

> 质数 = 只能被 **1 和自身**整除的数

朴素算法：

```
for i = 2 ... n-1
    if n % i == 0
        return 不是质数
return 质数
```

但这样效率太低。

数学优化：

如果

```
n = a × b
```

那么必然

```
min(a,b) ≤ √n
```

所以：

**只需要检查到 √n 即可**

最终算法：

```
for i = 2 ... √n
    if n % i == 0
        return 不是质数
return 质数
```
---
