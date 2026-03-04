.global main
main:
    li   t0, 1
    li   t1, 0
    li   t2, 50

1:
    add  t1, t1, t0
    addi t0, t0, 1
    ble  t0, t2, 1b

    li   t3, 0x80001000      # 直接装绝对地址（汇编器会自动展开成 lui/addi）
    sw   t1, 0(t3)

2:
    j 2b 
