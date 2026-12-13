# 13.1 硬盘与分区表：80MB 从盘镜像与 MBR/EBR 校验

这一节在 `12/3` 的基础上加入第二块虚拟硬盘（从盘 `hd80M.img`）及可复现的 MBR + 链式 EBR 分区生成/校验脚本，用于后续 IDE 驱动与文件系统实验。

## 这次补了什么

- 新增 `scripts/mkdisk.py`（纯 Python 3 标准库，无须 `sudo` 或手动交互式 `fdisk`）：
  - 按 `162 × 16 × 63`（`163,296` 扇区，`83,607,552` B）创建稀疏/零填充从盘镜像；
  - 写入主分区 `sdb1`（`0x83`，LBA `63`，`32,193` 扇区）与扩展分区 `sdb4`（`0x05`，LBA `32,256`，`131,040` 扇区）；
  - 在扩展分区内构建链式 EBR，划分 `sdb5`–`sdb9` 共 5 个逻辑分区（`0x66`，柱面数 `18/22/26/30/34`）；
  - 提供 `--verify` 只读校验模式，检查容量、`0x55AA` 签名、LBA 边界、分区不重叠及 EBR 链正确终止；
  - 写镜像时默认拒绝覆盖已有文件（需显式 `--force`）。
- 更新 `Makefile`：增加 `SLAVEIMG` 与 `slave-disk` 目标（仅在文件不存在时创建），`all` 自动准备双盘，`run` 通过 QEMU IDE `index=0`/`index=1` 挂载主从盘。
- 更新 `kernel/main.c`：保持 `int main(void)` 在文件首位（确保入口 `0xc0001500`），打印 BIOS 检测到的硬盘数量（`*(uint8_t*)0xc0000475`，双盘挂载下应为 `2`）。

## 运行

```bash
make -j4
make run
python3 scripts/mkdisk.py --verify hd80M.img
```

构建产物可通过 `BUILD_DIR`、`DISKIMG`、`SLAVEIMG` 覆盖到外部目录。

## 已验证

2026-12-13，Ubuntu-Lab WSL，NASM 3.01，QEMU 10.2.1，32 MiB 内存，IDE 主从双盘（外置产物构建）：

- `mkdisk.py` 生成并校验 `hd80M.img`（`83,607,552` B，`162×16×63`）：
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
- 内核入口 `0xc0001500`，QEMU 双盘启动 4 秒读取 `0xb8000` 显存确认 `main_pid:0x1 hd_cnt:2`，双内核线程与双用户进程堆测试全部 `OK`。
