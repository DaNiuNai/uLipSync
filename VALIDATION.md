# 验证记录

验证日期：2026-09-19。环境：Windows 11、Unreal Engine **5.8.2 / CL 56702186**、Visual Studio 14.50、Windows SDK 10.0.22621.0。

## 构建

| 检查 | 结果 |
|---|---|
| UETestEditor Win64 Development | 通过 |
| 独立 HostProject：UnrealEditor Win64 Development | 通过 |
| 独立 HostProject：UnrealGame Win64 Development | 通过 |
| 独立 HostProject：UnrealGame Win64 Shipping | 通过 |
| UAT BuildPlugin，`-StrictIncludes` | 通过，退出码 0 |
| ULipSyncImportSamples commandlet | 通过，3 个 Profile 资产，0 错误、0 警告 |

独立构建关闭了 PCH、Shared PCH 和 Unity Build，验证插件模块自己的头文件及依赖完整性。此检查为插件构建打包，不等于完整游戏的 Cook/部署验证。

## 自动化

最终自动化进程正常退出（退出码 0），**10 项通过，0 失败，0 测试警告**。报告生成时间：2026-09-19 16:11:23（UTC+8）。

| 测试 | 覆盖 |
|---|---|
| Analysis.ClassificationAndStandardization | L1/L2/余弦分类、重复音素合并、零方差保护 |
| Analysis.UnityReference | 独立 NumPy 基准：16/44.1/48 kHz，12 维 MFCC、RMS、静音 |
| Audio.CallbackLifetimeAndPlayback | Source Buffer Listener、异步结果、停止后的延迟回调、烘焙定位和暂停 |
| Baking.AnimationCurves | 有效骨架的曲线导出、Morph 元数据、结束归零、空骨架拒绝 |
| Baking.ImportedSoundAndCalibration | SoundWave PCM16 提取、音频区间校准、离线烘焙 |
| Baking.PCMAndPlaybackBounds | 44.1 kHz 时间步进、尾帧、越界静音、按音素名插值、无效输入保留原数据 |
| Driver.SmoothingAndSilence | 混合权重、平滑闭口和重置 |
| Profile.ImportCalibrationValidation | 原版 12 模板 Profile 导入、JSON 往返、失败原子性、历史窗口和参数检查 |
| Sequencer.OffsetRateLoop | 起始偏移、播放速度、循环、左裁剪 |
| Sequencer.PlayerIntegration | 真实 LevelSequencePlayer 求值、绑定 Actor、恢复输入控制 |

数值基准容差：MFCC 每系数绝对误差 < 0.04，RMS 绝对误差 < 0.000001。Python 基准使用 NumPy FFT，对应上游 Unity 算法的有效输入行为；不是在 Unity/Burst 中运行的二进制逐位一致性测试。

## 产物位置

- 项目插件：`D:\Epic\Project\UETest\Plugins\uLipSync`
- 独立插件包：`D:\Epic\Project\UETest\Saved\ULipSyncPackage_20260919`
- 自动化报告：`D:\Epic\Project\UETest\Saved\ULipSyncTests\index.json`
- 自动化日志：`D:\Epic\Project\UETest\Saved\Logs\ULipSyncAutomation.log`
- 打包日志：`D:\Epic\Project\UETest\Saved\Logs\ULipSyncBuildPlugin.log`
- 资产导入日志：`D:\Epic\Project\UETest\Saved\Logs\ULipSyncImportSamples.log`

Unity 源仓库保持未修改。迁移保留原 MIT 许可及三份原版 Profile。

## 尚需项目现场验证

未录制用户的真实麦克风，未用用户角色进行可视化口型验收；具体模型 Morph Target、音频设备权限、声画延迟和最终游戏 Cook 需要结合实际项目确认。麦克风后端和角色驱动已经实现；音频测试使用受控 PCM 经监听器输入，未声称覆盖物理音频设备。

当前构建验证平台为 Win64。Unity 专有 WebGL 音频补丁、UniVRM 导入器、UnityChan 模型和语音资产不属于这个 UE Win64 插件的移植产物。
