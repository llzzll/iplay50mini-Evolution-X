# iPlay 50 mini Pro · Evolution X

适配酷比魔方 **T811M** 的非官方移植。当前可追溯的安装版本为 **Evolution X 12.5 r31b**，Android 17，Linux 6.18.39，arm64 4 KiB，1920 × 1200，60 Hz，280 dpi。

**这里只发布源代码、构建脚本、公开验签材料和校验清单。** 不提供 ROM、更新 ZIP、原厂固件、预编译内核、应用、私钥或工具链。GitHub 的 Download ZIP 是源码压缩包，不能交给系统更新器。

| 我想做什么 | 从哪里开始 |
| --- | --- |
| 编译 Android、内核模块或启动程序 | [编译与打包](docs/BUILD.md) |
| 从已有全量包还原并核对镜像 | [镜像还原](docs/BUILD.md#还原发布镜像) |
| 从原厂系统迁移 | [首刷条件、命令和恢复](docs/FLASH.md) |
| 判断哪些结果经过验证 | [验证范围](docs/STATUS.md) |

> **首刷有数据丢失和无法启动的风险。** 仅限 T811M 国际版 V1.0 20260302 对应的底包。T811MAN-V2、非 Pro 机型及其他底包请停止。r31b 全量更新包仍依赖已有引导链。首次写入 A 槽不会自动初始化 B 槽。

## 源码结构

- [device/alldocube/T811M](device/alldocube/T811M) 包含设备树、显示覆盖层、分区配置、提取清单和固定版本的 Android manifest。
- [patches/android.patch](patches/android.patch) 覆盖 25 个文件，涉及输入与合成时序、进程冻结、传感器和待机策略、系统设置、Updater 与更新验签。
- [kernel](kernel) 包含板级驱动、上游差异、外部模块、早期 init 和 ABI 核验脚本。legacy 目录中的驱动用于本次 6.18 移植。
- [ota](ota) 包含 Virtual A/B 全量和增量打包器、独立验签脚本、分区及镜像摘要。支持 Evolution X 原生本地更新入口，未部署在线更新源。
- [scripts](scripts) 提供原厂包校验、Android 输入提取、补丁应用及只读 Fastboot 检查。

r32 是 r31b 上的可撤销待机参数实验，未生成独立 ROM。[r34 充电驱动](docs/BUILD.md#可选的-r34-充电驱动)与[应用宝预置](device/alldocube/T811M/prebuilt/TencentAppStore/README.md)均为独立选项。原 r31b 的镜像和更新摘要不变。若实机改过 boot，更新前要核对实际源分区。

## 来源与许可

Android 各项目来源和提交见 [source-manifest.xml](device/alldocube/T811M/source-manifest.xml)。设备树保留 LineageOS 原始署名。内核设备支持基于 [iKKO MindOne 的 MT6789 移植](https://github.com/iasnezhkov/android_kernel_ikko_mindone/tree/c74343b5a114ceadf0ab6c3eb07b6c229e309156)，配合 [Android Common Kernel](https://android.googlesource.com/kernel/common/+/17b650a4e41bcd55cf8ae2502bf4cb410fd0452c) 的 GKI。内核许可见 [COPYING](kernel/COPYING) 及 [LICENSES](kernel/LICENSES)。各文件沿用其原有版权声明、SPDX 标识和适用许可。OTA 的两个 Python protobuf 绑定分别来自 Android 的 update_metadata.proto 和 ota_metadata.proto。第三方闭源组件需自行合法取得。
