# Win顺 智能网络（`libo0118.net`）

基于 **C++20 / Qt 6.12 QML**、**Mihomo Meta (`v1.19.35`)** 与 **EasyTier (`v2.7.1`)** 构建的 Win顺 双引擎融合网络插件。将代理（L1/L2/L3 自适应）与异地组网（独立子进程隔离）合二为一，共享同一套物理网络探测与场景引擎，实现零冲突路由自动同步与极致待机内存控制。

## 核心架构与特性

- **双独立子进程架构**：
  - `NetPlugin.exe`：常驻轻量 UI 与场景编排壳体（支持单页 `Loader` 按需加载与关闭 1.5s 释放 QML 引擎）。
  - `mihomo.exe`：通过 Windows Job Object 托管，支持 `GOMEMLIMIT=40MiB`（L2 接力 25MiB）、`geodata-loader: memconservative` 与 `unified-delay / tcp-concurrent`。
  - `EasyTierWorker.exe`：独立零 GUI 控制台子进程承载 `easytier_ffi.dll`；在家里/公司旁路由待机时彻底退出进程，内存归 **0 MB**！
- **统一智能场景引擎（家里 / 公司 / 信任内网 / 外出）**：
  - 通过物理网卡 `IP_UNICAST_IF` 绕过虚拟网卡探测旁路由锚点与可选信任网关 MAC / Wi-Fi SSID：
  - **L1 透明旁路由网关**：代理与 EasyTier 均进入待机（零额外占用）。
  - **L2 同网段旁路由**：代理按策略启用轻量 TUN 接力或系统代理，EasyTier 自动待机。
  - **外部网络（L3）**：同时拉起 Mihomo 全量 TUN 与已启用的 EasyTier 组网，并自动将 EasyTier 虚拟网段与子网代理网段实时注入 Mihomo 排除路由与直连规则，彻底杜绝双 TUN 路由环回与 DNS 劫持冲突。
- **FlClash 同源双主题色 UI**：
  - 4 级无描边近灰阶梯 + D3D11 ClearType 原生锐利字体 + GPU 曲线矢量图标；
  - 海洋蓝代表代理（`#1D68F5` / `#4E8CFF`），翡翠青代表 EasyTier 组网（`#0D9488` / `#2DD4BF`），支持 `net` / `px` / `et` 三命令联合搜索与 WireGuard VPN Portal。
- **旧插件一键无损迁移**：自动检测同级 `libo0118.mihomo.data` 与 `libo0118.easytier.data`，一键导入订阅、旁路由 `apiSecret`、EasyTier 组网实例及信任锚点/MAC/SSID。

## 关键字与快捷操作

- `net` / `network` / `智能网络`：查看当前统一场景、协同状态、快速切换全局覆写或打开仪表盘；
- `px` / `mihomo` / `proxy` / `clash` / `代理`：快速切换代理出站模式（Rule / Global / Direct）与代理组节点；
- `et` / `easytier` / `组网` / `异地组网` / `vpn` / `mesh`：快速启停 EasyTier 组网实例或查看节点状态。
- 快捷键：`Enter` 执行选中操作，`Shift+Enter` 打开独立控制面板。

## 权限与安全说明

运行在 `"sandbox": "normal"` 模式，申请 `ui`、`elevated`（Wintun 创建）、`processes`（子进程托管）、`network`、`network:listen`、`notifications` 与 `system:settings`（系统代理读写）。声明 `"qt": "host"` 与 `"qtVersion": "6.12.0"`，安装包不含任何 `Qt6*.dll`、`qt.conf`、`platforms/` 或外部 `qml/` 文件。

## CI 构建与本地安装

`.github/workflows/build.yml` 在 `windows-2022` 上自动校验清单、安装 Qt 6.12.0 SDK、拉取 `mihomo.exe` 与 EasyTier `v2.7.1` FFI/驱动、编译 `NetPlugin.exe` + `EasyTierWorker.exe` + `net_tests.exe`、运行单元测试与双子进程 E2E 测试，并打包纯净的 `libo0118.net-1.0.0.wsplugin`。

```powershell
ws plugin install .\dist\libo0118.net-1.0.0.wsplugin
ws plugin enable libo0118.net
```

## 开源协议

基于 **MIT License** 开源，详见 [LICENSE](LICENSE)。
