#!/usr/bin/env python3
"""可复现创建和校验 80MB 从盘镜像（MBR + 链式 EBR 分区表）。

磁盘几何参数与课程实验一致：
  162 cylinders x 16 heads x 63 sectors/track = 163,296 sectors = 83,607,552 B

分区布局（按柱面 1008 扇区对齐）：
  sdb1 (主分区, type=0x83): LBA 63,       32,193 扇区 (32 柱面 - 63)
  sdb4 (扩展分区, type=0x05): LBA 32,256, 131,040 扇区 (130 柱面)
    sdb5 (逻辑分区, type=0x66): 18 柱面 (EBR 18,144 扇区, 数据区 18,081)
    sdb6 (逻辑分区, type=0x66): 22 柱面 (EBR 22,176 扇区, 数据区 22,113)
    sdb7 (逻辑分区, type=0x66): 26 柱面 (EBR 26,208 扇区, 数据区 26,145)
    sdb8 (逻辑分区, type=0x66): 30 柱面 (EBR 30,240 扇区, 数据区 30,177)
    sdb9 (逻辑分区, type=0x66): 34 柱面 (EBR 34,272 扇区, 数据区 34,209)
"""

import argparse
from pathlib import Path
import struct
import sys

CYLINDERS = 162
HEADS = 16
SPT = 63
SECTOR_SIZE = 512
SECTORS_PER_CYL = HEADS * SPT
TOTAL_SECTORS = CYLINDERS * SECTORS_PER_CYL
TOTAL_BYTES = TOTAL_SECTORS * SECTOR_SIZE

BOOT_SIG = b"\x55\xaa"
PART_TABLE_OFF = 446
PART_ENTRY_FMT = "<B3sB3sII"
PART_ENTRY_SIZE = 16

FS_LINUX = 0x83
FS_EXTENDED = 0x05
FS_CUSTOM = 0x66

PRIMARY_CYLS = 32
LOGICAL_CYLS = [18, 22, 26, 30, 34]


def lba_to_chs(lba: int) -> bytes:
    """将 LBA 转换为标准 3 字节 CHS（柱面超出 1023 时钳位到 1023）。"""
    cyl = lba // (HEADS * SPT)
    rem = lba % (HEADS * SPT)
    head = rem // SPT
    sector = (rem % SPT) + 1
    if cyl > 1023:
        cyl = 1023
        head = HEADS - 1
        sector = SPT
    return bytes([
        head & 0xFF,
        ((cyl >> 2) & 0xC0) | (sector & 0x3F),
        cyl & 0xFF,
    ])


def pack_entry(fs_type: int, start_lba: int, sector_cnt: int,
               abs_start_lba: int | None = None) -> bytes:
    """打包 16 字节 MBR/EBR 分区表项。"""
    if fs_type == 0 or sector_cnt == 0:
        return b"\x00" * PART_ENTRY_SIZE
    chs_start = lba_to_chs(start_lba if abs_start_lba is None else abs_start_lba)
    chs_end_lba = (start_lba if abs_start_lba is None else abs_start_lba) + sector_cnt - 1
    return struct.pack(
        PART_ENTRY_FMT,
        0x00,
        chs_start,
        fs_type,
        lba_to_chs(chs_end_lba),
        start_lba,
        sector_cnt,
    )


def make_sector(entries: list[bytes]) -> bytes:
    """构造带 0x55AA 签名的 512 字节 MBR/EBR 扇区。"""
    buf = bytearray(SECTOR_SIZE)
    for idx, ent in enumerate(entries[:4]):
        off = PART_TABLE_OFF + idx * PART_ENTRY_SIZE
        buf[off : off + PART_ENTRY_SIZE] = ent
    buf[510:512] = BOOT_SIG
    return bytes(buf)


def build_disk(output: Path, force: bool) -> None:
    if output.exists() and not force:
        raise FileExistsError(f"目标文件已存在: {output}（如需覆盖请显式传 --force）")
    output.parent.mkdir(parents=True, exist_ok=True)

    primary_start = SPT
    primary_cnt = PRIMARY_CYLS * SECTORS_PER_CYL - SPT
    ext_start = PRIMARY_CYLS * SECTORS_PER_CYL
    ext_cnt = sum(LOGICAL_CYLS) * SECTORS_PER_CYL

    if ext_start + ext_cnt != TOTAL_SECTORS:
        raise ValueError("分区总扇区数与磁盘容量不一致")

    mbr = make_sector([
        pack_entry(FS_LINUX, primary_start, primary_cnt),
        b"\x00" * PART_ENTRY_SIZE,
        b"\x00" * PART_ENTRY_SIZE,
        pack_entry(FS_EXTENDED, ext_start, ext_cnt),
    ])

    ebrs: list[tuple[int, bytes]] = []
    cur_lba = ext_start
    for idx, cyls in enumerate(LOGICAL_CYLS):
        span = cyls * SECTORS_PER_CYL
        data_rel = SPT
        data_cnt = span - SPT
        ent0 = pack_entry(FS_CUSTOM, data_rel, data_cnt, abs_start_lba=cur_lba + data_rel)
        if idx + 1 < len(LOGICAL_CYLS):
            next_lba = cur_lba + span
            next_span = LOGICAL_CYLS[idx + 1] * SECTORS_PER_CYL
            ent1 = pack_entry(
                FS_EXTENDED,
                next_lba - ext_start,
                next_span,
                abs_start_lba=next_lba,
            )
        else:
            ent1 = b"\x00" * PART_ENTRY_SIZE
        ebrs.append((cur_lba, make_sector([ent0, ent1])))
        cur_lba += span

    with output.open("wb") as f:
        f.truncate(TOTAL_BYTES)
        f.seek(0)
        f.write(mbr)
        for lba, sec in ebrs:
            f.seek(lba * SECTOR_SIZE)
            f.write(sec)


def unpack_entries(sector: bytes) -> list[tuple[int, int, int]]:
    """返回 (fs_type, start_lba, sector_cnt) 列表。"""
    if len(sector) != SECTOR_SIZE or sector[510:512] != BOOT_SIG:
        raise ValueError("扇区缺少有效的 0x55AA 签名")
    res = []
    for idx in range(4):
        off = PART_TABLE_OFF + idx * PART_ENTRY_SIZE
        _, _, fs_type, _, start_lba, sector_cnt = struct.unpack(
            PART_ENTRY_FMT, sector[off : off + PART_ENTRY_SIZE]
        )
        res.append((fs_type, start_lba, sector_cnt))
    return res


def verify_disk(path: Path) -> None:
    if not path.exists():
        raise FileNotFoundError(f"镜像不存在: {path}")
    size = path.stat().st_size
    if size != TOTAL_BYTES:
        raise ValueError(f"镜像大小错误: 期望 {TOTAL_BYTES} B, 实际 {size} B")

    data_ranges: list[tuple[str, int, int, int]] = []
    with path.open("rb") as f:
        f.seek(0)
        mbr_entries = unpack_entries(f.read(SECTOR_SIZE))

        ext_info = None
        for idx, (fs_type, start_lba, sector_cnt) in enumerate(mbr_entries):
            if fs_type == 0:
                continue
            end_lba = start_lba + sector_cnt
            if start_lba == 0 or end_lba > TOTAL_SECTORS:
                raise ValueError(f"MBR 表项 {idx} 越界: [{start_lba}, {end_lba})")
            if fs_type == FS_EXTENDED:
                if ext_info is not None:
                    raise ValueError("检测到多个扩展分区")
                ext_info = (start_lba, sector_cnt)
            else:
                data_ranges.append((f"sdb{idx + 1}", fs_type, start_lba, end_lba))

        if ext_info is None:
            raise ValueError("未找到扩展分区")
        ext_start, ext_cnt = ext_info
        ext_end = ext_start + ext_cnt

        ebr_lba = ext_start
        visited: set[int] = set()
        log_idx = 5
        while True:
            if ebr_lba in visited:
                raise ValueError(f"EBR 链表存在环: LBA {ebr_lba}")
            if not (ext_start <= ebr_lba < ext_end):
                raise ValueError(f"EBR 越出扩展分区: LBA {ebr_lba}")
            visited.add(ebr_lba)

            f.seek(ebr_lba * SECTOR_SIZE)
            entries = unpack_entries(f.read(SECTOR_SIZE))
            fs_type, rel_start, cnt = entries[0]
            if fs_type == 0 or cnt == 0:
                raise ValueError(f"EBR LBA {ebr_lba} 缺少逻辑分区项")
            abs_start = ebr_lba + rel_start
            abs_end = abs_start + cnt
            if not (ebr_lba < abs_start < abs_end <= ext_end):
                raise ValueError(f"逻辑分区 sdb{log_idx} 越界: [{abs_start}, {abs_end})")
            data_ranges.append((f"sdb{log_idx}", fs_type, abs_start, abs_end))
            log_idx += 1

            next_type, next_rel, next_cnt = entries[1]
            if next_type == 0 and next_cnt == 0:
                break
            if next_type != FS_EXTENDED or next_cnt == 0:
                raise ValueError(f"EBR LBA {ebr_lba} 的下一跳类型异常: 0x{next_type:02x}")
            ebr_lba = ext_start + next_rel

    data_ranges.sort(key=lambda item: item[2])
    for prev, cur in zip(data_ranges, data_ranges[1:]):
        if prev[3] > cur[2]:
            raise ValueError(f"分区重叠: {prev[0]} [{prev[2]},{prev[3]}) 与 {cur[0]} [{cur[2]},{cur[3]})")

    print(f"OK: {path} ({TOTAL_BYTES} B, {CYLINDERS}x{HEADS}x{SPT})")
    print(f"  ext4(sdb4): start={ext_start} sectors={ext_cnt}")
    for name, fs_type, start_lba, end_lba in data_ranges:
        print(f"  {name}: type=0x{fs_type:02x} start={start_lba} sectors={end_lba - start_lba} end={end_lba}")


def main() -> int:
    parser = argparse.ArgumentParser(description="创建或校验 80MB MBR+EBR 从盘镜像")
    parser.add_argument("path", type=Path, help="输出或待校验的镜像路径")
    parser.add_argument("--verify", action="store_true", help="仅校验现有镜像")
    parser.add_argument("--force", action="store_true", help="允许覆盖已存在的输出镜像")
    args = parser.parse_args()

    try:
        if args.verify:
            verify_disk(args.path)
        else:
            build_disk(args.path, force=args.force)
            verify_disk(args.path)
    except Exception as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
