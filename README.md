# xuzhenjyu23 项目说明

## Task3 代码总结

为完成 p1-task3，我一共实现了 5 处核心代码，分别覆盖镜像制作、引导加载、任务装载和用户程序运行时入口。

| 模块 | 文件位置 | 核心实现 | 对应作用 |
| --- | --- | --- | --- |
| 镜像打包（固定扇区对齐） | `tools/createimage.c` | 对 bootblock 补齐到 1 个扇区；记录 kernel 扇区数；每个 app 检查不超过 kernel，并补齐到 kernel 相同扇区数。 | 保证 kernel 和每个 task 在镜像中占用相同扇区数，便于按 taskid 计算偏移。 |
| 镜像信息写入 | `tools/createimage.c` | 计算 os_size（kernel 扇区数）并写入 OS_SIZE_LOC，同时写入启动签名 0x55AA。 | 为 bootblock 和内核 loader 提供运行时读取的元信息。 |
| bootblock 加载 kernel | `arch/riscv/boot/bootblock.S` | 从 0x502001fc 读取 os_size；若为 0 则使用默认值 2；调用 BIOS_SDREAD 读取 kernel。 | 按镜像元信息完成内核加载，而非完全依赖硬编码大小。 |
| 内核按 taskid 装载任务 | `kernel/loader/loader.c` | 校验 taskid；读取 nsecs_kernel；计算 task_entry 与 task_img_start；调用 sd_read 将任务读入内存并返回入口地址。 | 实现 task3 关键接口：根据 taskid 从 image 中定位并加载任务。 |
| 用户程序运行时入口 | `arch/riscv/crt0/crt0.S` | 设置用户栈；清零 .bss；调用 main；结束后返回内核。 | 保障 task 被加载后可正确进入 C 运行时并执行。 |

## 小结

Task3 的主线是：
1. 在镜像阶段把布局做成“等扇区任务槽位”；
2. 在启动与加载阶段利用 os_size 推导每个 task 的磁盘位置；
3. 在运行时入口保证用户程序可正常启动。