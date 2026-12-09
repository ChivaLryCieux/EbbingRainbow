# 🎵 程序化神性配乐系统（`Audio/ERSacredMusicSubsystem`）

> 归属《虹不我与》。通用规范（UI 美学、路径约定、构建命令）见根目录 `README.md` 与 `AGENTS.md`。

围绕**「绝境北地 / Control / Blackshard：静谧、庄严、有神性」**的整体基调，工程实装了一套**100% 商业合规**的原创程序化背景音乐与动态混音系统。

## 1. 商业合规与原创合成管线

- **零第三方版权与零 AI 生成**：不使用任何第三方录音、Sample Pack、外部 MIDI 或 AI 音频模型（无需 Steam AI 内容披露）。所有音频均由 `Scripts/Audio/generate_sacred_music.py`（固定种子 `SEED = 20261202`，`48 kHz / 16-bit PCM` 立体声）通过确定性数学声学 DSP 模型合成，溯源与版权说明见 [Content/Audio/Music/PROVENANCE.md](../Content/Audio/Music/PROVENANCE.md)。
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
  - **`Lvl_Hall`（大厅）**：保留管风琴与冷色铺底，关闭风声与紧张层，以 26–55s 大留白随机飘过圣咏与泛音；
  - **`Lvl_Recycle`（回收山谷）**：开启松林风声与基底，开局约 `4.5s` 送出首段圣咏；物资入库触发泛音点缀（`12s` 冷却）；`35m` 内有敌方无人机逼近时平滑推起 `Threat_Layer` 并轻压圣咏人声；最后 `25s`（或 `45%` 时长）推起 `Extract_Pulse`；结算时淡出紧张层并鸣响收尾钟声；
  - **`Lvl_Legion` / `Lvl_Route` / 竞技场**：自动切换静谧基底，自然地形关卡叠加轻量户外风声。

### 重建、导入与控制台指令

- 重新合成 WAV：`uv run --no-project --with numpy --with scipy python Scripts/Audio/generate_sacred_music.py`
- 无头导入 `.uasset`：`& "$UE\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$PWD\EbbingRainbow.uproject" -ExecutePythonScript="$PWD\Scripts\import_sacred_music.py" -nop4 -unattended -nosplash`
- 运行时 CVar：`ER.Music.Volume`（默认 `0.75`）、`ER.Music.Mute`（`0/1`）
- 非 Shipping 调试命令：`ER.Music.Status`、`ER.Music.TriggerPhrase`、`ER.Music.TriggerHarmonic`、`ER.Music.SetThreat <0..1|-1>`、`ER.Music.SetExtract <0..1|-1>`
