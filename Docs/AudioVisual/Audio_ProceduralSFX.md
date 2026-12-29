# 程序化 DSP 音效底座（`Audio/ERProceduralAudioBase`）

> 归属《虹不我与》。通用约束见根目录 [AGENTS.md](../../AGENTS.md)，神性配乐与主题曲见[程序化神性配乐](Audio_SacredMusic.md)，源码边界见[架构与源码地图](../Engineering/Architecture.md)。

本作全部实时战斗、武器、交互与轨道飞船音效均**零外部音频采样资产依赖**，由 C++ 程序化 DSP（Digital Signal Processing，数字信号处理）在游戏世界启动时一次预合成 44.1 kHz / 16-bit PCM 波形，进程级缓存并池化复用 `USoundWaveProcedural`，在保持统一声学美学（粗野主义混凝土空间 + 厚重科幻机械与能量质感）的同时消除切图重合成与战斗期 GC 抖动。

## 1. 分层架构与运行时生命周期

```mermaid
flowchart TB
    Base["UERProceduralAudioSubsystemBase (UWorldSubsystem)\nRBJ Biquad · WarmSaturate · BrutalistRoomTail · 版本化进程缓存 · 64槽 Wave 池"]
    Combat["USanctumAudioSubsystem (Audio/ERCombatAudio)\n6 类武器轮循开火 · 换弹/命中/着弹 · 无人机/圣匣/Boss/交互 SFX"]
    Orbital["UOrbitalAudioSubsystem (Orbital/OrbitalAudio)\n冷气推进器 · 磁力靴重力切换 · 船体撞击/刮擦 · 行星震爆"]
    Callers["武器 (ASanctumProjectileWeapon) · 弹丸 (ERProjectile) · 敌人/Boss · Skiff/喷气背包"]

    Callers --> Combat
    Callers --> Orbital
    Combat --> Base
    Orbital --> Base
```

| 机制 | 实现位置 | 作用 |
| :--- | :--- | :--- |
| **无头与静音守卫** | `UERProceduralAudioSubsystemBase::OnWorldBeginPlay` | 自动识别 `-nosound`、`-nullrhi` 或无音频设备环境，烟测零开销跳过合成与播放 |
| **版本化进程级 PCM 缓存** | `GetSharedWaveformCache()` + `GetSynthesisVersion()` | 同类子系统跨切图 / 多次 PIE 仅合成一次；Live Coding 提高版本号后下次 PIE 自动刷新缓存 |
| **64 槽零 GC 音频池** | `AcquirePooledWave()` / `ReclaimFinishedVoices()` | 复用 `USoundWaveProcedural` 实例并自动回收播完声部，避免连射期高频 `NewObject` |
| **按槽最小节流窗** | `LastPlayTime[Index]` + `MinIntervalSec` | 防止多弹丸散弹或同帧批量事件叠加炸耳（如 `BulletImpact` 55 ms、`HitMarker` 40 ms） |
| **2D / 3D 空间播放** | `PlayPCM2D` / `PlayPCMAtLocation` | 2D 关闭空间化用于第一人称枪声与 HUD 反馈；3D 使用球形 `NaturalSound` 衰减（4.5 m 满音量，54 m 滚降） |

## 2. DSP 合成原语库

`UERProceduralAudioSubsystemBase` 提供一套可组合的数学声学积木，供战斗与轨道子系统复用：

- **`FBiquad`（2 阶 RBJ 滤波器，Direct Form II Transposed）**：支持 `SetLowPass`、`SetHighPass`、`SetBandPass`、`SetPeakEQ`、`SetLowShelf`、`SetHighShelf`，支持每 16–32 采样动态扫频（用于枪口冲击波的截止频率快速下扫与充能共振峰抬升）。
- **`WarmSaturate(X, Drive, AsymBias)`**：非对称双曲正切软饱和。相比纯正弦或硬削波，适度偏置能同时引入偶次与奇次谐波，让 40–90 Hz 次低频在普通耳机与扬声器上也能听出扎实胸腔打击感。
- **`AddMechThud(...)`**：低中频非线性俯冲机械撞击（用于枪机回撞、磁匣卡扣、磁力靴锁紧与金属残骸撞击），替代易显得“清脆单薄”的高频纯正弦点击。
- **`ApplyBrutalistRoomTail(Buf, WetMix, DecaySec, DampHz)`**：4 路质数延迟早期反射（11–47 ms）+ 4 路低通阻尼梳状滤波器 + 2 级全通扩散器（Schroeder 混响），赋予枪声与爆炸厚重的粗野主义混凝土厅堂空间尾音。
- **`FinalizePCM`**：内置 22 Hz 2 阶 DC 隔直高通、末端短淡出防咔哒声与 `Tanh` 软限幅，输出 16-bit PCM 并追加 1024 采样零尾缓冲。

## 3. 六类武器开火声学体系与自动映射

玩家开火由 [`ASanctumProjectileWeapon::FireShot()`](../../Source/EbbingRainbow/Sanctum/Combat/SanctumProjectileWeapon.cpp) 统一触发，根据 [`DT_Weapons.csv`](../../Content/Weapons/Data/DT_Weapons.csv) 中的武器字段（`ProjectileStyle`、`PelletCount`、`Kind`、`ProjectileSpeed`、`Damage`）自动映射至 6 套 `EWeaponAudioProfile`，新枪入表即可自动获得匹配的厚重声学表现。

每发开火由 6 层独立塑形并混合：
1. **饱和次低频胸腔重击**（`34–158 Hz` 指数下扫 + 2/3 次谐波）
2. **低中频弹道肉感**（`275–420 Hz` 粉红化噪声带通 + 软饱和）
3. **独立中频枪声咬合**（`960–1380 Hz` 带通独立饱和，防止次低频压扁枪声清晰度）
4. **截止频率下扫的枪口冲击波**（起音瞬态果断，随后迅速转暗为厚重轰鸣，避免高频白噪嘶声）
5. **中低频金属腔体模态 + 延时枪机回撞**（无刺耳 2 kHz+ 纯正弦滴答）
6. **粗野主义混凝土空间尾音**（暗色调早期反射 + 扩散衰减）

| 声学分类（`EWeaponAudioProfile`） | 自动匹配规则 | 当前对应武器 | 轮循变体 | 时长与听感特征 |
| :--- | :--- | :--- | :---: | :--- |
| `AutoRifle`（`0`） | 默认步枪（`Kind=Rifle`） | 无天穹 `Rifle_1` | 3 变体 | 0.35s，紧凑沉稳的动能脉冲连射 |
| `HeavyPistol`（`1`） | 单发手枪（`Kind=Pistol`） | 维护手枪、`Oasis_Sluice` | 2 变体 | 0.37s，厚重带金属套筒回撞的手炮质感 |
| `ScatterCannon`（`2`） | `PelletCount >= 5` | 错层 `Caldera_Fault`、香炉 `Fifth_Censer` | 2 变体 | 0.52s，双层错时重击 + 宽阔低频散射轰鸣 |
| `RailPrecision`（`3`） | 单发长枪（`Kind=LongGun`） | 缺口 `Glacier_Lacuna`、晷针 `Fifth_Gnomon` | 2 变体 | 0.56s，D3 电磁导轨谐振 + 超音速冲击波 |
| `BurstCarbine`（`4`） | `2 <= PelletCount <= 4` | 辐条 `Meridian_Spoke`、回声框 `Fifth_Echo` | 2 变体 | 0.38s，A2 腔体谐振 + 高密度齐射吐息 |
| `CrescentPlasma`（`5`） | `ProjectileStyle=Crescent` | 夕祷 `Fifth_Vesper` | 3 变体 | 0.32s，D 多利亚低频核 + 温暖 FM 弧光浆波 |

配套联动：
- **换弹音高分级**：`RifleReloadStart`（磁锁释放 + 金属滑轨 + 气动泄压）与 `RifleReloadDone`（弹匣落位 + 枪栓闭锁 + 低音域 D4 磁锁确认）随武器类型自动按重量调节音高（手枪 `1.07`、步枪 `1.0`、重型长枪 `0.86`）。
- **着弹空间反馈**：[`ERProjectile.cpp`](../../Source/EbbingRainbow/Campaign/Combat/ERProjectile.cpp) 在玩家弹丸命中墙体与场景表面时播放 3D `BulletImpact`（55 ms 节流，散弹自动合束为单次厚重着弹）。

## 4. 战斗、交互与轨道声效清单

- **`USanctumAudioSubsystem`**（[`ERCombatAudio.h`](../../Source/EbbingRainbow/Audio/ERCombatAudio.h) / [`.cpp`](../../Source/EbbingRainbow/Audio/ERCombatAudio.cpp)）：覆盖 6 类武器开火变体、换弹起止、克制不刺耳的 `HitMarker`、`BulletImpact`、无人机锁定/充能/等离子开火/撞击/失速/炸毁、圣匣浮印充能/发射/碎裂、共鸣环预警/震爆、玩家受击、D 多利亚调性钥匙/藏品/银树治疗与教堂级开门/胜利共鸣。
- **`UOrbitalAudioSubsystem`**（[`OrbitalAudio.h`](../../Source/EbbingRainbow/Orbital/Mode/OrbitalAudio.h) / [`.cpp`](../../Source/EbbingRainbow/Orbital/Mode/OrbitalAudio.cpp)）：覆盖双频段冷气 RCS 推进器（`Thruster`）、磁力靴吸附/脱离（`GravityEnter` / `GravityExit`）、三模态金属船体撞击（`HullImpact`）、气动投弹（`BombThrow`）、行星板块低频轰鸣与震爆（`SeismicRumble` / `PlanetaryDetonation`）以及 3 组粘滑金属刮擦颗粒（`SkidA..C`）。

## 5. 调试、试听与扩展约定

- **PIE 调试控制台命令**（非 Shipping，均隔离于 `#if !UE_BUILD_SHIPPING`）：
  - `ER.Audio.TestWeapon <0..5> [pitch]`：在当前 PIE 世界直接试听 6 类武器开火（`0=AutoRifle`、`1=HeavyPistol`、`2=ScatterCannon`、`3=RailPrecision`、`4=BurstCarbine`、`5=CrescentPlasma`）。
  - `ER.Audio.Resynth`：强制重新合成全部战斗波形，并在日志输出每条音效的时长、峰值、RMS 与低/中/高频段能量占比（`<320 Hz` / `320 Hz–2.8 kHz` / `>2.8 kHz`），用于量化检查是否过脆、过闷或削波。
- **调参工作流**：调整 `SynthesizeAll()` 参数并递增对应子系统的 `GetSynthesisVersion()`，即可通过 Live Coding 在 PIE 中即时听感迭代；确认定版后执行收尾全量构建并跑 `Weapon` / `Input` / `view_smoke` 烟测。

---

## 6. 演进路线（已定案 · 素材筹备中）：商业采样 + UE5 MetaSounds 混合架构

> **当前状态**：架构方案已确认，**尚未落实代码与插件改动**，等待精选商用/免版税干声素材就位后开始接入。现行程序化 DSP 底座将永久保留作为零外部依赖兜底与无头烟测基线。

### 6.1 为什么升级为混合方案

纯代码 DSP 适合能量嗡鸣、UI 提示与氛围泛音，但在**实弹/重机械枪械、金属换弹、爆炸破片与物理着弹**上存在物理天花板——缺少真实拟音（Foley）的微观混沌颗粒、立体声真实空间脉冲响应（IR）以及音频师在 DAW 中精修的瞬态力度。升级为 **「商用高质量干声采样 + UE 5.9 原生 MetaSounds 动态分层与科幻合成」** 后：

- **商业实录采样**负责提供真实世界的机械枪机、瞬态裂爆、重低音弹道体、金属滑轨与真实空间尾音；
- **UE5 MetaSounds**（音频线程 48 kHz 采样级精度、原生免费、无需 Wwise/FMOD）负责多变体独立随机、动态参数调制以及每把枪专属的科幻合成层（如「夕祷」的 FM 紫光弧波、「晷针」的电磁导轨共振）；
- **优雅回退**：未来 `FERWeaponRow`（`DT_Weapons.csv`）与 `USanctumAudioSubsystem` 将增加可选 `TSoftObjectPtr<USoundBase>`（兼容 `USoundWave` 与 `UMetaSoundSource`）；有资产则走 MetaSound 播放并注入战斗参数，未配置则自动回退到当前程序化 DSP。

### 6.2 目标 MetaSound 母版与运行时参数约定

仅需维护 **1 套标准科幻武器母版图**（`MS_Weapon_Master`，采用 *Material + Material Instance* 式的 Preset 复用思路），每把武器只替换干声数组与少量参数：

| 轨 / 节点层 | 来源 | 作用 |
| :--- | :--- | :--- |
| **轨 1 · 机械枪机层（`Mech`）** | 商用干声（3–4 变体随机） | 0 ms 起音，提供枪机/扳机/电磁锁的近景实体手感 |
| **轨 2 · 瞬态弹道层（`Transient / Body`）** | 商用干声（3–4 变体随机） | 2 ms 采样级对齐，提供扎实胸腔冲击与裂爆核心 |
| **轨 3 · 科幻能量层（`SciFi Synth`）** | MetaSounds 实时 DSP | 按武器身份叠入 FM 弧光、电磁导轨或等离子脉冲 |
| **轨 4 · 余弹警示层（`LowAmmo`）** | 商用干声（1–2 变体） | `AmmoRatio < 0.25` 时线性渐入空仓金属回响 |
| **轨 5 · 独立空间尾音（`Tail`）** | 商用立体声尾音（室内/室外各 2–3 变体） | 由 `bIndoor` 在圣匣混凝土厅堂与开放空间之间切换，连射不糊尾 |

C++ 侧计划在播放时通过 `UAudioComponent` 注入的标准参数：
- `AmmoRatio`（`float`，`0.0..1.0`）：当前弹匣剩余比例
- `bIndoor`（`bool`）：是否处于圣匣/大厅等封闭混凝土室内
- `Heat` / `OrbitBoost`（`float`，`0.0..1.0`）：连射热度或活动件转速（驱动「夕祷」等武器音色爬升）
- `PitchScale`（`float`）：武器重量与微随机音高倍率

### 6.3 素材挑选与筹备清单（供找素材时对照）

优先挑选**干声（Dry / Construction Kit / Stems）**而非自带极重长混响的单一成品文件，便于 MetaSounds 自由组合和室内外切换。推荐来源：**Sonniss GDC Game Audio Bundle**（免费可商用、免署名）、**Epic *Lyra Starter Game***（UE 商业可用，含规范 MetaSound 参考）、**BOOM Library / SoundMorph / Fab / A Sound Effect** 商业科幻与武器素材包。

- **技术规格建议**：`48 kHz / 24-bit`（或 16-bit）无压缩 `.wav`；近景枪机/瞬态/主体层优先**单声道（Mono）干声**，空间尾音与大爆炸优先**立体声（Stereo）**；避免起音前留长静音段（须紧贴 0 ms 裁剪）。
- **计划存放路径**：原始 WAV 归档于 `Art/Audio/SFX/`，导入 UE 资产位于 `/Game/Audio/SFX/`（届时纳入 `Config/DefaultGame.ini` 的 `DirectoriesToAlwaysCook`）。

| 优先级 | 素材类别 | 建议变体数 | 挑选要点（贴合《虹不我与》厚重冷峻科幻基调） |
| :---: | :--- | :---: | :--- |
| **P0** | 步枪/动能核心瞬态（`Rifle_Punch` / `Body`） | 3–4 | 厚实低中频动能爆裂，不要细碎高频气枪声；干脆有劲 |
| **P0** | 机械枪机与击发件（`Mech_Bolt` / `Trigger`） | 3–4 | 重型金属枪栓、重型相机快门、气动/电磁锁咔哒（短促 <80 ms） |
| **P0** | 重型散弹/炮击低频核（`Shotgun_Boom`） | 2–3 | 给「错层」「香炉」用：饱满次低频冲击 + 宽厚气浪 |
| **P0** | 电磁导轨/狙击释放（`Rail_Discharge`） | 2–3 | 给「晷针」「缺口」用：金属电弧撕裂 + 沉重超音速裂响 |
| **P0** | 能量/等离子脉冲（`Plasma_Pulse`） | 3–4 | 给「夕祷」用：深沉磁流体/虚空波质感，避开老式激光“哔哔”声 |
| **P0** | 空间反射尾音（`Tail_Concrete` / `Tail_Open`） | 各 2–3 | **立体声**：巨构混凝土大厅尾音（圣匣）与开阔地/低沉远距尾音 |
| **P1** | 换弹拟音（`Reload_MagOut` / `MagIn` / `BoltRack`） | 各 2 | 真实重金属弹匣插拔、拉栓、气动泄压干声 |
| **P1** | 空仓警示 / 命中反馈 / 着弹（`LowAmmo` / `Hit` / `Impact`） | 各 2–3 | 克制清脆的金属空仓声、混凝土/金属弹着点溅射干声 |
| **P2** | 无人机武器/爆炸/飞船推进与撞击 | 按需 | 重型机械爆炸、金属碎裂、冷气喷口与船体低频撞击 |

> **最小闭环建议**：不必一次找齐全部 10 把枪的素材。先准备 **P0 中的 10–15 条核心干声**（步枪核心 + 机械枪机 + 1 组混凝土尾音 + 1 组能量脉冲），即可先跑通 `Rifle_1` 与 `Fifth_Vesper` 的 MetaSound 混合母版并实机对比听感。

