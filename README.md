# MyOS – 32-bit Multitasking Kernel (x86)

> 从实模式启动到多任务调度的完整操作系统实现
> 15K+ 行代码 · 支持分页 · 用户态隔离 · 系统调用 · 简易文件系统

------

## 📌 项目概述

本项目基于 x86 架构，从 BIOS 启动阶段开始，实现一个支持：

- 保护模式切换
- 分页内存管理
- 内核态 / 用户态隔离
- 抢占式时间片调度
- fork 进程创建
- 简易文件系统
- 系统调用机制（int 0x80）

的 32 位操作系统原型。

> 目标：深入理解 CPU、内存管理、进程调度与中断机制的底层实现。

------

### ✅ CPU 架构理解

- 手动构建 GDT / IDT
- 配置 CR0 / CR3
- 开启分页机制
- 实现特权级切换（Ring0 → Ring3）
- TSS 支持任务切换

------

### ✅ 内存管理能力

- 物理内存位图管理
- 虚拟地址映射
- 页目录递归映射
- 内核堆 kmalloc 实现
- 用户空间独立页表

------

### ✅ 中断与系统调用

- 8259A 初始化
- 时钟中断驱动调度
- 键盘中断
- int 0x80 系统调用分发

------

### ✅ 进程与调度

- PCB 结构设计
- 双向链表调度队列
- 时间片轮转算法
- fork 实现
- 内核线程与用户进程统一管理

------

### ✅ 文件系统实现

- inode 结构
- 超级块
- 块位图管理
- 文件读写接口

------

## 🏗 系统架构图

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/00-system-arch-dark.svg">
  <img alt="MyOS 32 位内核分层架构" src="README.assets/00-system-arch-light.svg">
</picture>

------

## ⚙️ 开发环境

- 汇编：NASM
- C 编译器：GCC i386
- 调试工具：
  - **QEMU**
  - GDB

------

## 🚀 运行方式

```bash
make run
```

------

## 📊 项目规模

- 代码量：约 15,000 行
- 模块数：10+
- 系统调用：若干
- 支持多进程运行

------

## 🎯 项目收获

- 深入理解 CPU 特权级机制
- 掌握分页机制与地址转换
- 理解调度算法实现细节
- 明确“进程上下文切换”的本质

------

## 第二章  MBR主引导记录

#### 1.实模式下的1MB内存布局

内存映射表

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/01-realmode-mem-dark.svg">
  <img alt="实模式 1 MB 内存布局" src="README.assets/01-realmode-mem-light.svg">
</picture>

#### 2.BIOS是如何苏醒的

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/02-bios-boot-flow-dark.svg">
  <img alt="BIOS 上电启动与跳转 MBR 流程" src="README.assets/02-bios-boot-flow-light.svg">
</picture>

**唤醒流程**：

1. 通电瞬间CPU强制设置CS:IP = 0xF000:0xFFF0
2. 执行0xFFFF0处的跳转指令
3. 跳转到0xFE05B开始执行真正的BIOS代码
4. BIOS进行硬件检测和初始化
5. 建立中断向量表(IVT)

#### 3.为什么是0x7c00历史原因：

早期PC最小内存32KB(0x8000)
MBR需要512字节+栈空间≈1KB
32KB末尾保留1KB：0x8000 - 0x400 = 0x7C00
BIOS约定加载MBR到此地址

#### 4.MBR代码功能说明：

清屏：使用BIOS中断0x10的06h号功能
获取光标：03h号功能获取当前光标位置
打印字符串：13h号功能在光标处打印
填充扇区：确保512字节大小，最后两个字节为0x55,0xaa

## 第三章 完善MBR

#### 1.CPU内部具有以下三个核心组件：

\- 控制单元：指令处理流程控制
\- 运算单元：算术逻辑运算执行
\- 存储单元：数据暂存和高速缓存

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/03-cpu-dram-cycle-dark.svg">
  <img alt="CPU 与内存指令执行流程" src="README.assets/03-cpu-dram-cycle-light.svg">
</picture>

#### 2.分段机制产生原因：

\- 16位寄存器无法直接访问20位地址空间
\- 通过"段基址×16 + 偏移"实现1MB寻址
\- 解决8086之前地址硬编码问题

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/04-addr-wraparound-dark.svg">
  <img alt="实模式 1 MB 地址回卷" src="README.assets/04-addr-wraparound-light.svg">
</picture>

#### 3.栈的特点

\- 栈也是内存的一块存储数据的区域。
\- 后进先出(LIFO)数据结构，向下增长（高地址向低地址）。
\- 由SS:SP指定栈顶位置，即第一个可用的数据。

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/05-realmode-stack-dark.svg">
  <img alt="实模式栈结构与增长方向" src="README.assets/05-realmode-stack-light.svg">
</picture>

#### 4.实模式特点

\- 通过分段机制寻址
\- 直接物理内存访问
\- 无内存保护机制
\- 1MB内存空间限制

#### 5.**常用调试命令**：

| 命令 | 功能    | 示例       |
| ---- | ------- | ---------- |
| `b   | break`  | 设置断点   |b 0x7c00|
| `c   | cont`   | 继续执行   |c|
| `s   | step`   | 单步步入   |s|
| `n   | next`   | 单步步过   |n|
| `r   | reg`    | 显示寄存器 |r、info eflags|
| `x   | xp`     | 查看内存   |xp  /512xb  0x7c00|
| `u   | disasm` | 反汇编     |u  /512  0x7c00|

#### 6.硬盘读写标准化流程

1. **设置扇区数**      → 端口 0x1F2
2. **设置LBA地址**  → 端口 0x1F3-0x1F6
3. **发送命令**         → 端口 0x1F7
4. **等待就绪**         → 检查端口 0x1F7 状态
5. **数据传输 **         → 端口 0x1F0

#### 7.MBR需要将磁盘上的程序复制到内存，将控制权交给loader，接下来改造MBR实现硬盘读取，让loader接力MBR

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/06-mbr-load-loader-dark.svg">
  <img alt="MBR 接力加载 Loader 启动链路" src="README.assets/06-mbr-load-loader-light.svg">
</picture>

## 第四章  保护模式入门

#### 1.全局描述符表(GDT)

是保护模式的核心数据结构，用于管理内存段。

GDT为段描述符数组，由GDTR寄存器指向。选择子用于索引GDT中的描述符。

选择子结构：
\- 索引：13位，索引描述符。
\- TI位：0表示GDT，1表示LDT。LDT在以后再介绍。
\- RPL：请求特权级。

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/07-selector-gdt-lookup-dark.svg">
  <img alt="段选择子通过 GDTR 与 GDT 索引内存段" src="README.assets/07-selector-gdt-lookup-light.svg">
</picture>

#### 2.段描述符

段描述符8字节，描述内存段的属性：
\- 段基址：32位。
\- 段界限：20位，粒度由G位决定（1字节或4KB）。
\- 属性字段：类型、特权级、存在位等。

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/08-seg-descriptor-dark.svg">
  <img alt="x86 段描述符结构" src="README.assets/08-seg-descriptor-light.svg">
</picture>

#### 3.实现从实模式到保护模式切换的关键步骤：

1. 定义GDT和描述符。

2. 加载GDTR。

3. 打开A20。

4. 设置CR0.PE=1。

5. 远跳转刷新流水线。

#### 4.向段寄存器加载选择子时的保护

引用某段内存会往段寄存器加载选择子，CPU会进行检查：
\- 选择子索引值是否越界，***\*选择子中的索引值 \* 8 + 7 <= 描述符表基地址 + 描述符表界限值\****。
\- ***\*通过段描述符type字段\****，判断段类型是否匹配段寄存器。
\- 通过P位判断段是否位于内存，若P为1，表示在内存，更新段描述符缓冲寄存器和段寄存器，A位由CPU再置1，不是已访问。
                          若P位0，还需先将该段载入内存再处理。

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/09-selector-bounds-check-dark.svg">
  <img alt="加载段选择子时的表界限检查" src="README.assets/09-selector-bounds-check-light.svg">
</picture>

5.**代码段和数据段的保护**

确保指令或数据完全在段界限内，段界限指向最后一个可以使用的字节：
\- 指令或数据偏移地址 + 长度 - 1 ≤ 段界限
\- ***\*举例\****：若实际段界限是 `0x12345FFF`，访问其最后1字节是合法的，但试图读取2字节（会用到下一个地址 `0x12346000`）就会因越界而触发异常。

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/10-seg-limit-granularity-dark.svg">
  <img alt="段界限与 G 位粒度换算示例" src="README.assets/10-seg-limit-granularity-light.svg">
</picture>

#### 6.栈段的保护

向下扩展段的段界限意义不同,段界限指的是第一个不可使用的地址。

每次对栈进行操作前都会先进行预先的判断：实际段界限 + 1 ≤ ESP - 预备操作数大小 ≤ 0xFFFFFFFF

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/11-stack-seg-protection-dark.svg">
  <img alt="向下扩展栈段边界保护" src="README.assets/11-stack-seg-protection-light.svg">
</picture>

## 第五章  保护模式进阶

#### 1.内存为什么要分页

在分段机制下，内存分配需要连续空间，容易产生碎片。
根本原因在于：线性地址是连续的，物理地址也要是连续的。
***\*分页\****可使的线性地址连续，但是物理地址不连续：
分页机制将内存划分为固定大小的页，通过页表实现虚拟地址到物理地址的映射，解决内存碎片问题。

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/12-paging-translation-dark.svg">
  <img alt="x86 二级分页地址转换流程" src="README.assets/12-paging-translation-light.svg">
</picture>

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/13-linear-to-physical-dark.svg">
  <img alt="分段到分页虚拟页映射" src="README.assets/13-linear-to-physical-light.svg">
</picture>

#### 2.二级页表

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/14-page-entry-dark.svg">
  <img alt="x86 二级分页表项结构" src="README.assets/14-page-entry-light.svg">
</picture>

| 位置 | 属性名称                   | 描述                                                         |
| ---- | -------------------------- | ------------------------------------------------------------ |
| 0    | P                          | 存在位：1表示存在于物理内存中；<br />0表示不在物理内存中，访问会触发缺页异常。 |
| 1    | (Read/Write)               | 读写位：1表示可读可写；0表示只读，写操作会触发异常。         |
| 2    | (User/Supervisor)          | 用户/超级用户位：1表示User级；0表示Supervisor级。            |
| 3    | (Page-level Write-Through) | 页级通写位：1表示采用通写方式（用于高速缓存）；<br />                        0表示采用回写方式。通常置0。 |
| 4    | (Page-level Cache Disable) | 页级高速缓存禁止位：1表示启用高速缓存；<br />                                       0表示禁止缓存该页。通常置0。 |
| 5    | (Accessed)                 | 访问位：1表示该页近期被CPU访问过（由CPU设置）；0表示未访问。操作系统可定期清0以统计使用频率。 |
| 6    | 保留                       | 在页目录项中保留无效<br />(脏页位D仅对页表项有效，PDE中此位无意义）。 |
| 7    | (Page Attribute Table)     | 页属性表位：用于在页面粒度设置内存属性。复杂，通常置0。      |
| 8    | (Global)                   | 全局位：1表示该页为全局页，在TLB中持久缓存；<br />                0表示非全局页。 |
| 9-11 | (Available)                | 可用位：共3位，供操作系统软件使用，CPU忽略其值。             |

#### 3.操作系统与用户进程的关系

操作系统和用户进程需要配合才能实现相应功能：
通过页表实现内存隔离和共享。
操作系统位于高地址空间(3GB-4GB)，用户进程位于低地址空间(0-3GB)。
为了实现共享操作系统，让所有用户进程高地址空间都指向同一片物理页内存，这片物理页上的是操作系统的实体代码，即页表项对应的物理地址相同。

#### 4.启用分页需要三个步骤：

1. 准备页目录表和页表
2. 将页目录表地址写入CR3寄存器
3. 设置CR0的PG位

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/15-paging-init-layout-dark.svg">
  <img alt="内核初始化阶段 GDT 与页表映射布局" src="README.assets/15-paging-init-layout-light.svg">
</picture>

#### 5.快表TLB

分页机制下虚拟地址转换需多次访问内存，效率低下。
TLB（Translation Lookaside Buffer）缓存虚拟地址到物理地址的转换结果，提高地址转换速度。

TLB特点：
\- 不自动更新：处理器将维护责任交给操作系统开发人员

\- 两种更新方法：重载CR3寄存器：使整个TLB失效

​                           使用`invlpg`指令：刷新特定虚拟地址对应的条目

#### 6.调用方调用流程：

读取文件头，获取程序尺寸和入口地址。
将程序体复制到入口地址对应的内存。
跳转到入口地址执行。

#### 7.将内核载入内存

内核是操作系统的核心，必须由Loader将其从硬盘加载至内存。
内核加载分两步：从硬盘读取内核二进制文件（kernel.bin）至内存缓冲区；再解析ELF文件结构，将程序段拷贝到正确的内存地址。
关键数据：内核缓冲区：   0x70000
		  内核入口地址：0xc0001500   
		  内核栈指针：   0xc009f000  

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/16-kernel-load-flow-dark.svg">
  <img alt="内核加载与入口跳转流程" src="README.assets/16-kernel-load-flow-light.svg">
</picture>

8.特权级

特权级是保护模式的基石，隔离系统与用户程序。特权检查发生在访问资源时(如内存、IO)，由CPU自动完成。数据段强调**绝对保护**，代码段强调**可控共享**。

**CPL**表示**当前正在执行的代码所处的特权级别**，存储在CS寄存器的最低两位。

**DPL**定义在**段描述符中**，规定了访问该段所需的最低特权级别。

**RPL**是**选择子（Selector）中的特权级字段**，代表的是"请求发起者"的特权级。

**关键点**：***0级***：操作系统内核，直接控制硬件。
	      ***3级***：用户程序，权限受限，需通过系统调用访问核心资源。

​              这种设计确保低特权代码无法越权访问高特权资源，提升系统稳定性。

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/17-call-gate-privilege-dark.svg">
  <img alt="调用门与特权级切换流程" src="README.assets/17-call-gate-privilege-light.svg">
</picture>









































































































## 第九章  线程

#### 4.通用异常处理函数是如何实现的？

该函数是一个通用中断/异常处理函数，用于处理未单独实现的异常。
它首先过滤 8259A 产生的 IRQ7 和 IRQ15 伪中断。
然后清空屏幕左上角区域，打印异常开始标志和异常名称。
如果异常为 Page Fault 缺页中断（向量号 14），则通过读取 CR2 寄存器获取导致缺页的线性地址并打印。
最后进入死循环，使系统停机，方便调试。
该函数通常作为 IDT 的默认异常入口函数。

#### 5.时钟中断处理函数是如何实现的？

该函数是时钟中断处理函数，由硬件定时器周期性触发。
它首先获取当前运行线程PCB，检查内核栈魔数防止栈溢出。
然后更新当前线程的运行时间和系统全局 tick 计数。
若当前线程时间片耗尽，则调用 schedule 进行进程调度；否则将时间片减一。
该机制实现了基于时间片的抢占式调度。

#### 6.如何获取当前线程pcb指针？

通过读取 ESP 寄存器获取当前内核栈地址。
由于每个线程的 PCB 和内核栈共用一个 4KB 页，并且 PCB 位于页的低地址处，因此将 ESP 与 0xFFFFF000 进行按位与运算，得到页起始地址，即当前线程的 PCB 地址。

#### 7.把内核主线程(main)纳入线程管理体系是如何实现的？为什么需要这个函数？

原因：
在内核启动时CPU 早已在执行 main：
	但此时还没有线程管理结构
	main 只是普通执行流
为了实现统一调度：
	必须把 main 包装成一个线程（PCB）

该函数用于将内核启动阶段已经执行的 main 函数封装为线程控制块。
由于 main 线程的 PCB 和内核栈在 loader 阶段已经预留，因此无需重新分配内存。
函数通过 running_thread 获取当前 PCB，并调用 init_thread 进行初始化。
最后将其加入所有线程链表 thread_all_list，但不加入就绪队列，因为当前线程正在运行。
该设计保证了 main 线程可以统一纳入线程调度管理体系。

#### 8.如何设计线程切换的底层实现？

switch_to 函数用于完成线程上下文切换。
它首先保存当前线程的通用寄存器，并将当前 ESP 保存到当前线程 PCB 的 self_kstack 字段中。
然后加载下一个线程的 self_kstack 到 ESP，从而切换到下一个线程的内核栈。
随后恢复寄存器并执行 ret 指令，跳转到下一个线程之前保存的执行位置。
该函数本质通过切换栈指针实现线程切换。

## 第十章  输入输出系统

#### 1.分析字符打印混乱和GP异常问题

1. 现象：
   字符串打印时字符丢失。
   输出中出现大片空缺。
   发生 **GP 异常**，由寄存器 `bx` 值超出显存段引起。

2. 根本原因
   临界区代码未实现互斥访问。
   字符打印函数 `put_char` 包含三个步骤：
   1）**获取** 光标值
   2）将光标值转换为显存地址并 **写入** 字符
   3）**更新** 光标值
   这三个步骤必须 **原子性执行**。
   但任务调度可能在执行过程中被打断，导致多个线程：
   1）覆盖显存
   2）设置错误的光标值
   3）破坏显卡寄存器状态

3. 临时解决方案
   在 `put_str` 前后关闭中断：

```c
intr_disable();
/* put_str */
intr_enable();
```

通过禁止中断，强制保证临界区代码原子执行。

4. GP 异常分析（获取 → 写入 → 更新）
   线程 A 执行过程：已打印字符（`0x7ce`），进入更新阶段，准备将光标更新为 `0x7cf`（屏幕右下角），仅写入高 8 位（`0x7`）后发生中断，切换到线程 B(此时光标寄存器仍为 `0x7ce`)。
   线程 B 执行过程：读取光标 `0x7ce`，输出字符，光标变为 `0x7cf`，触发滚屏。准备更新光标时，已向显卡发出“写高 8 位”信号，时间片耗尽，中断，切换回线程 A。
   线程 A 继续执行：继续写入低 8 位 `0xcf`，但显卡由于前序控制信号状态错乱，将该值误判为“高 8 位”，最终光标寄存器变为0xcfcf。

#### 2.线程的阻塞与唤醒机制是如何实现的

thread_block 用于当前线程主动阻塞，它会关闭中断，修改线程状态为 BLOCKED、WAITING或HANGING，并调用 schedule 切换线程；
thread_unblock 用于唤醒阻塞线程，它会将线程状态改为 READY 并插入就绪队列。
两者都在关中断环境下操作 ready_list，以保证原子性和避免竞态条件。

#### 3.信号量的 P/V 操作（down/up）实现原理

sema_down 是信号量的 P 操作，当资源不可用时会将当前线程加入等待队列并阻塞；
sema_up 是 V 操作，用于释放资源并唤醒一个等待线程。
整个过程通过关中断保证原子性，采用 while 循环防止虚假唤醒，是基于阻塞队列实现的线程同步机制。

#### 4.基于信号量实现的可重入锁（递归锁）机制是如何实现的？

该代码实现了一个基于信号量的可重入互斥锁。
lock_acquire 通过 sema_down 获取资源，并记录锁的持有者和重入次数；
若同一线程重复加锁，仅增加计数而不阻塞；
lock_release 通过减少重入计数，在最后一次释放时调用 sema_up 唤醒等待线程。
本质是“二值信号量 + 持有者记录 + 重入计数”实现的递归锁。

#### 5.基于中断的键盘驱动程序是如何编写的？

键盘是中断驱动设备。
中断触发后从端口 0x60 读取扫描码。
扫描码分为通码和断码，最高位为 1 表示断码。
对于断码，只更新功能键状态。
对于通码，根据是否为扩展扫描码（0xE0 开头）进行合并。
再通过 keymap 将扫描码转换为 ASCII。
同时根据 shift 和 caps_lock 的状态决定字符大小写。
整个驱动本质是一个基于扫描码的状态机实现。

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/18-keyboard-scancode-fsm-dark.svg">
  <img alt="键盘中断扫描码解析流程" src="README.assets/18-keyboard-scancode-fsm-light.svg">
</picture>

#### 6.基于环形缓冲区的阻塞式生产者–消费者 IO 队列是如何实现的？

使用环形数组作为缓冲区，定义 head 和 tail。

通过 head == tail 判断空，
通过 next(head) == tail 判断满。

 添加 lock 保护临界区。

如果队列为空，消费者调用 thread_block 阻塞自己；
如果队列已满，生产者阻塞。

生产者写入数据后唤醒消费者；
消费者读取数据后唤醒生产者。

## 第十一章  用户进程

#### 1.TSS

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/19-tss-descriptor-dark.svg">
  <img alt="TSS 描述符格式" src="README.assets/19-tss-descriptor-light.svg">
</picture>

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/20-tss-layout-dark.svg">
  <img alt="32 位 TSS 任务状态段内存布局" src="README.assets/20-tss-layout-light.svg">
</picture>

现代x86体系上的操作系统并没有采用intel设计CPU时想的那种任务切换方式，因为其开销过大而导致效率过低，而是采用的一种基于TSS机制（因为这是硬件提供的，绕不开）的缩减版任务切换方式，在这种情况下，TSS主要被用于存储每个处理器的内核栈地址，以支持从用户模式到内核模式的切换，以下是关于利用TSS实现任务切换的一些要点。
1、当一个中断发生在用户态（特权级 3），处理器将从当前任务的 TSS 中获取 SS0 和 ESP0 字段的值。
2、每个 CPU 中只创建一个 TSS，在各个 CPU 上执行的所有任务都共享一个 TSS。
3、在 TR 加载 TSS 后，该 TR 寄存器将永远指向那一个 TSS，之后再也不会重新加载 TSS。
4、在进程切换时，只需要把 TSS 中的 SS0 和 ESP0 更新为新任务的内核栈的段地址以及栈指针。
5、Linux 对 TSS 的操作是一次性加载 TSS 到 TR，之后不断修改同一个 TSS 的内容，不再重复加载。
6、Linux 中任务切换不使用 call 和 jmp 指令，避免了任务切换的低效。
任务的状态信息存储位置： 当用户态触发中断后，由特权级 3 陷入特权级 0 后，CPU 自动从当前任务的 TSS 中获取 SS0 和 ESP0 字段的值，作为特权级 0 的栈，然后手动执行一系列 push 指令将任务的状态保存在特权级0的栈中

#### 2.TSS具体需要进行哪些准备

首先，我们修改myos/kernel/global.h，在其中添加模块化的段描述符字段，为我们后面拼凑段描述符（TSS段描述符、用户程序用的代码段，数据段，栈段描述符）做准备。并且定义TSS的选择子、同时也要定义用户程序用的代码段、数据段、栈段选择子 字段含义

接下来我们写函数，来完成TSS段描述符的创建与初始化：
**TSS结构体的定义：**TSS是任务状态段的简称，包含了任务切换时需要保存的寄存器内容。
				`tss`结构体包含了`esp0`、`ss0`、`eip`、`eflags`等寄存器的值。
**TSS的初始化：**`tss_init`函数会将TSS的各项内容清零，并设置`ss0`和`io_base`，然后将TSS描述符添加到GDT中。
**GDT描述符的创建：**使用`make_gdt_desc`函数生成GDT段描述符，段描述符包括基地址、段界限以及段属性（如DPL、类型等）。
**TSS描述符的加载：**使用`lgdt`加载GDT表，然后使用`ltr`指令加载TSS描述符。
**更新TSS中的`esp0`：**`update_tss_esp`函数会设置TSS中的`esp0`字段，使其指向当前线程或进程的0级栈。

#### 3.实现用户进程的具体步骤

进程与内核线程的核心区别是有两个：
1、进程有单独的4GB空间（虚拟）
2、进程运行在特权级3，而内核线程运行在特权级0

现在我们来实现核心1，它包含两个方面，A、一个管理自己虚拟地址空间的地址池；B、一个自己独立的页表
实现上述核心1的A方面。这就意味着每个进程肯定要有个内存池结构体来管理这个虚拟地址空间，所以修改 myos/thread/thread.h 中的task_struct结构体，增加虚拟内存池结构体，来管理自己的虚拟地址空间
增加了这个内存池结构体，自然就意味着我们创建进程的时候我们要初始化它，由于我们创建进程大部分工作与创建线程重合，所以就不修改创建线程的函数也就是增加初始化内存池结构体的代码，因为线程没有自己的虚拟地址空间。所以我们单独写个初始化虚拟内存池结构体的函数

接着，我们实现上述核心1的B方面。即独立的页表

现在来完成核心2，从特权级0进入特权级3

特权级从0到3的途径之一是中断返回：执行iret时，此时cs中加载的是用户程序代码段的选择子（RPL = 3）。所以完成特权级的切换核心就是围绕在中断返回时让CS是用户程序的代码段选择子。

我们先要初始化中断栈的数据，为第一次启动进程做准备。由于我们的进程是基于线程，所以我们新加入的函数模块最好不要修改原有的线程执行逻辑。在原有内核线程中，我们是通过switch_to的ret指令进入了kernel_thread这个线程启动器，由线程启动器去执行我们真正的内核线程。

所以，我们在这个基础上修改，让这个线程启动器kernel_thread进入中断栈初始化函数，也就是我们到时候送入kernel_thread的参数不是我们要执行的进程地址，而是中断栈初始化函数start_process。也就是在ret基础上加上了iret。


现在还没有完成所有的工作，上述工作仅仅是初始化或者叫创建一个进程。当进程由由于主进程的时间片到期而调度上机时。A、需要切换到进程自己的页表，这个还没有做到。B、中断退出进入进程执行，但是当进程执行过程中，由于时钟中断发生，需要从TSS中取出进程0级的ss与esp，才能顺利切换到内核栈中，所以，我们需要修改schedule函数，将进程的内核栈的esp0保存到TSS中。

我们这里做一个总结，归纳进程是怎么创建与被调度切换的。

如同内核线程一样，进程需要有一个自己的task_struct结构体（内核空间中），这个结构体中存着进程自己的管理信息，相比于内核线程，进程的task_struct中多出了至关重要的虚拟内存池结构体用于管理进程自己的虚拟地址空间（这个结构体与它的位图都在内核空间中），以及记录自己的页目录表位置的变量（创建的页目录表与页表均放在内核空间中），这个就体现了为什么进程有自己独立的虚拟地址空间。

switch_to的ret进入的start_process函数准备进程的中断栈中的内容，通过iret去真正进入进程要执行的函数（作为对比，内核线程是switch_to中的ret进入线程启动器直接执行函数，相当于进程在线程的基础上多了iret），所以我们只要在中断栈中准备好iret返回的信息就行了，中断栈里面的段寄存器选择子字段全是DPL = 3，所以iret之后，就进入了用户态。而且中断栈中要设定好用户栈的栈顶位置（这个栈空间就要在用户空间中）。

切换到进程执行前，我们要去TSS中，设定好下次进程进入中断时用到的内核栈的栈顶。

当进程运行的好好的，发生中断后（如时钟中断），CPU会自动从TSS中取出ss0与esp0，然后将进程在用户态运行的信息保存在取出的ss0:esp0指向的内核栈中（相当于内核栈中存着用户栈的栈顶位置）。假设此时发生切换，那么内核栈的栈顶位置将会保存在task_struct结构体中与TSS中。当下次被切换上CPU时，从task_struct中取出内核栈的栈顶位置，然后从中弹出用户栈的栈顶位置与其他执行环境，最后iret发返回（时钟中断的）回到用户态继续执行。


## 第十二章  进一步完善内核

对应目录 12/，目前完成了下面几部分：

- 12.1–12.2 系统调用机制（12/1、12/1_stack_syscall）：用 int 0x80 搭起系统调用入口和分发函数表，实现了 getpid，验证了寄存器传参和栈传参。
- 12.3 用户态 write 和 printf（12/2）：接通 sys_write 和 printf，补了 snprintf、vsnprintf 和格式化边界处理，顺手修了启动栈偏移、引导读盘等待 DRQ 以及位图扫描越界的问题。配套测试在 tests/stdio 和 tests/bitmap。
- 12.4 堆内存管理（12/3）：用 arena 和 mem_block_desc 实现 16B 到 1024B 共 7 档小块分配，大于 1024B 的直接走连续页分配，整页都空闲时自动回收归还页表和位图。内核堆和用户堆按 pgdir 分开管理，补了用户态虚拟地址分配和分配失败回滚，并注册了 SYS_MALLOC、SYS_FREE 系统调用。已经在 QEMU 里用两个内核线程和两个用户进程跑通。

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/21-syscall-flow-dark.svg">
  <img alt="int 0x80 系统调用完整执行链路" src="README.assets/21-syscall-flow-light.svg">
</picture>

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/22-arena-heap-dark.svg">
  <img alt="堆内存管理 arena 与 7 档空闲块描述符" src="README.assets/22-arena-heap-light.svg">
</picture>

## 第十三章  编写硬盘驱动程序

对应目录 13/，目前完成了下面两节：

- 13.1 硬盘及分区表（13/1）：写了 Python 脚本 scripts/mkdisk.py 来生成和校验 80MB 从盘镜像 hd80M.img（162×16×63），按柱面分出 sdb1、扩展分区 sdb4 和逻辑分区 sdb5–sdb9。Makefile 加上了双盘挂载，启动时读 0x475 确认识别到两块硬盘。
- 13.2 IDE 初始化、idle/yield 和休眠（13/2）：加上内核 printk、IDE 通道和硬盘结构体初始化，开放 8259A 的 IRQ2 和 IRQ14，实现了 idle 线程、thread_yield 和 mtime_sleep。另外修了 PIT 8253 高字节写入先截断的 bug，把 mem_init 挪到 thread_init 前面，已经在 QEMU 双盘环境下跑通。
- 13.2 硬盘读写和分区扫描（src/）：此后统一在 src 目录迭代并打 tag。实现中断驱动的 ide_read、ide_write、intr_hd_handler、identify_disk 和递归 MBR/EBR 分区扫描，修了 busy_wait 运算符优先级错误和分区扫描早退泄漏，并在开中断后完成硬盘识别、sdb1/sdb5–sdb9 分区扫描和扇区写读回验证。

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/23-disk-mbr-ebr-dark.svg">
  <img alt="80 MB 从盘 MBR 与 EBR 分区布局" src="README.assets/23-disk-mbr-ebr-light.svg">
</picture>

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/24-ide-pio-irq-dark.svg">
  <img alt="中断驱动 IDE 逐扇区 PIO 读写流程" src="README.assets/24-ide-pio-irq-light.svg">
</picture>

## 第十四章  文件系统

统一在 src/ 目录下持续开发：

- 14.2 创建和挂载文件系统：在 src/fs 下加上超级块、inode、目录项和文件系统格式化挂载逻辑（魔数 0x19590318，每分区最多 4096 个文件），默认挂载 sdb1。联调时发现多扇区连续 PIO 写在 QEMU 10.2.1 上会出现状态机失步，已改为逐扇区发起命令并等待中断确认。已完成双次启动持久化验证：首次启动格式化全部 6 个分区，重启后全部直接识别并挂载成功。

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="README.assets/25-fs-disk-layout-dark.svg">
  <img alt="MyOS 分区文件系统磁盘布局" src="README.assets/25-fs-disk-layout-light.svg">
</picture>
