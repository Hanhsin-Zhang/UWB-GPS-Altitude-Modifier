# UWB-GPS Altitude Modifier (STM32 Bluepill)

[English Version](README_en.md) | [中文版](README.md)

本项目基于 STM32 Bluepill 和 Arduino (STM32duino) 框架，主要用于接收和解码 Nooploop UWB 定位模块的 NMEA GPS 信息，将其高度数据（Z轴）取负值后，重新计算校验和并发布给飞控（PX4）。

代码采用非阻塞式状态机设计，实现了数据接收与处理的解耦，能够有效避免高刷新率下的串口数据丢失。

---

## 1. 硬件接线 (Hardware Wiring)

*   **主控芯片**: STM32F103C8T6 (Bluepill)
*   **通信串口1 (Serial1)**: 与 UWB 模块及飞控通信（波特率 `57600`）
    *   **PA10 (RX)**: 连接 Nooploop UWB 模块的 `TX`（接收原始 GPS 数据）
    *   **PA9 (TX)**: 连接 PX4 飞控的 `GPS RX`（发送修改后的 GPS 数据）
*   **调试串口2 (Serial2)**: 用于连接电脑查看运行状态（波特率 `115200`）
    *   **PA2 (TX)**: 连接 USB-TTL 模块的 `RX`
    *   **PA3 (RX)**: 连接 USB-TTL 模块的 `TX`（可选）
*   **共地 (GND)**: 确保 STM32、UWB 模块、飞控以及 USB-TTL 模块的 GND 相互连接。

---

## 2. 环境配置 (Environment Configuration)

本项目基于 Arduino IDE 进行开发，需要安装 STM32 的支持包：

1.  **安装 Arduino IDE**: 建议使用较新版本。
2.  **添加 STM32duino 开发板**:
    *   打开 Arduino IDE -> 文件 (File) -> 首选项 (Preferences)。
    *   在“附加开发板管理器网址”中添加: `https://github.com/stm32duino/BoardManagerFiles/raw/main/package_stmicroelectronics_index.json`
3.  **安装核心库**:
    *   打开 工具 (Tools) -> 开发板 (Board) -> 开发板管理器 (Boards Manager)。
    *   搜索 `STM32 MCU based boards` (由 STMicroelectronics 提供) 并安装。
4.  **编译设置**:
    *   开发板 (Board): `Generic STM32F1 series`
    *   型号 (Board part number): `BluePill F103C8`
    *   上传方式 (Upload method): 根据你使用的烧录工具选择，如 `STM32CubeProgrammer (Serial)` 或 `STLink`。

---

## 3. PX4 飞控配置 (PX4 Configuration)

在使用带有磁罗盘的无人机时，为了使飞控能正常地使用 UWB 的位置数据，需在 QGroundControl (QGC) 地面站中特别注意以下配置：

1.  **UWB 基站的摆放与朝向**
    *   请确保将 UWB 坐标系的**北**与实际物理世界的**真北**方向大致对齐。
    *   **原因**: 飞控会同时参考磁罗盘航向和 GPS（UWB）的运动轨迹。如果 UWB 坐标系的北向与真北差异过大，当无人机移动时，罗盘检测到的运动方向与 UWB 反馈的位置位移方向会产生冲突，导致 EKF 报错（如 Velocity/Position innovation 异常）。
2.  **禁用 EKF 的 GPS 速度融合**
    *   **配置**: 在参数表中搜索 `EKF2_GPS_CTRL` (较老固件版本为 `EKF2_AID_MASK`)。
    *   **操作**: 取消勾选或禁用 **GPS velocity** (GPS 速度融合) 选项，仅保留位置融合。
    *   **原因**: 我们在此流程中只对 UWB 传出的位置项（高度）和速度项做了调整或透传，为了防止 UWB 本身计算的瞬时速度误差影响飞控姿态估计，禁用速度融合能让系统跑得更稳定。

---

## 4. 核心代码说明

*   `readGpsData()`: 非阻塞串口读取函数。逐字符读取 UWB 发来的数据，识别 `$` 和 `\n`，提取完整的 NMEA 语句并存入 `nmeaSentence` 缓冲区。
*   `processNmeaSentence()`: 负责 NMEA 语句解析。若识别到 `$GPGGA`，则提取其中的高度值 $h_1$，应用公式 $h_2 = (a \times h_1) + b$（当前代码中 $a=-1.0, b=0$ 即取负值），将新高度字符串替换回原句，重新计算校验和后发送给飞控。其他非 GPGGA 语句则直接原文透传。
