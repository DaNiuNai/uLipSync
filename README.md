# uLipSync for Unreal Engine 5.8

从本地 Unity uLipSync **3.1.5** 移植的 C++ 插件。上游提交：`060587907655235dba86dc7052d0b395c8ecd840`。原作者 hecomi，采用 MIT 许可，见 [LICENSE.md](LICENSE.md)。

已通过 UE 5.8.2 的编辑器构建、10 项自动化测试以及 Win64 Development/Shipping 独立插件构建。详细记录见 [VALIDATION.md](VALIDATION.md)。

## 安装与首次使用

插件位置：`UETest/Plugins/uLipSync`。项目已启用插件。新增原生模块后，请保存项目并重启 UE 编辑器；Live Coding 不能替代首次模块加载。

在内容浏览器启用“显示插件内容”，进入 `uLipSync Content/Profiles`，可使用三份随附原版 Profile。可在内容浏览器右键创建 **uLipSync Profile** 和 **uLipSync Baked Data**，也可在“数据资产”中选择对应类。

给角色添加两个组件：

1. **ULipSync**：负责音频分析和发布识别结果，设置 `Profile`。
2. **ULipSync Driver**：设置 `Source`、`Mesh`，在 `Mappings` 中填写音素到模型 Morph Target 的映射，例如 `A → mouth_a`。UE 权重范围为 0–1。

同一 Actor 上只有一组组件时，Driver 会自动查找 Source 和 SkeletalMeshComponent。运行时替换 Source 后可调用 `Bind Source`。映射名字必须与模型实际 Morph Target 名称一致；原版 Profile 的音素名可在资产中查看。

也可直接在关卡放置 **ULipSyncActor**：它已连接 Mesh、Voice、LipSync 和 Driver。填写模型、音频、Profile 和 Morph 映射后，勾选 `Play Voice On Begin Play` 即可在 PIE 运行；也可从蓝图调用 `Play Voice`。

## 功能对应

| Unity | UE |
|---|---|
| uLipSync / Job / Burst | ULipSyncComponent / C++ MFCC / ThreadPool |
| AudioSource / AudioSource Proxy | AudioComponent 的 Source Buffer Listener |
| 麦克风 | AudioCaptureCore，支持设备选择 |
| BlendShape | ULipSyncDriverComponent → SkeletalMesh Morph Target |
| Animator 参数 | Driver 的 `Weights` / `Get Weight`，供 Animation Blueprint 使用 |
| Texture / UV | 动态材质纹理、UV 向量参数 |
| Profile / JSON | DataAsset，兼容 Unity 原版 Profile JSON |
| 麦克风、音频片段校准 | 运行时 `Calibrate Phoneme` / Profile 编辑面板音频区间校准 |
| BakedData / BakedDataPlayer | DataAsset / `Play Baked`、暂停、定位、循环 |
| Timeline | 原生 uLipSync Sequencer 轨道、多片段和重叠淡入淡出 |
| AnimationClip Bake | 导出带 Morph Target 曲线的 AnimSequence |
| 批量烘焙 | 多选 Baked Data → 右键批量 Bake |
| 自定义事件 / 运行时 UI | 蓝图 `On Lip Sync Updated`、MFCC、音素比例和校准接口 |

Unity 的 WebGL 浏览器音频补丁不适用于 UE Win64。VRM 模型通过 UE 中已导入的 Morph Target 驱动；插件不包含 Unity 的 UniVRM 导入器、UnityChan 模型、音频或它们的第三方资源许可。Unity C#、场景、Prefab、AnimatorController 无法直接成为 UE 资产，需要使用上述 UE 接口接入。

## 音频输入

### 单个 AudioComponent

关闭 AudioComponent 的 **Auto Activate**。在 BeginPlay 按顺序执行：

`Start Audio Source(AudioComponent)` → 检查返回值 → `AudioComponent.Play`。

也可以在 ULipSync 组件上指定 `Audio Source`，保留 `Analyze Audio Source On Begin Play`，之后再主动播放 AudioComponent。必须在播放前设置监听器，UE 会在创建音源时复制监听器。对已经播放的音源调用 Start 会返回 false，`Last Error` 说明原因。

`Mute Output` 可在继续分析时静音。Stop Input 会停止分析，但正在播放的音源保存的静音设置会保持到本次播放结束；需要恢复声音时，停止并重新播放该 AudioComponent。音量可使用 UE 自身的音量接口调整。

### 麦克风

调用 `Get Microphone Devices` 获取设备列表，传索引给 `Start Microphone`，`-1` 为系统默认设备。Windows 必须允许桌面应用访问麦克风。麦克风不回放到扬声器。结束时调用 `Stop Input`；组件注销和 EndPlay 也会释放设备。

### 子混音、外部 PCM

`Start Submix` 接收明确的 SoundSubmix，不会自动监听整个主输出。`Submit PCM` 接收交错浮点 PCM、采样率和声道数，可接 TTS 或自定义解码器。蓝图 API 在游戏线程调用；插件音频回调仅写入共享缓冲，后台分析不访问 UObject。默认与 Unity 一致只分析第一声道。

一次仅启用一种自动输入源。分析频率默认 60 Hz。无新音频约 150 ms 后发布静音，Driver 随平滑参数回到闭口。

## 配置与校准

默认分析参数与上游一致：目标采样率 16000、窗口 1024、Mel 通道 30、12 个 MFCC 系数。Sample Count 必须为 64–8192 内的 2 次幂。L1、L2、CosineSimilarity 和标准化均可用；同名音素的多个参考模板会合并得分。

直接将 Unity 导出的 `.json` 拖入内容浏览器，或在 Profile 的 **uLipSync Tools** 中选择 **Import Unity JSON / Export Unity JSON**。导入失败时保留原配置。

只有 Unity `.asset` 文件时：

```powershell
uv run --with pyyaml .\Tools\convert_unity_profile.py 'D:\Unity\Project\uLipSync\Assets\uLipSync\Assets\Profiles\uLipSync-Profile-Sample.asset' '.\Profile.json'
```

音频校准：打开 Profile，在 **Calibration Sound** 选择导入的 SoundWave，填写音素数组索引、开始秒数、持续秒数，点击 **Calibrate from Sound**，保存 Profile。

麦克风校准：让被校准者持续发对应音素，在收到新结果时调用 `Calibrate Phoneme(Index)`，可在多个分析帧重复调用。历史窗口默认 16 组，静音不会被当成有效样本。需要长期保存运行时校准时，调用 `Export Json File`，再次启动时导入；打包程序不会自动写回 `.uasset`。

运行时修改 Profile 参数或替换 Profile 后调用 `Refresh Profile`。运行时需要隔离多个角色的校准时，先复制 Profile 对象，再赋给各个组件。

## 离线烘焙与播放

1. 创建 uLipSync Baked Data，选择 `Profile` 和导入的 `Sound`，设置帧率（默认 60）。
2. 点击 **Bake Sound** 并保存。导入音频通过 UE 的 PCM16 SoundWave 接口读取，不依赖运行时压缩音频解码。
3. 在 ULipSync 组件调用 `Play Baked(Data, Play Sound, Loop, Start Time)`。
4. 使用 `Seek Baked`、`Set Baked Paused`、`Stop Baked` 控制。烘焙数据也可直接 `Evaluate(Time)`。

运行时 PCM 可调用 BakedData 的 `Bake PCM`，结果留在内存中。离线烘焙是同步操作，长音频耗时取决于时长和采样参数。修改 Profile、Sound 或帧率后需重新烘焙。

烘焙帧使用精确的 `frame / fps` 时间采样，不以整数 `sampleRate / fps` 步进，因此 44.1 kHz 不会累计取整漂移。末尾保留插值端点；负时间及片段结束后返回静音。

## Sequencer

1. 将含 ULipSync 和 Driver 的角色加入 Level Sequence。
2. 角色轨道的 `+ Track` 选择 **uLipSync**，或将 Baked Data 拖到角色绑定上。
3. 选择口型 Section，在属性中设置 `Baked Data`。可调整 `Start Offset`、`Play Rate`、`Volume Multiplier`、`Loop`，支持拖动时间和片段重叠淡入淡出。
4. 添加 UE 原生 Audio Track，使用相同音频及开始时间。手工改口型片段的偏移/速度后，也要同步音轨参数。

编辑器蓝图函数 `ULipSyncEditorLibrary.Add To Sequence` 可一次添加角色绑定、口型片段和同步音频片段。普通 Baked Data 拖放只创建口型片段。

Sequencer 活跃时优先控制组件，编辑器拖动时间轴立即更新 Morph Target；离开片段时恢复先前结果和实时输入控制。

## 动画和材质

动画导出：Baked Data 的 **Animation Export** 中设置 Skeleton、Morph 映射、未使用的 `/Game/...` 资产路径、平滑和混合设置，然后点击 **Export Animation**。保存新 AnimSequence 和 Skeleton。口型曲线使用与实时 Driver 相同的 SmoothDamp，并在结束帧归零。导出不会覆盖已有包。

Animation Blueprint：在游戏线程的 `Blueprint Update Animation` 中取得 Driver，读取 `Get Weight(Phoneme)` 或 `Weights` 到动画蓝图变量，再供 AnimGraph 使用。不要在并行动画求值线程直接访问组件的可变 TMap。

材质口型：Driver 设置 `Texture Mesh`、材质索引及 `Textures`。材质需包含 `LipSyncTexture` 纹理参数和 `LipSyncUV` 向量参数；XY 为 UV 缩放，ZW 为偏移。将 UV 连接为 `TexCoord * XY + ZW`。静音恢复初始纹理和 UV。`Minimum Texture Duration` 减少快速切换。

## 构建与测试

```powershell
& 'D:\Epic\UE\UE_5.8\Engine\Build\BatchFiles\Build.bat' UETestEditor Win64 Development '-Project=D:\Epic\Project\UETest\UETest.uproject' -WaitMutex -NoHotReloadFromIDE
& 'D:\Epic\UE\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' 'D:\Epic\Project\UETest\UETest.uproject' -unattended -nop4 -nosplash -NullRHI '-ExecCmds=Automation RunTests ULipSync' '-TestExit=Automation Test Queue Empty' '-ReportExportPath=D:\Epic\Project\UETest\Saved\ULipSyncTests'
```

重新生成随附 `.uasset` Profile（跳过已有包）：

```powershell
& 'D:\Epic\UE\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' 'D:\Epic\Project\UETest\UETest.uproject' -run=ULipSyncImportSamples -unattended -NullRHI
```

`Tools/generate_reference.py` 使用独立 NumPy 实现原版算法生成回归基准。移植保留上游附加式 sinc FIR 和非整数降采样的向下取整行为，以兼容既有 Profile；FFT 改用迭代实现，增加静音、零方差和浮点下溢保护。低于目标采样率的输入按固定窗口扩展采样，建议输入至少为目标采样率。

实际角色口型效果取决于模型 Morph Target、说话人和 Profile 的匹配程度。自动化测试不替代真实麦克风、具体模型和最终声画延迟的现场验证。
