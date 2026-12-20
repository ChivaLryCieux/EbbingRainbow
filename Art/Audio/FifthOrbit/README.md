# 第五轨道的回信 · A Letter from the Fifth Orbit

《虹不我与》器乐主题曲。6/8 拍，主调式为 D 多利亚。开头的 D–A–C–B 像从 Oasis 发出的四音信号。独奏小提琴把它连成第一句，圆号在第五轨道回应。高潮前借用降 B 大和弦，回到明亮的 B 自然音，尾声只留下最初的信号。

| 文件 | 用途 |
| --- | --- |
| SW_FifthOrbit.wav | 96 小节，约 2 分 56 秒。完整收束，适合单次播放。 |
| SW_FifthOrbit_Loop.wav | 94 小节，约 2 分 51 秒。以开头的下拍替代末尾两小节的终止式，混响尾音已绕回开头。按整个文件循环。 |
| FifthOrbit.mid | 全曲的分轨 MIDI，含速度图和 14 个乐器轨。以实际音高记谱。揉弦、滑音、空间和动态音色由渲染脚本生成，MIDI 播放时由所选音源决定音色。 |

两个 WAV 都是 48 kHz、16 位立体声 PCM。`Lvl_Cosmos` 从 Oasis 开始播放[循环版 SoundWave](../../../Content/Audio/Music/SW_FifthOrbit_Loop.uasset)。进入圣匣后主题曲淡出并暂停，离开时续播。完整版供独立试听。

## 重新渲染

在工程根目录执行下列命令，会重写本目录的两份 WAV 和 MIDI。

```powershell
uv run --no-project --with numpy --with scipy --with mido python Scripts/Audio/generate_fifth_orbit.py
```

重新渲染后，在编辑器已打开的情况下执行 `python -m steeragents py (Resolve-Path Scripts/Audio/import_fifth_orbit.py).Path` 更新游戏资产。

[乐谱与配器](../../../Scripts/Audio/fifth_orbit_score.py)定义旋律、和声、节拍和 MIDI 导出。[渲染器](../../../Scripts/Audio/generate_fifth_orbit.py)用数学合成产生弦乐、铜管、琴键、玻璃泛音、打击乐及混响。没有使用外部录音、采样库、外部 MIDI 或神经音频生成模型。
