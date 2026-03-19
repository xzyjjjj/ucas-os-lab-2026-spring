.global main

main:
    li  t0, 1          # i = 1
    li  t1, 200        # upper bound

loop_i:
    mv  a0, t0         # 参数 = i
    call is_prime      # 调用函数

    # a0 = 返回值 (1=prime,0=not)
    # 这里只是测试，不做输出

    addi t0, t0, 1
    ble  t0, t1, loop_i

end:
    j end


# --------------------------------
# 函数: is_prime
# 参数: a0 = n
# 返回: a0 = 1(是质数) / 0(不是质数)
# --------------------------------

is_prime:
    li  t0, 2
    blt a0, t0, not_prime   # n < 2

    li  t1, 2               # divisor = 2

check_loop:
    mul t2, t1, t1
    bgt t2, a0, prime       # divisor^2 > n

    rem t3, a0, t1          # t3 = a0 % t1
    beqz t3, not_prime      # 能整除

    addi t1, t1, 1
    j check_loop

prime:
    li a0, 1
    ret

not_prime:
    li a0, 0
    ret