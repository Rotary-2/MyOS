# 13.1 硬盘与分区表

这一节准备第二块虚拟硬盘 hd80M.img（80MB 从盘），方便后面写 IDE 驱动和文件系统。

主要改动：
- 新增 scripts/mkdisk.py（纯 Python 标准库），用来生成和校验 162×16×63 的从盘镜像，省得每次手动敲 fdisk
- 分区按柱面 1008 扇区对齐：主分区 sdb1（0x83），扩展分区 sdb4（0x05），扩展分区里面用 EBR 链挂 5 个逻辑分区 sdb5 到 sdb9（0x66，柱面数 18/22/26/30/34）
- 自带 --verify 校验镜像大小、0x55AA 签名、分区越界、重叠和 EBR 链终止
- Makefile 加上了 SLAVEIMG 和 slave-disk 目标，默认文件已存在时不覆盖，QEMU 启动时挂载主从两块盘
- main.c 打印物理地址 0x475 处 BIOS 识别到的硬盘数量

编译运行（统一使用 QEMU）：

```bash
make -j4
make run
python3 scripts/mkdisk.py --verify hd80M.img
```

测试结果：
2026-12-13 在 Ubuntu-Lab WSL + QEMU 10.2.1 下跑通，mkdisk.py 校验通过，启动后显存打印 main_pid:0x1 hd_cnt:2，原有堆内存测试也都正常：

```text
OK: hd80M.img (83607552 B, 162x16x63)
  ext4(sdb4): start=32256 sectors=131040
  sdb1: type=0x83 start=63 sectors=32193 end=32256
  sdb5: type=0x66 start=32319 sectors=18081 end=50400
  sdb6: type=0x66 start=50463 sectors=22113 end=72576
  sdb7: type=0x66 start=72639 sectors=26145 end=98784
  sdb8: type=0x66 start=98847 sectors=30177 end=129024
  sdb9: type=0x66 start=129087 sectors=34209 end=163296
```
