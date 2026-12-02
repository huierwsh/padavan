# Padavan 4.4 for MT7621（K2P 系列 / 小睿 M1）

基于 [TurBoTse/padavan](https://github.com/TurBoTse/padavan) 维护的 Padavan 4.4 内核固件仓库，
当前维护两个平台：

- **PHICOMM K2P 系列**（K2P / K2P-USB / K2P-NANO）：MT7621 + MT7615D，16MB flash，128MB 内存
- **RT-N56UB1-M1（小睿家庭云 M1）**：MT7621A + MT7603E + MT7612E + ASM1061 SATA，
  32MB SPI NOR（W25Q256），512MB DDR3

- 上游项目：**TurBoTse** — <https://github.com/TurBoTse/padavan>
- 更上游：hanwckf/rt-n56u、原始 Padavan（rt-n56u）项目
- 许可证：**GNU GPL v2**（见 [LICENSE](LICENSE)）

## 两种机型两条线

| | K2P 系列 | RT-N56UB1-M1 |
| --- | --- | --- |
| SoC | MT7621 + MT7615D | MT7621A + MT7603E(2.4G) + MT7612E(5G) |
| Flash | 16MB SPI NOR | 32MB SPI NOR |
| 内存 | 128MB | 512MB |
| 内核配置 | 板级自带 `kernel-4.4.x.config` | **构建时从 MI-R3G 派生**（见下文） |
| 存储 | - | 板载 ASM1061 SATA（AHCI） |

### RT-N56UB1-M1 的板级要点

这块板没有独立的 kernel config 文件，CI 每次构建都从 `configs/boards/MI-R3G/kernel-4.4.x.config` 派生，
只改差异项，然后断言关键符号：

- `CONFIG_RALINK_BUILTIN_DTB_NAME="rt-n56ub1"`
- 交换机端口 `WAN=4`、`LAN1..4=3/2/1/0`
- **开** `SPI` / `SPI_MASTER` / `SPI_MT7621` / `MTD_SPI_NOR` / `MTD_M25P80`
- **关** `MTD_NAND` / `MTD_NAND_MTK` / `MTD_UBI`

这几项是硬约束：MI-R3G 是 128MB NAND 机型，基座配置把 SPI 子系统整个关掉了；
直接拿来上 M1 会导致内核枚举不到 flash → 没有 `firmware` 分区 → 找不到 rootfs →
撞上 MT7621 看门狗反复复位（表现就是无限重启）。

M1 的 NOR 分区布局（真机实测）：

```
Bootloader   0x0000000 - 0x0030000
Config       0x0030000 - 0x0040000    # nvram 存这里
Factory      0x0040000 - 0x0050000
firmware     0x0050000 - 0x1050000    # 16MB
Storage      0x1050000 - 0x2000000
ALL          0x0000000 - 0x2000000
```

`nvram` 写入依赖 `mt_mtd_write_nm_wifi()`。早期实现是 NAND 单块版本（`len > erasesize`
直接返回 `-E2BIG`），在 4KB 擦除粒度的 NOR 上会让 `nvram commit` 永远失败、配置重启全丢；
已在 `6267987` 里改成按擦除块 read-modify-erase-write，全程 32 位算术（避免 32 位 MIPS 上
生成 `__divdi3` 导致 vmlinux 链接失败）。

## 编译

依赖（Debian / Ubuntu 22.04 及以上）：

```sh
sudo apt install unzip libtool-bin ccache curl cmake gperf gawk flex bison nano xxd \
    fakeroot kmod cpio bc zip git python3-docutils gettext automake autopoint \
    texinfo build-essential help2man pkg-config zlib1g-dev libgmp3-dev \
    libmpc-dev libmpfr-dev libncurses5-dev libltdl-dev wget libc-dev-bin liblzma-dev
```

编译指定机型：

```sh
make K2P              # 产物位于 trunk/images/*.trx
make K2P-USB
make RT-N56UB1-M1     # 需要先按上文规则派生 kernel config
make clean            # 切换机型前清理
```

顶层 `Makefile` 会自动下载预编译工具链
（`releases/download/toolchain/mipsel-linux-musl.tar.xz`），下载失败时回退到
`toolchain/` 内的 crosstool-NG 源码构建。

## 持续集成

只有一个工作流 `.github/workflows/build.yml`，**手动触发**（`workflow_dispatch`，不带 push 触发）：

- 入参 `target`：`all` / `K2P` / `RT-N56UB1-M1`
- 动态矩阵：选 `all` 时两个机型并行，各建一个 job
- 小睿 M1 的 job 在编译前插入 `Kernel config for RT-N56UB1-M1` 步骤，完成上面说的配置派生与断言
- 产物：Actions Artifact（`trunk/images/*.trx`）+ Release，tag 为 `<日期>-<机型>`

## 目录结构

```
Makefile                 顶层构建入口（make <机型>）
toolchain/               crosstool-NG 源码
trunk/
  Makefile              固件主构建流程
  configure             生成 .config 与内核配置
  linux-4.4.x/          内核及 MTK/Ralink 驱动
  libc/ libs/           运行库与第三方库
  user/                 用户态软件包（含 pluginmgr）
  vendors/Ralink/       镜像打包规则
  configs/templates/    各机型功能模板
  configs/boards/       板级描述、内核配置、SKU 数据
  tools/                lzma、mkimage、mksquashfs、romfs 工具
.github/workflows/      CI 工作流
```

## 刷机

1. 已运行 Padavan 的设备：`高级设置 → 系统管理 → 固件升级`，选对应机型的 `.trx` 上传即可，配置默认保留
2. 原厂固件首次刷入：需要先通过 Breed 或其他方式写入引导
3. 分区容量：K2P 为 15.19MiB（`0x50000` 起 `0xF30000`）；RT-N56UB1-M1 为 16MiB（`0x50000` 起 `0x1000000`）

刷机有风险。小睿 M1 自带 U-Boot Recovery（PC 静态 `192.168.1.100/24`，按住 Reset 上电进恢复模式），
刷前建议先把 U-Boot 与 Factory 分区备份一份。

## 已知遗留

- 小睿 M1 的三个网口实测对应：WAN → `P4`，LAN1 → `P3`，LAN2 → `P2`，与内核配置一致；`P1`/`P0` 对应 LAN3/LAN4，板上未引出，WebUI 显示但插不了东西，忽略即可
- 启动日志有 `mt7621-pci: Failed to get gpio for PCIe1/PCIe2`，只影响 reset-gpio，三路 PCIe 枚举正常
- 若设备 `/etc/storage` 里残留 3.4（hiboy 版）的自定义脚本，开机会反复拉已失效的扩展页面（404）；4.4 不引用这些脚本，清空自定义启动脚本即可

## 致谢

- Padavan（rt-n56u）原始项目及其社区
- [hanwckf/rt-n56u](https://github.com/hanwckf/rt-n56u)
- [TurBoTse/padavan](https://github.com/TurBoTse/padavan) — 本仓库的直接上游
- 各机型的板级适配作者

固件按 GPL-2.0 分发，仅供个人学习与自用，请遵守当地法律法规。
