# AudioBroadcaster

AudioBroadcaster 是一个基于 ESP32-S31 的实时音频广播项目。它通过麦克风采集音频，并将音频实时编码为 LC3 后，利用 Bluetooth LE Audio 与 Auracast 广播技术发送给附近的接收设备。该项目适合用于导游讲解、演讲广播、会议音频分发、博物馆讲解、培训现场讲解以及其他需要一人发声、多人收听的场景。

这个项目将一个低成本的 ESP32 开发板转变为一个现场无线音频发射器，可以向支持 Auracast 的蓝牙接收设备（如 Bluetooth LE Audio 耳机、接收器等）实时广播语音。

## 项目定位

从产品角度看，这个项目可以被描述为：

- Auracast 实时音频广播器
- Bluetooth LE Audio 麦克风发射器
- 无线导游讲解广播设备
- 演讲与现场广播发射器
- ESP32 实时音频分发模块

## 设计目标

传统的现场音频分发往往依赖有线音频、扩音设备或专有无线方案。AudioBroadcaster 试图通过开放的蓝牙 LE Audio 和 Auracast 技术，实现以下价值：

- 一人发声，多人收听
- 不需要繁重的有线布线
- 适合现场讲解与导览
- 适合会议、培训、展馆和公共场景
- 便于在低成本嵌入式平台上进行原型开发和实验

## 核心功能

- 基于 ESP32-S31 的硬件平台
- 麦克风音频采集
- 实时音频处理与 LC3 编码
- Auracast 广播源实现
- 低延迟的实时音频发送
- 支持现场讲解、演讲与广播场景
- 可结合 SD 卡录音和本地音频文件处理
- 兼容 ESP-IDF 开发流程

## 典型应用场景

### 1. 导游讲解 / 旅游导览

导游通过麦克风讲话，游客使用蓝牙耳机收听音频，形成私密、便捷、无须有线连接的导览体验。

### 2. 会议、讲座与演讲

演讲者可将声音实时广播给听众，适合中小型场地、课堂和研讨会使用。

### 3. 博物馆 / 展馆 / 现场解说

适合以游客移动路线为中心的讲解场景，能够在不同展区之间提供高灵活性的广播解说。

### 4. 培训与现场 briefing

培训师、指导员或主持人可以通过无线音频广播同步给多个听众传递语音内容。

### 5. 公共广播与通知

适用于局部区域广播、活动通知、紧急语音广播和简易现场扩音场景。

## 技术架构

该项目组合了以下关键技术模块：

- ESP32-S31 主控
- 蓝牙 LE Audio / Auracast 广播源支持
- LC3 音频编码
- 麦克风输入与音频采集链路
- ES8389 音频编解码器支持
- SD 卡存储接口
- 实时调度与广播发送逻辑

实际运行时，固件会完成以下处理：

1. 采集麦克风输入音频
2. 处理立体声或单声道 PCM 数据
3. 转成单通道音频并进行 LC3 编码
4. 将编码后音频送入 Auracast 广播管线
5. 广播给附近的受众设备

## 搜索友好的关键词

如果你希望这个仓库更容易在 GitHub 中被检索到，建议包含这些关键词：

- ESP32 Auracast
- Bluetooth LE Audio
- Auracast broadcaster
- LC3 audio
- microphone transmitter
- wireless guided tour audio
- live audio broadcast
- ESP32 audio transmitter
- BLE audio broadcast
- Bluetooth audio streaming
- speech broadcast device
- museum audio guide
- lecture audio transmitter

## 硬件环境

本项目面向 ESP32-S31 开发板，并结合了典型的嵌入式音频外设：

- 麦克风输入链路
- I2S 音频接口
- ES8389 音频编解码芯片
- SD 卡存储
- LED 和板载控制逻辑
- 录音 / 回放 / 广播相关功能逻辑

## 项目结构

- `main/`：主程序和应用逻辑
- `components/`：项目组件与平台相关代码
- `build/`：编译生成文件
- `sdkconfig` / `sdkconfig.defaults`：ESP-IDF 配置
- `partitions-16MiB.csv`：Flash 分区配置

## 编译与使用

本项目使用 ESP-IDF 工具链进行构建，典型流程如下：

```bash
idf.py set-target esp32s31
idf.py reconfigure
idf.py build
idf.py flash monitor
```

具体的构建配置依赖板卡版本和目标使用场景，但整体设计目标是让 ESP32-S31 在支持的音频外设和 Bluetooth LE Audio 功能开启后即可直接运行。

## 重要说明

这是一个原型开发与实验项目，用于展示如何在 ESP32 平台上实现 Auracast 实时广播发射器。它适合用于技术研究、产品原型开发和教育演示场景。若要用于实际量产或正式商用，建议在目标市场、硬件环境和接收设备兼容性方面再做更深入的验证和合规评估。

## 总结

AudioBroadcaster 是一个基于 ESP32 与 Auracast 的低成本实时音频广播方案，特别适合导游讲解、展馆解说、演讲、培训和现场广播等场景。它体现了“单人发声、多人收听”的新型无线音频分发理念。

如果需要更简洁的产品表述，可以用下面这句话：

> AudioBroadcaster 是一款基于 ESP32 与 Auracast 的实时麦克风广播发射器，适用于导游、讲座、展馆讲解和现场语音广播。
