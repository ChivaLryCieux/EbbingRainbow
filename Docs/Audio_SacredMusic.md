# 🎵 程序化神性配乐系统（`Audio/ERSacredMusicSubsystem`）

> 归属《虹不我与》。通用约束见根目录 `AGENTS.md`，路径、构建与自动化命令见[开发与自动化](Development.md)。

轨道探索使用器乐主题曲[《第五轨道的回信》](../Art/Audio/FifthOrbit/README.md)，圣匣内部使用下列 10 条神性配乐音轨。两套配乐共用音乐子系统。

## 1. 商业合规与原创合成管线

- 10 条神性配乐由 `Scripts/Audio/generate_sacred_music.py`（固定种子 `SEED = 20261202`，`48 kHz / 16-bit PCM` 立体声）通过数学声学 DSP 模型合成，不使用第三方录音、采样库、外部 MIDI 或 AI 音频模型。详见[制作记录](../Content/Audio/Music/PROVENANCE.md)。
- **统一调性与无缝混音**：10 条音轨全部统一在 **D Dorian** 调式下，内置立体声教堂卷积混响（`RT60 ≈ 4.5s / 6.5s`）；4 条循环层采用圆周卷积卷绕（Wrap-around）确保零爆音无缝循环，6 条点缀层以超长留白稀疏叠加。

## 2. 音色三件套与 10 条音频层（`/Game/Audio/Music/`）

| 资产名 | 类型 | 时长 | 音色与作用 |
|---|---|---:|---|
| `SW_Sacred_Drone_Base` | 无缝循环 | 48s | 16'/8'/4' 管风琴低音叠合冷色模拟合成器铺底 |
| `SW_Sacred_Wind_North` | 无缝循环 | 36s | 北地雪线松林风声（三频段慢速共振调制） |
| `SW_Sacred_Threat_Layer` | 无缝循环 | 24s | *Control* 式低音弦乐震音与紧张度脉动（无鼓点） |
| `SW_Sacred_Extract_Pulse` | 无缝循环 | 16s | 撤离倒计时每 2s 一声远方圣所钟声 + 管风琴渐强 |
| `SW_Sacred_Choir_Phrase_01..04` | 稀疏点缀 | 18–20s | 6 声部共振峰无词圣咏（Oo ↔ Oh/Ah 元音渐变）与独奏大提琴挽歌 |
| `SW_Sacred_Harmonics_01..02` | 稀疏点缀 | 15s | 高空弓拉玻璃/金属泛音与远方小三度圣所钟声 |

## 3. 运行时情景联动与调试命令

- **核心实现**：`UERSacredMusicSubsystem`（`UTickableWorldSubsystem`）通过 `UERAssetCatalog` 加载上述 10 条 `USoundWave`，维护 4 条 2D 持续音轨并执行平滑 `FInterpTo` 音量插值与播停滞回；`Config/DefaultGame.ini` 已将 `/Game/Audio/Music` 列入 `DirectoriesToAlwaysCook`。
- **自动情景适配**：
  - **`Lvl_Cosmos`** 额外加载循环音轨 `SW_FifthOrbit_Loop`。探索时，主题曲随威胁强度降低音量，暂停随机圣咏和泛音计时。`GetSanctum()` 返回室内遭遇后，主题曲淡出并暂停，恢复神性音层。回到泊位时，正在播放的点缀淡出，主题曲续播。若循环资产缺失或未开启循环，保留原神性配乐。可用 `ER.Music.Status` 查看 `loaded=11/11`、`fifthOrbit` 音量和 `playing` 状态。
  - **`Lvl_Sanctum` / `Lvl_Woodland`（圣匣 / 林地场景测试关卡）**：在 `Sanctum` 情景下结合试炼开启、无人机交战与终门进度实时插值混音，营造庄严空灵的圣殿声景与战斗张力；轨道圣匣内部沿用轨道关的音频宿主；
  - **`Lvl_Hall`（大厅场景测试关卡）**：保留管风琴与冷色铺底，关闭风声与紧张层，以 26–55s 大留白随机飘过圣咏与泛音；
  - **早期原型关卡适配（已归档：`Lvl_Recycle` / `Lvl_Legion` / `Lvl_Route`）**：保留对回收山谷松林风声/撤离脉动及战区静谧基底的兼容逻辑。

### 重建、导入与控制台指令

- 重新合成 WAV：`uv run --no-project --with numpy --with scipy python Scripts/Audio/generate_sacred_music.py`
- 无头导入 `.uasset`：`& "$UE\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$PWD\EbbingRainbow.uproject" -ExecutePythonScript="$PWD\Scripts\import_sacred_music.py" -nop4 -unattended -nosplash`
- 运行时 CVar：`ER.Music.Volume`（默认 `0.75`）、`ER.Music.Mute`（`0/1`）
- 非 Shipping 调试命令：`ER.Music.Status`、`ER.Music.TriggerPhrase`、`ER.Music.TriggerHarmonic`、`ER.Music.SetThreat <0..1|-1>`、`ER.Music.SetExtract <0..1|-1>`
