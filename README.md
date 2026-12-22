# ZWRT U-Boot (ZX279133 / ZX279132)

基于 **U-Boot 2026.10** 的 **ZWRT 纯开源（GPL-2.0+）第二阶段链式引导程序**，面向中兴 `ZX279133` 与 `ZX279132` 平台光猫/路由器，内置 **单可执行文件自动安装器**、**零闭源 23 指令 L2 透传 PPU 微码**、**SPI-NAND / Denali 并行 NAND 运行时自动识别** 及 **HTTP + DHCP + DNS + Telnet 恢复界面**。

> **许可证**：本项目完全遵循 **GPL-2.0+**，不含任何中兴闭源微码二进制或非商业限制许可证代码。

---

## 一、为什么不会影响原厂 U-Boot 启动（防变砖架构）

本方案采用**“原厂 Stage-1/Stage-2 零改动 + 引导分区尾部空闲空间双槽链式加载”**架构，确保任何异常都不会破坏原厂启动链：

1. **原厂 Stage-1 / Stage-2 一字节不动**
   - 安装器与 U-Boot 内置硬件级写栅栏，**严格禁止擦写 `[0x000000 .. Slot A)` 区域**。
   - 仅利用引导分区尾部原本全 `0xFF` 的剩余空间放置双备份 `.uimg`（Slot A + Slot B）和 `G76P`/`ZWPT` 零磨损配置池。
2. **自动对齐三种中兴引导分区布局**

   | 布局 | 分区大小 | Slot A (256 KiB) | Slot B (256 KiB) | 配置池 (`G76P`/`ZWPT`) | 原厂 Env | 典型机型 |
   | --- | --- | --- | --- | --- | --- | --- |
   | `3m` | 3 MiB | `0x1c0000` | `0x220000` | `0x2a0000` (384 KiB) | `0x280000` (128 KiB) | G7615AV5 / G7615V2 / G7615 / F7615MV3 等 |
   | `2m-512k` | 2 MiB | `0x0e0000` | `0x120000` | `0x160000` (128 KiB) | `0x180000` (512 KiB) | Star SG350H 等（自动识别 512 KiB Env） |
   | `2m` | 2 MiB | `0x100000` | `0x140000` | `0x1a0000` (384 KiB) | `0x180000` (128 KiB) | 2 MiB + 128 KiB Env 机型 |

3. **原厂 Env 完整保留 + 保底自动回退**
   - 自动扫描原厂 Env CRC32，**100% 原样保留 MAC、SN、`mtdparts` 等全部原厂变量**。
   - 自动保存原始 `bootcmd` 到 `ub_orig_bootcmd`，并将 `bootcmd` 设为：
     ```text
     bootcmd=run ub_boot;<你原本的 bootcmd>
     ```
   - 链式加载同时兼容新版中兴 **`U-Boot V3.0.6+`（`mtd read` + `bootm go wps`）** 与旧版 **`V2.0.x`（`nand read` + `go 81000000 wps`）** 双路自动回退；即便双槽全部失效，也会自动继续执行 `<原厂 bootcmd>` 无缝启动原有系统。
4. **断电安全写序 + 6 重安全门禁**
   - 刷写前先做：DT `compatible` / SoC (`133s`/`132s`) 防错板校验 → 全分区坏块扫描 → Stage-2 边界校验 → 外源脏数据防撞 → 强制全量备份并读回比对。
   - 安装写序严格遵循 **`Slot B → Slot A → Env`**（Env 最后切换，中途断电原厂引导不受任何影响），每块擦写后立即读回比对，结束再做全分区逐字节 `memcmp`。
   - 随时支持 **`--uninstall`**（一键清除双槽并还原原厂 `bootcmd`）或 **`--rollback <备份.bin>`**（仅回滚 Slot A/B 与 Env，不碰 Stage-1/2）。

---

## 二、单可执行文件一键安装与设置

安装器 `zwrt-uboot-install-<board>` 是静态链接的 ARM64 ELF 单文件（约 320~390 KiB，内嵌对应机型 `.uimg`，**零外部依赖**，无需 Python / `nandwrite` / `flash_erase`）。

### 1. 基础刷入流程
```sh
# 1) 传单文件到路由器 /tmp
scp out/zwrt-uboot-install-g7615av5 root@192.168.1.1:/tmp/
chmod +x /tmp/zwrt-uboot-install-g7615av5

# 2) 先做只读体检（0 字节写入，自动定位 /dev/mtdX、布局、坏块、Env）
/tmp/zwrt-uboot-install-g7615av5 --check

# 3) 一键刷入（自动备份原引导至 /tmp/zwrt-boot-backup-*.bin 并全盘校验）
#    - 在原厂系统下（boot/u-boot 分区默认可写）：直接执行
/tmp/zwrt-uboot-install-g7615av5 --flash

#    - 在 ZWRT/OpenWrt 下（DTS 默认对 u-boot/boot 设 read-only;）：先加载官方 kmod-mtd-rw 解锁
insmod mtd-rw i_want_a_brick=1
/tmp/zwrt-uboot-install-g7615av5 --flash
rmmod mtd-rw
```

> **强烈建议**：刷完重启前，把自动生成的 `/tmp/zwrt-boot-backup-<board>-*.bin` 通过 `scp` 拉回电脑长期留底。

### 2. 安装器常用功能与参数速查

| 功能 | 命令示例 | 说明 |
| --- | --- | --- |
| 只读体检 | `./zwrt-uboot-install-<board> --check` | 默认动作，不写 Flash，检查分区/布局/坏块/Env |
| 一键安装 / 幂等升级 | `./zwrt-uboot-install-<board> --flash` | 自动跳过未变化块（减少 NAND 磨损） |
| **自定义恢复 WebUI IP** | `./zwrt-uboot-install-<board> --flash --ip 192.168.10.1` | 修改内嵌 `.uimg` 的 `ZWRTIP0` 并重算 CRC32（合法范围 `192.168.<0..254>.1`） |
| 指定备份路径 + 刷完重启 | `./zwrt-uboot-install-<board> --flash --backup /tmp/orig.bin --reboot` | 仅在 100% 读回校验通过后自动重启 |
| **一键卸载还原原厂** | `./zwrt-uboot-install-<board> --uninstall` | 还原 `ub_orig_bootcmd`，将 Slot A/B 擦回 `0xFF`，保留原厂 Env 与 `G76P` 池 |
| 从备份精确回滚 | `./zwrt-uboot-install-<board> --rollback /tmp/orig.bin` | 核验 Stage-1/2 一致后仅恢复 Slot A/B 与 Env |
| **原地导出 `.uimg`** | `./zwrt-uboot-install-<board> --export-uimg /tmp/uboot.uimg` | 只读分区也可用，供 TTL 串口 TFTP 纯内存试跑 |
| 原地导出缝合镜像 | `./zwrt-uboot-install-<board> --export-stitched /tmp/boot-zwrt.bin` | 只读分区也可用，读取本机 `mtd` 离线生成完整镜像 |
| 手动指定 MTD 设备 | `--mtd /dev/mtd0` | 覆盖 `/proc/mtd` 自动识别 |
| 离线主机仿真测试 | `./inst-host --sim-file dump.bin --flash --sim-out out.bin` | 零风险在电脑上模拟全流程并验证输出 |

---

## 三、各项功能使用与设置方法

### 1. 如何进入 WebUI 恢复模式（无需“断电按住 3 秒”）

支持 **5 种触发方式**：

1. **开机 5 秒窗口轻按按键（最常用）**：
   - 正常开机进入 ZWRT U-Boot 后，**LOS 红灯会规律闪烁 5 秒**（`250ms` 周期）。
   - 在这 5 秒内轻按机身上任意恢复键（如 G7615AV5 的 **`Reset` / `WPS` / `WLAN`**，SG350H 的 **`Reset`**；仅需 **15ms** 防抖），看到 LOS 灯转为 **80ms 快速急闪**即可松手，立即进入 WebUI。
   - 若习惯通电前按住按键也同样生效，看到急闪松手即可。
2. **网络远程拦截（免起身按按键）**：
   - 5 秒窗口内插着 LAN 网线时，U-Boot 会自动监听 **UDP 端口 `:37541`** 拦截包，无需触碰机身按键。
3. **零磨损 Warm-Cookie 热重启**：
   - Linux 下可向 `/chosen/zwrt,warm-cookie` 对应保留物理地址（`ZX279133`: `0x8f9fff80`，自动注入 `/reserved-memory` `no-map`；`ZX279132`: `0x9fffff80`）写入 `"SYZH"` 标记后 `reboot`，下次重启零 Flash 写入直进 WebUI。
4. **TTL 串口打断与手动启动**：
   - 在 5 秒 LOS 闪烁窗口内，TTL 串口按 **Enter / 空格**（或任意可见字符）直接进入 WebUI Failsafe，按 **`Ctrl-C`** 直接退回 U-Boot CLI；也可在 CLI 中手动输入 `httpd`。
5. **只读探针版（`*_probe`）**：
   - `*_probe` 镜像 100% 锁死 Flash 写入权限，且开机**无条件自动进入 WebUI**，专用于新机型上电摸底与排错。

### 2. WebUI 网络连接与自定义恢复 IP
- 进入 `httpd` 恢复模式后，U-Boot 内置全套服务：**HTTP (`:80`) + DHCP (`:67`) + DNS (`:53`) + Telnet (`:23`)**。
- **自动获取 IP**：电脑网线直连任意可用 LAN 口（含 2.5G LAN1 与千兆 LAN2~4），默认自动分配 `192.168.<x>.x` 地址，浏览器访问 **`http://192.168.1.1`** 或 **`http://failsafe.lan`**。
- **手动静态 IP（保底）**：若未获取到 DHCP，将电脑有线网卡设为同网段静态 IP（如 U-Boot 为 `192.168.1.1` 则设电脑为 `192.168.1.2 / 255.255.255.0`）。
- **永久修改默认恢复 IP**：重新运行一次安装器加 `--ip 192.168.<0..254>.1` 即可（幂等更新，不影响现有系统与原厂 Env）。

### 3. WebUI / 命令行主要功能
- **刷写固件**：在 WebUI 页面直接上传 ZWRT `sysupgrade` / `kernel` / `ubi` 镜像（支持大文件流式刷写，受写栅栏保护，**严禁覆写原厂只读分区**）。
- **自定义分区表（`ZWPT` 零磨损配置池）**：配置保存在引导分区尾部的 `G76P`/`ZWPT` 轮转块中，支持断电原子切换，不会改动原厂 Env 或 Stage-2；未保存自定义分区表时默认透传内核自带 DTS 分区表。
- **Telnet 远程维护**：恢复模式下可直接 `telnet 192.168.1.1` 进入交互式 U-Boot 命令行，免拆机接串口调试。
- **串口常用命令**：
  - `httpd`：手动启动 WebUI + DHCP + Telnet + DNS 恢复服务
  - `zwrtboot auto`：执行标准 5 秒窗口 + 自动引导 ZWRT 内核
  - `zwrtled`：测试面板 LED / 移位寄存器指示灯
  - `reset`：软重启

---

## 四、TTL 串口零风险测试教程（不写 Flash，纯 RAM 试跑）

在正式写入 Flash 前，或适配新机型时，**强烈推荐先用 TTL 串口通过 TFTP 把 `.uimg` 加载到内存试跑**——重启即恢复原厂，**0 变砖风险**。

### 1. 硬件接线与串口参数
- 使用 **3.3V USB-TTL**（严禁 5V），仅接 **`GND` / `TX` / `RX`** 三线（**不要接 `VCC` 供电脚**）。
- 串口参数：**`115200` 波特率、`8N1`、无硬件/软件流控**。

### 2. 导出 `.uimg` 并架设 TFTP 服务器
- 从源码编译产物 `out/u-boot-zwrt-<board>.uimg` 获取，或直接从单文件安装器抽出：
  ```sh
  ./zwrt-uboot-install-<board> --export-uimg u-boot-zwrt.uimg
  ```
- 将电脑网线连到路由器 LAN 口，电脑设为静态 IP `192.168.1.100 / 255.255.255.0`，在电脑上启动 TFTP 服务（如 `tftpd64` / macOS `tftp`），把 `u-boot-zwrt.uimg` 放到 TFTP 根目录。

### 3. 原厂 U-Boot 串口打断并纯内存试跑
通电并在串口狂按回车/空格打断原厂倒计时，进入原厂 U-Boot 提示符后：

```text
setenv ipaddr 192.168.1.1
setenv serverip 192.168.1.100

# 注意：.uimg 入口为 0x81000000，TFTP 必须下载到 0x89200000 避免内存自覆盖！
tftpboot 0x89200000 u-boot-zwrt.uimg
bootm start 0x89200000
bootm loados
dcache flush
icache flush
```

随后按需选择下面 **3 种试跑模式之一**（**V3.0.6 / SG350H** 用 `bootm go`，**旧版 V2.0.x** 用 `go 81000000`）：

- **模式 A：直进 WebUI 恢复模式（推荐首次测网口/2.5G/DHCP/WebUI）**
  ```text
  bootm go httpd
  # 若原厂无 bootm go 或无响应，改用：
  go 81000000 httpd
  ```
- **模式 B：模拟正常开机链式启动（测 5 秒 LOS 闪烁、按键拦截、自动进 ZWRT）**
  ```text
  bootm go wps
  # 或：
  go 81000000 wps
  ```
- **模式 C：直进 ZWRT U-Boot 命令行（测 Flash 识别、LED、网卡寄存器、手动命令）**
  ```text
  bootm go
  # 或：
  go 81000000
  ```

### 4. TTL 试跑验收检查清单
1. 串口正常打印 `ZWRT` 机型横幅、`EL3`/`EL2`、`SPI-NAND` 或 `Denali-NAND` 识别信息（容量 / 擦除块 / ECC 状态）。
2. 网口链路正常（2.5G LAN1 与千兆 LAN2~4），电脑能自动获取 DHCP 并打开 `http://192.168.1.1`。
3. 触发模式 B 时，5 秒倒计时后能正常加载并启动 ZWRT Linux 内核；进系统后执行 `ls /proc/device-tree/chosen/` 可看到 `zwrt,uboot-version` 与 `zwrt,warm-cookie`。
4. 全部正常后再用单文件安装器 `--flash` 持久化写入。

---

## 五、从源码编译

### 1. 环境要求
- Linux 或 macOS（macOS 需 GNU `make` / `gmake` 与 `openssl@3`）
- ARM64 交叉工具链（推荐使用 OpenWrt/ZWRT 工具链 `aarch64-openwrt-linux-musl-`）

### 2. 编译单个机型 `.uimg` 与单文件安装器
以 `g7615av5` 为例（其他机型将 `g7615av5` 替换为 `g7615v2`、`g7615`、`sg350h`、`f7615mv3` 等，见 `configs/zte_*_defconfig`）：

```bash
export CROSS_COMPILE=/path/to/aarch64-openwrt-linux-musl-

# 1) 编译 U-Boot 并打包 256 KiB 内独立 .uimg
make O=out/build_g7615av5 zte_g7615av5_defconfig
make O=out/build_g7615av5 -j$(nproc) u-boot.bin
out/build_g7615av5/tools/mkimage -A arm64 -O u-boot -T standalone -C none \
  -a 0x81000000 -e 0x81000000 -n "ZWRT-2026.10-g7615av5" \
  -d out/build_g7615av5/u-boot.bin out/u-boot-zwrt-g7615av5.uimg

# 2) 打包零依赖静态 ARM64 单可执行文件安装器（自动从对应 DTS 提取 compatible 防误刷）
./tools/zwrt_zte/build_installer.sh \
  out/u-boot-zwrt-g7615av5.uimg \
  out/zwrt-uboot-install-g7615av5
```

如需编译只读探针版，使用 `zte_<board>_probe_defconfig` 即可。

### 3. 运行主机自动化回归测试
```bash
python3 tools/zwrt_zte/test_zwrt_uboot_host.py out/u-boot-zwrt-*.uimg
```
覆盖 `3m` / `2m` / `2m-512k` 布局对齐、`G76P` 池保留、IP 重算 CRC32、跨 SoC 防错板、外源数据防撞、`bootzpon` 门禁、卸载与回滚全链路仿真。

---

## 六、验证状态说明

- **已实机验证**：
  - `ZTE ZXHN G7615AV5`（`ZX279133` + SPI-NAND + `3m` 布局 + ZX279201 2.5G + 3×1G + 原厂 `U-Boot V3.0.6P1N14`）：单文件安装器刷写、按键/远程打断、自定义恢复 IP（`zwrtip`）、2.5G/1G 全网口 HTTP/DHCP/Telnet 与正常链式引导 Linux 全通过。
  - `ZTE ZXHN F7005MV3`（`ZX279133` + SPI-NAND + `3m` 布局 + 直连 2.5G + 3×1G）：单文件安装器刷写、WebUI Failsafe 恢复、网络与正常引导 Linux 全通过。
  - `Star SG350H`（`ZX279133` + 256 MiB Kioxia Denali 并行 NAND + `2m-512k` 布局 + `MDIO1 GPY211C@0x7` 2.5G + 3×1G）：单文件安装器刷写、`Reset` 键 / TTL 串口打断、2.5G LAN1 与千兆 LAN2~4 全通、`zwrtip`/WebUI 双槽更新持久化、PSCI Stage-2 捕获与正常引导 Linux 全通过。
- **已完成离线真实备份仿真、待更多真机反馈**：
  - `G7615 V1`（`ZX279132`）、`G7615 V2`、`F7615MV3`、`G7715V5` 及其他 `configs/zte_*_defconfig` 机型

欢迎先使用 `*_probe` 与 TTL 纯内存方式试跑并提交反馈！
