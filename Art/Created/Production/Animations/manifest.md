# AI 小镇 · 玩家劳作动画交付清单（Planting / Fishing）

> 角色动画子智能体交付 · 2026-12-26
> 写入仅限：`Art/Created/Production/Animations/` 与 `Tools/BlenderArt/Animations/`。**未改现有 Source / Content / Config / docs / 原 KayKit 包，未接 UE，未 commit。**

## 1. 结论速览

| 动作 | 最终选用/制作 | 规格 | 根运动 | 预览里实际能看到什么 | 可导入 raw |
| --- | --- | --- | --- | --- | --- |
| **Planting** | **原创真骨骼**「俯身插秧点种」（不使用原包片段） | 30 fps · 帧 0–90（91 帧键）· **3.000 s** · 可无缝 loop | **in-place**：root 全程静止（矩阵漂移 0）；仅 hips 有厘米级重心起伏 | 深俯身屈膝，左手持亮绿色秧苗束（预览道具）停在腰侧；右手手掌从腰前连续三次下探到脚前土面（右前 → 中前 → 偏左前），第 2 次最深；躯干前倾 56.0°↔77.6°，臀部高度 5.80 cm 行程，右掌高度 0.700→0.211 m（48.8 cm 行程），两膝内角从静立 12.2° 屈至最大 95.4°/92.0°；回落、换重心后周而复始 | `raw/Planting.fbx`（推荐）、`raw/Planting.glb` |
| **Fishing** | **原创真骨骼**「双手持竿：上举后引 → 前甩 → 两次提竿收线 → 复位」（原包无专用钓鱼动作） | 同上：30 fps · 帧 0–90 · **3.000 s** · 可无缝 loop | **in-place**：root 静止；hips x/y 最大 ±2.5/±5.0 cm 作重心转移 | 错步站姿、双手叠握竹节钓竿（预览道具）；f0 预备双手持竿微屈膝 → f13 竿举到右上约 68°、重心后移、膝伸直 → f22 深蹲前折甩竿，竿几乎水平前指（胸 42.8°、左膝 90.3°、hips 比静立低 10.45 cm）→ f42 第 1 次提竿回拉（胸几乎回正、hips 比甩竿时升 6.4 cm）→ f58 第 2 次更明显的后仰提竿（胸 −2.3°、竿约 54°）→ 回落复位到 f90=f0。躯干俯仰摆幅 **45.2°**，左右掌高度分别有 38.3 cm / 25.4 cm 行程，双肘屈曲角度大幅变化 | `raw/Fishing.fbx`（推荐）、`raw/Fishing.glb` |

**两段均为逐帧烘焙的 pose-bone 动画，不是整模型旋转/位移摆拍。** 每段 167 条 F 曲线 = 全部 41 根骨骼的 rotation_quaternion（41×4）+ hips.location（3）；armature 物体系与所有网格物体系全程不动。20 根实际蒙皮影响骨骼中，Planting 有 15 根、Fishing 有 16 根的世界姿态旋转变化 ≥ 5°（其余通过父级 IK 链带动或本身保持世界朝向）。详见 `validation/motion_metrics.json`。

## 2. 原始资料核对与选型依据

- **只读源**：`Art/KayKit/Adventurers/addons/kaykit_character_pack_adventures/Characters/gltf/Rogue.glb`（3,616,284 bytes，Khronos glTF 2.0，Blender I/O v1.7.33 生成）。
- GLB 结构：54 nodes、12 mesh nodes、1 skin（`Rig`，**41 joints**）、76 animations。关节名（canonical）：`root, hips, spine, chest, upperarm.l/r, lowerarm.l/r, wrist.l/r, hand.l/r, handslot.l/r, head, upperleg.l/r, lowerleg.l/r, foot.l/r, toes.l/r` + 8 个脚/膝/肘 IK 控制骨。完整 76 条时长表见 `refs/stock_Rogue_animations.csv`，骨架/rest 数据见 `refs/rig_inventory.json`。
- 在 Blender 里默认 24 fps 导入时原动作帧范围示例：Idle 0–25.6、Interact/PickUp 0–31.2、Use_Item 0–38.4、1H_Melee_Attack_Chop 0–25.6、2H_Melee_Attack_Chop 0–39.2。实际时长按 GLB 秒数与渲染核对。
- **实拍核对**：用 Blender 对 12 个候选片段各取 7 个时间点渲染成拼图（原纹理、原 Idle 外观、隐藏原绑定武器，24 fps 导入帧号），存于 `refs/*.png`。结论：

| 原片段（时长） | 实拍所见 | 为何未直接采用 |
| --- | --- | --- |
| `Interact` (1.30 s) | 基本直立，双臂小幅抬放、整体轻摆 | 幅度太小，无劳作负重感；Lead 预审结论一致 |
| `Use_Item` (1.60 s) | 直立，一只前臂抬到胸前做使用手势 | 像使用小道具/挥手，不是俯身点种或持竿 |
| `PickUp` (1.30 s) | 站立 → 上身前折、屈膝、双手探向脚前 → 起身，一次完整流程 | 前倾蹲身最像照看/播种参考，但只有一次弯腰且无连续点种、左手无持苗；未直接采用，原创 Planting 继承其深前折 + 屈膝特征并改为 3 次节奏点种 |
| `1H_Melee_Attack_Chop` (1.07 s) | 单手抬起再下劈，直立为主 | 攻击/空挥感，不是农活 |
| `2H_Melee_Attack_Chop` (1.63 s) | 双手握持上下劈砍，有明显俯身但为攻击节奏 | 斧击感强；Lead 预审也排除 |
| `1H_Ranged_Aiming` (1.07 s) | 双臂向两侧端起保持，基本直立 | 站姿瞄准，非持竿前倾/甩拉 |
| `1H_Ranged_Reload` (1.17 s) | 双手在胸前收放作装填 | 双手协同可参考，但直立小幅度，无钓竿弧线/屈膝 |
| `1H_Ranged_Shoot` (1.07 s)、`Spellcast_Long` (2.53 s)、`Throw` (1.37 s)、`Unarmed_Melee_Attack_Punch_B` (1.67 s)、`Sit_Floor_Idle` (3.60 s) | 射击后坐 / 施法展臂 / 投掷 / 出拳 / 坐地 | 均不匹配田间点种或双手持竿 |

- **最终：两段都重做为原创动作**，没有把原包直立小挥手当升级。原 GLB 未被写回。

## 3. 制作方法、规格与实测证据

### 3.1 实际工具状态

- 会话自带 `blender_rt_*` / `mcp__blender` GUI 通道不可用：`blender_rt_commands` 返回 `connect ECONNREFUSED 127.0.0.1:9876`（addon 未连接）；本机未预先安装 Blender，也无运行中的 Blender GUI。
- 按无头备用路径，从官方 `download.blender.org/release/Blender4.5/blender-4.5.18-windows-x64.zip` 下载便携版，解压到**仓库外** `C:\Users\Administrator\AppData\Local\TownAnimTools\blender-4.5.18-windows-x64\blender.exe`。实际版本 **Blender 4.5.18 LTS**（build hash `4b433dc91dcc`，built 2026-12-15），始终 `-b --factory-startup` 无头运行；内部 glTF I/O v4.5.51。GPU：NVIDIA RTX 5070 Ti（EEVEE 渲染用），CPU：Ryzen 9 9950X3D。未启动 GUI Blender。
- 预览拼图使用系统 Python 3.14.3 + Pillow 12.1.0 合成；MP4 使用 ffmpeg 9.0.2-essentials 编码。
- **没有连接/启动 Unreal Editor，没有执行任何 UE 导入、PIE、打包或 uasset 写入**；`Content/AITown/Art/Created/WorkAnim/` 未创建。只读检查了 `TownPlayerPawn.cpp/.h`（P9 当前 WorkState 下是 `PlayAnimation(Idle,true)` + Tick 里 SetRelativeRotation/Location 整模型摆动）与 `TownFarmer_Skeleton.uasset` 的字符串（现有 UE 骨骼名用下划线，如 `upperarm_l / IK-foot_l / handslot_r`），用于确定导出命名与集成建议。

### 3.2 骨架 / 坐标 / 朝向 / 单位

- 目标骨架：Rogue.glb 的 **`Rig`**（41 骨，KayKit Adventurers Rogue；TownFarmer 与 TownTraveler 的 UE 骨骼字符串同样含这 41 个下划线名，且互为 CompatibleSkeleton）。未改 rest/bind 姿态，基准为 KayKit 导出的 T-pose。
- Blender 坐标：**+Z 上，角色面向 −Y，+X 为角色左侧**（`.l` 在 +X）。导出 GLB 用标准 glTF +Y up；FBX 用 Blender 标准 axis_forward −Z / axis_up Y、单位/缩放原样（1 unit=1 m，armature 物体 scale 1，角色静止高度约 2.187 m）。保留现有 TownFarmer 的缩放/旋转接入方式即可，不要在动画内预先乘 0.26 或加 yaw。
- 只给 6 个蒙皮部件（`Rogue_ArmLeft/ArmRight/Body/Head/LegLeft/LegRight`）+ `Rogue_Cape`（原文件是 bone-parent 到 `chest`）参与 GLB；原 `Knife/Knife_Offhand/1H_Crossbow/2H_Crossbow/Throwable` 与导入器辅助 `Icosphere` 均不导出。
- **FBX 用下划线骨骼名**（36 根带 `.` 的骨改成 `_`，如 `upperarm.l→upperarm_l`、`IK-foot.l→IK-foot_l`），与现有 UE Skeleton 字符串一致；**GLB 保留 KayKit 原点号名**。两者几何/动画数据同源。

### 3.3 原创动作的生成方式（可复现）

- 脚本 `Tools/BlenderArt/Animations/anim_common.py`：在 armature 空间做解析 FK/IK。躯干链（hips→spine→chest→head）用 rest 轴四元数增量（前折 pitch / 转体 yaw / 侧倾 roll）；腿为固定踝目标的二骨解析 IK（膝向极向量朝前），脚掌世界朝向恒定并带外八 yaw；手臂为二骨 IK + 阻尼不动点修正的手掌落点（右/左掌中心 rest 点 ±0.860,0,1.090），手腕/手掌再按握持目标定世界朝向。结果**全部写成普通 pose bone 四元数关键帧**，导出时无需约束/驱动器。
- `10_build_animations.py` 定义全部关键姿态与时间：Planting 6 个相位键（0、0.5、1.0、1.5、2.0、2.5 s，周期 3 s 三次方 Hermite 插值），Fishing 13 个相位键（0、0.42、0.50、0.60、0.72、0.88、1.12、1.38、1.62、1.92、2.22、2.55、2.82 s）。每帧采样 30 fps 并写全部骨骼键，不依赖引擎插值。四元数逐骨做符号连续性；F 曲线设 LINEAR。
- 原创依据：Lead 预审与我的实拍结论（原包无专用钓鱼；直立挥手不足）；钓鱼动作是双手持竿竿柄两握点、身体后引/前甩/提竿的原创编排；Planting 是三次“右手下探—膝臀回弹”的原创农活编排，保留 KayKit 卡通夸张比例与前折幅度。**均为程序辅助手工设定的姿态关键点，不是动捕。**

### 3.4 逐帧实测指标（来自最终 master blend 的求值骨骼/蒙皮网格）

文件：`validation/motion_metrics.json`、`validation/Planting_motion_per_frame.csv`、`validation/Fishing_motion_per_frame.csv`。

| 指标 | Planting 实测 | Fishing 实测 |
| --- | --- | --- |
| fps / 帧范围 / 键数 / 时长 | 30 / 0–90 含端点 / 91 / 3.000 s | 同左 |
| F 曲线 | 167（全部 `pose.bones[...]`） | 167 |
| chest 前倾角（世界相对 rest，+向前） | **55.96° – 77.55°**（幅度 21.59°）；最低 f60，最高 f45 | **−2.32° – 42.86°**（幅度 45.19°）；最低 f58，最高 f21 |
| hips 骨头部位置范围（armature 空间） | x −0.0360…+0.0006 m；y −0.0340…+0.0050 m；z **0.28766…0.34566 m**（行程 5.80 cm；静立 hips head z=0.40566，最低比静立低 11.80 cm） | x −0.02535…+0.02022 m；y −0.04959…+0.04650 m；z **0.30119…0.36554 m**（行程 6.43 cm；最低比静立低 10.45 cm） |
| 右 palm 中心高度 | **0.69957 → 0.21145 m**（下行 48.81 cm）；f0 0.700 / f15 0.234 / f30 0.685 / f45 0.211 / f60 0.694 / f75 0.222 | **0.78493 → 1.03924 m**（行程 25.43 cm） |
| 左 palm 中心高度 | **0.69995 → 0.77499 m**（始终低位持苗，7.50 cm 细微随动） | **0.83013 → 1.21334 m**（行程 38.32 cm） |
| 膝内角（大腿 vs 小腿方向，0°=伸直接近；rest 12.20°） | 左 66.70–92.03°（峰值 f45）；右 68.10–95.38°（峰值 f45）；变化幅度 25.33°/27.28° | 左 51.25–90.30°（峰值 f22）；右 51.23–70.65°（峰值 f21）；变化 39.06°/19.42° |
| 肘内角（上臂 vs 前臂方向，0°=伸直；rest 6.34°） | 左 107.95–129.29°；右 70.29–154.99°（变化幅度 21.34°/84.70°） | 左 6.47–64.57°（变化 58.10°，甩竿时几乎伸直）；右 111.52–155.68° |
| 世界姿态旋转相对 f0 变化 ≥5° 的蒙皮影响骨 | **15 / 20** | **16 / 20** |
| root pose 矩阵最大漂移 | **0.0** | **0.0** |
| armature 物体矩阵最大漂移 / 网格物体级关键帧 | 0.0 / 无（全部 F 曲线是 pose bone） | 0.0 / 无 |
| 双脚 foot 骨头部最大位移（贴地） | 左 1.48e-7 m；右 1.13e-7 m（数值上固定） | 左 1.47e-7 m；右 1.63e-7 m |
| 首尾闭合：全骨头部最大差 / 旋转差 | **0.0 m / 0.0°**（f90 与 f0 同参数） | **0.0 m / 0.0°** |
| 求值后角色网格（不含预览道具）z 范围 | −0.000429 m（靴，f1，即 0.43 mm 精度级）… 1.87364 m | −0.008434 m（**仅 Rogue_Cape 披风下摆**，f58）… 2.13998 m；靴底最低仅 −0.000571 m（左）/ −0.000428 m（右） |
| 手掌 IK 落点残差（authoring_metrics.json） | 右掌 max 0.80 mm；左掌 max 0.78 mm；腿 IK 全程无 clamp | 右掌 max 0.78 mm；左掌 max **1.29 mm**（f18 附近，握点在可达边界，仍在手套半径内贴竿）；腿 IK 无 clamp |

- **贴地说明**：Planting 整脚固定、深蹲时靴底仅毫米以下数值误差；Fishing 靴底同样贴地。唯一穿地是 Fishing 的披风下摆：Rogue_Cape 是原包无独立骨骼、bone-parent 到 chest 的刚性网格，在 f58 后仰提竿时随胸部转动使下摆最低到 z=−8.43 mm（约 8 mm 探入地面）。曾试抬踝 9.5 mm，实测只抬高靴子而披风仍为 −8.43 mm，故撤销，保持脚贴地。角色离地最高点等均不含手中预览道具；披风穿地是已知小瑕疵，不影响主体可读性。
- 参考数值：rest 时 thigh/shin 内角 12.196°，upperarm/forearm 内角 6.340°；上/下臂骨长 0.2419/0.2600 m，大腿/小腿骨长 0.2271/0.1494 m。

### 3.5 导出文件结构

- **`raw/Planting.fbx`、`raw/Fishing.fbx`**：Blender 4.5.18 FBX 导出器，二进制 FBX 7400，仅选中 Armature `Rig`（`object_types={'ARMATURE'}`，**无网格/无材质/无道具**）；`bake_anim=True`、全骨、步长1、30 fps、简化因子0、不添加 leaf bones；下划线骨名；单 take。Blender 独立回读为 `Rig|Planting` / `Rig|Fishing`，action 范围 1–91（Blender FBX 导入器的 1 帧起点偏移；采样时长恰 3.000 s），41 骨、419 条曲线/take。
- **`raw/Planting.glb`、`raw/Fishing.glb`**：glTF 2.0 二进制，各含 1 skin（41 joints，原点号名）、7 个角色 mesh 节点、原 `rogue_texture` 材质与内嵌 1024² PNG、**恰 1 条动画**；`export_force_sampling=True`，每骨 TRS 均烘焙，共 123 channels，输入各 91 键，时间 **0.000…3.000 s**（单键间隔 0.033333 s）。Blender 4.5 ACTIVE_ACTIONS 默认把单动画命名成 `Animation`，导出后仅重写 GLB JSON 的动画名为 `Planting` / `Fishing`（BIN 不动），并用解析器复核。不含原绑定武器/预览道具。
- **`source/WorkAnimations.blend`**：最终 master，Blender 保存时为原点号 canonical 名，含 `Planting`、`Fishing` 两个 fake-user Action（fps 30，frame_start 0 / end 90），默认激活 Planting f0；仅 Rig+6 蒙皮件+披风可见，武器隐藏。内置 Text `README_WorkAnimations`。**不含预览道具/灯光/相机**（道具由渲染脚本运行时附加）。

## 4. 交付文件清单

目录根：`D:\ai_game\Art\Created\Production\Animations\`

### raw/（可重新导入的动画成品）

| 文件 | 大小 | 说明 | MD5 |
| --- | ---: | --- | --- |
| `raw/Planting.fbx` | 489,308 B | 动画专用、UE 安全下划线骨名，推荐导入现有 TownFarmer_Skeleton | `4023d62a950dbf7f42e7c86edb714498` |
| `raw/Planting.glb` | 405,152 B | 完整 Rogue 角色蒙皮 + 单动画 `Planting`（可移植/预览用） | `6a6958b33f6f919d815fb466f8228ff0` |
| `raw/Fishing.fbx` | 489,404 B | 动画专用、下划线骨名 | `390e01721d89ca5027706b5abb983f5f` |
| `raw/Fishing.glb` | 405,144 B | 完整角色 + 单动画 `Fishing` | `7e48a8646cf070d914550117d1b6e740` |

### source/

| 文件 | 大小 | 说明 | MD5 |
| --- | ---: | --- | --- |
| `source/WorkAnimations.blend` | 588,570 B | 可编辑 master：Rig、角色、2 个原始 Action、README 文本块 | `f8e6bdb3d75e1ae3a3537c518f8acd18` |

### previews/（全部来自最终 master 的真实姿态渲染）

| 文件 | 尺寸 | 内容 | MD5 |
| --- | --- | --- | --- |
| `previews/Planting_pose_sheet.png` | 2120×1666 PNG | **主要验收拼图**：6 时点 f0/15/30/45/60/75（0.00/0.50/1.00/1.50/2.00/2.50 s），3/4 前左机位，秧苗束预览道具可见，带相位说明 | `b3a74248a55718fee75afeedcaeeb4e1` |
| `previews/Planting_rigonly_sheet.png` | 2120×1666 PNG | 同时点同机位**隐藏所有道具**的纯骨骼皮肤变形证据 | `d609926da57dd308a07359d2e13390d9` |
| `previews/Fishing_pose_sheet.png` | 2372×1746 PNG | **主要验收拼图**：6 时点 f0/13/22/42/58/80（0.00/0.43/0.73/1.40/1.93/2.67 s），右前 3/4 机位，竹钓竿+渔轮预览道具可见，带相位说明 | `73251aaa9361993c28595f7582aee2e8` |
| `previews/Fishing_rigonly_sheet.png` | 2372×1746 PNG | 同时点同机位**隐藏钓竿**的纯骨骼证据（可见双手举/甩、深蹲前折、直立提拉） | `00e2ac510dc0f5e42124c5e4ce2840c9` |
| `previews/Fishing_alt_sheet.png` | 2372×1746 PNG | 另一侧（角色左前 3/4）同 6 时点复核，能看到双手叠握竿柄、后引/前甩侧面剪影 | `75b5a4249fe48a12a35c5aa8fc64d2cb` |
| `previews/Planting_preview.mp4` | 660×560 H.264 yuv420p 30fps，3.00 s | f000–f089 共 90 帧，含预览秧苗束，循环末帧接回首帧 | `dbd920ce3bf958f9cdcdb016ef667fb5` |
| `previews/Fishing_preview.mp4` | 744×600 H.264 yuv420p 30fps，3.00 s | f000–f089 共 90 帧，含预览钓竿，循环播放 | `da7aecf10c3c066055e050ff4a8beb0f` |

- 所有拼图：深色棚拍背景，Planting 暖土色地面、Fishing 冷青灰地面；角色原 texture 为 glTF 内嵌 `rogue_texture`，未改原材质。
- **预览道具仅是渲染时辅助**：由 `render_common.py` 在渲染每帧时按已求值的 `hand.r` / `hand.l` 姿态矩阵瞬时放置（钓竿沿右手掌/竿轴，秧苗束在左掌上方保持竖直并轻微摆动）。它们不在 `.blend` 数据里（除运行时生成）、不在 FBX，也不在 GLB。不能把预览图当成“游戏里已有鱼竿模型”；实机集成需要 Lead 另行决定是否加挂手持道具（见 §6）。
- MP4 解码检查：ffmpeg 报告两者 Duration 00:00:03.00、30 fps、H.264 High / yuv420p，编码返回码 0。

### refs/（选型证据，只读输入对照）

- `refs/stock_Rogue_animations.csv`：从原 GLB JSON 实读的 76 条动画（index、name、duration_s、channels）。
- `refs/rig_inventory.json`：GLB 字节数、asset 版本、skin/joint 名、mesh 节点、Blender 导入 rest 骨架列表。
- `refs/Interact.png`、`Use_Item.png`、`PickUp.png`、`1H_Melee_Attack_Chop.png`、`2H_Melee_Attack_Chop.png`、`1H_Ranged_Aiming.png`、`1H_Ranged_Reload.png`、`1H_Ranged_Shoot.png`、`Throw.png`、`Spellcast_Long.png`、`Sit_Floor_Idle.png`、`Unarmed_Melee_Attack_Punch_B.png`：12 张原包动作实拍 7 时点拼图（24 fps 导入帧号；原绑定的刀/弩/投掷物隐藏，仅原 Rogue 皮肤与披风）。
- 复核工具：`00_inspect_rig.py`（骨骼/动作清单）、`01_render_ref_clips.py`（原片段拼图源帧）。
- 此外 `Art/TownShots/P9-Plant-Working.png`、`P9-Fishing-Working.png` 为只读旁证：当前实机仍是整模型前倾摆动且角色为小尺寸远景；本交付不声称已在实机替换。

### validation/

| 文件 | 内容 |
| --- | --- |
| `validation/authoring_metrics.json` | 逐帧双手掌心目标落点残差、IK 距离/clamp 标记、腿 IK 状态（Planting/Fishing 各91帧） |
| `validation/motion_metrics.json` | 最终 master 的逐骨旋转变化、关节角度、hips/palm 行程、根漂移、闭合差、求值网格 z 范围（含逐网格最小值） |
| `validation/Planting_motion_per_frame.csv`、`Fishing_motion_per_frame.csv` | 每帧 t、chest/head 前倾、hips xyz、双膝/双肘内角、手掌 xyz、网格 z 界 |
| `validation/reference_poses.json` | 导出前从 master 记录的采样帧 21 根关键骨头部坐标（往返比对用） |
| `validation/roundtrip_report.json` | 在全新空 Blender 场景独立回读 4 个 raw 的结果（见 §5） |
| `validation/export_log.json` | Blender 版本、FBX 骨更名示例、各导出文件 bytes/md5、GLB 动画名修正记录 |
| `checksums.sha256` | 本交付目录全部文件（含 manifest）与 Tools 脚本的 SHA-256 清单 |

### Tools/BlenderArt/Animations/（可复现脚本，不参与游戏运行时）

| 文件 | 作用 |
| --- | --- |
| `anim_common.py` | FK 四元数、解析二骨 IK、手掌落点迭代、关键帧写入/线性化工具 |
| `render_common.py` | 棚拍相机/灯/地面 + 预览道具（钓竿、秧苗束）构造与逐帧附着；非交付游戏资产 |
| `00_inspect_rig.py` | 原 GLB Rig/41 骨/Action 清单导出 |
| `01_render_ref_clips.py` | 原包候选动作实拍拼图源帧渲染 |
| `10_build_animations.py` | 两段原创动作的全部姿态键/时间线；生成 Action→调用导出 |
| `20_export_and_validate.py` | 保存 master blend、记录参考姿态、导出 GLB、改下划线名并导出 FBX、修正 fcurve 路径 |
| `21_verify_exports.py` | 独立空场景回读 GLB/FBX，比对参考关节位置、根漂移、首尾闭合、时长 |
| `22_validate_motion.py` | 从最终 master 求值测量骨骼角度/行程/网格贴地等 |
| `30_render_previews.py` | 最终 EEVEE 棚拍渲染各拼图帧与 91 帧序列 |
| `31_compose_sheets.py` | Pillow 排版中文/英文标题、说明、圆角面板，输出最终拼图 |

## 5. 验证记录（全部实际运行）

1. **导出往返**（`21_verify_exports.py`，每次重新 `read_factory_settings(use_empty=True)` 后导入；GLB 以 30 fps 场景导入使时间轴对齐）：

| raw 文件 | Blender 回读动作名 | 帧范围 / fps | 骨数 | 采样关节头最大误差 | root 矩阵漂移 | 首尾全骨 max gap | 结论 |
| --- | --- | --- | ---: | ---: | ---: | ---: | --- |
| `Planting.fbx` | `Rig|Planting` | 1–91 /30（时长3.0 s） | 41，全为下划线名 | **9.58e-7 m** | 0.0 | 0.0 m | pass |
| `Planting.glb` | `Planting` | 0–90 /30（时长3.0 s） | 41，原点号名 | **9.22e-7 m** | 0.0 | 0.0 m | pass |
| `Fishing.fbx` | `Rig|Fishing` | 1–91 /30（时长3.0 s） | 41，下划线名 | **1.03e-6 m** | 0.0 | 2.48e-7 m | pass |
| `Fishing.glb` | `Fishing` | 0–90 /30（时长3.0 s） | 41，原点号名 | **1.05e-6 m** | 0.0 | 0.0 m | pass |

   汇总 `ROUNDTRIP OVERALL PASS True`；覆盖 Planting 每文件 210 个关节采样点、Fishing 273 个。回读 GLB 时 glTF 导入器会额外创建一个名为 `Icosphere` 的骨骼形状辅助物体（原包导入也有，GLB JSON 的 meshes 只有7个角色件、无该网格），不属导出角色。
2. **制作中真实抓到并修复的导出 bug**：Blender 4.5 在给骨骼批量改名时只自动更新“当前激活 Action”的 fcurve 路径；首轮 FBX Planting 回读关节误差达 0.79 m。导出器显式把两个 Action 的 `pose.bones["old.name"]` 路径全部改为下划线（144 条）后重导，上表误差降到 1e-6 m 量级；最终 FBX 两个 take 均独立回读通过。这也说明往返检查不是形式。
3. **动作真实性**：`22_validate_motion.py` 实测输出（fps30/range0–90/7个可见角色网格），指标见 §3.4；两段 root 矩阵漂移 0、armature 物体漂移 0、所有 fcurve 均属 pose bones、首尾闭合 0。不是只靠截图推断。
4. **FF 帧与命名**：Python 解析 GLB 得 `Planting`/`Fishing` 各恰 1 条动画，123 channels，访问器 input min0 max3.0 count91。FBX 二进制魔数 `Kaydara FBX Binary` 7400；下划线名存在、点号名计数0。`git status --short` 仅显示未跟踪 `Art/Created/`、`Tools/BlenderArt/`，无现有被跟踪文件改动，无 commit。

## 6. 在 UE 中导入与使用（建议，本次未执行）

1. **推荐路径：FBX 动画专用 → 现有 TownFarmer_Skeleton**
   - 打开 UE 5.9 编辑器，先把 `raw/Planting.fbx`、`raw/Fishing.fbx` 复制或直接从本交付目录导入；在 Content Browser 建议目标目录 `/Game/AITown/Art/Created/WorkAnim/`（新建，不要覆盖 `Content/AITown/Art/KayKit/Adventurers/` 现资产）。
   - FBX/Interchange 导入选项：**Import Animations = On**；导入为动画（AnimSequence），Skeletal Mesh 不需要（FBX 内没有 mesh）；**Skeleton 选已有 `TownFarmer_Skeleton`**（`/Game/AITown/Art/KayKit/Adventurers/TownFarmer/SkeletalMeshes/TownFarmer_Skeleton`），不要让它新建另一套 Skeleton；Material/Texture 不导入。若 UI 强制先选 Mesh，可只指定现有 `TownFarmer` 仅作目标骨架参考，关闭 Mesh 资产生成/覆盖。
   - 导入后检查：骨骼名是否映射（`upperarm_l`、`lowerarm_l`、`hand_r`、`IK-foot_l` 等下划线，41 骨）；预览应看到真实动作而非绑定 T-pose；序列长度应约 **3.0 s**（FBX take 名可能为 `Rig|Planting`/`Rig|Fishing` 或按文件名，按需重命名成例如 `AS_TownFarmer_Planting`、`AS_TownFarmer_Fishing`）；勾 Loop。
   - Blender 独立回读证明该 FBX 的骨骼局部动画数据正确，但 **UE 5.9 的具体 Interchange/FBX 动画导入向导行为、骨架重定向/根骨匹配未在本机实际验证**；若导入出现额外 Armature 根或重命名，需按 UE 面板映射，不要改现有 Skeleton。 
2. **GLB 备选**：`raw/*.glb` 可直接被 glTF 导入器读为含 `TownFarmer` 同源 Rogue 网格/材质/骨架的完整角色 + 单 AnimSequence。因保留点号骨名，UE Interchange 可能像原导入那样自动净化为下划线；若把它导到现有资产旁边，容易新建重复 Skeleton/材质。因此优先 FBX，GLB 用于后备预览/其他工具链/重新生成对照。不要把 GLB 当成只有动画的文件（它带7个网格与纹理）。
3. **运行时接入思路（仅建议，未改码）**：现 `ATownPlayerPawn::Tick` 在 WorkState != Idle 时先 Play Idle 再对 `GetMesh()` 每帧 SetRelativeRotation/Location（整模型前倾/摆动）。集成时把这段姿态覆盖替换为对 WorkState 播放对应 AnimSequence（`PlayAnimation(WorkPlanting, true)` / `PlayAnimation(WorkFishing, true)`），Idle 恢复默认 `SetRelativeLocation(0,0,-29)`、`SetRelativeRotation(FRotator(0,-90,0))` 与 Idle 播放；行走/取消仍按原状态机。动画本身 in-place，无需 Root Motion，服务器时序、复制、产物生成完全未动。
4. **道具提示**：raw 动画只有角色骨架/皮肤。若实机希望看到手持鱼竿/秧苗束，需要 Lead 后续授权制作并把可选道具网格挂到 `handslot.r`/`hand.r`（或 `handslot.l`）；当前 PNG/MP4 的竿与秧苗束只是按手部姿态附着的预览模型。无道具时身体动作仍成立，但“未握实体竿”是验收观感风险。

## 7. 已知限制与未解决风险

- **未做 UE 导入/uasset/PIE**：按 Lead 本轮“仍然只写你的目录，不接UE”，未生成 `.uasset`，未在 UE 内验证轨道/重定向/3 s 循环实际播放。只交付 raw+master+证据。需后续集成子任务在 `Content/AITown/Art/Created/WorkAnim/` 导入并实拍确认。
- **预览道具非游戏资产**：钓竿、秧苗束是渲染时辅助，不属于 FBX/GLB/.blend，不能直接当游戏模型引用；去掉道具后 Fishing 是空手双手持竿姿势，Planting 仍可读为俯身点种/照看。若验收要求实机可见鱼竿，需追加道具+挂点集成。
- **无手指骨**：KayKit Rogue hand 是整体 mitten，只有 wrist/hand 骨，没有单独指骨；握持是手掌中心与竿柄轴对齐（左右掌落点误差 ≤0.8/1.3 mm），不是逐指抓握动画，特写近看仍是连指手套。
- **披风穿地小瑕疵**：Fishing f58 仅披风下摆最低 −8.43 mm（见 §3.4）；靴底全程基本贴地（误差 ≤0.57 mm），无独立披风骨可单独抬摆。若 UE 的 TownFarmer 保留披风，可能有极轻微同现象。
- **夸张头身比例导致相机遮挡**：Planting 深前折时大头会遮住部分胸口/肩臂；主预览选前左 3/4 并在 6 时点可见右手下探与左手苗束，rig-only 图可核对。若从正上方/极低角度看，手部可能被头发遮住一点，这是原 KayKit 模型比例和动作本身，不是丢帧。
- **关键帧密度/文件重量**：每段 91 帧逐骨烘焙；GLB 对全部 41 骨强制采样了 TRS，虽然只改旋转+hips位移仍写 123 channels，FBX 419 curves/take，文件约 0.4–0.5 MB；未做剪枝压缩，以最大化引擎兼容性和可复现性。loop 用 f90=f0 重复端点，若引擎在循环边界额外混合请按正常播放；导出的 MP4 取 f0–f89 90 帧，时长恰3.000 s。
- **FBX 在 Blender 回读为帧1–91**：是 Blender FBX 导入器将起始偏移到1的常见行为，时长仍3.000 s；UE 侧以导入后面板显示时长为准，若出现起始帧偏移1帧，仅影响首帧索引不影响节奏；请在 UE 中确认。
- **原创动作风格**：程序辅助手工设姿的卡通农活/钓鱼，重剪影与节奏，不是写实动捕；Planting 三次点种是同一周期内三个略不同的落点（右前/中前/偏左前），不是三个独立动画。Lead 已明确不要直接交原包小幅度站立挥手，故最终两段都未沿用原包 Action；若后续更偏好原 PickUp 改造版，可在此框架上追加，但本轮交付以原创为主。
- **工具位置**：便携 Blender 位于仓库外用户目录，不在交付包内；其他机器复现需自装 Blender 4.5 LTS（或 5.x 自行适配）并在脚本/命令里替换路径。未提交版本库。

## 8. 复现命令（Windows PowerShell，实际执行过的顺序）

```powershell
$B = 'C:\Users\Administrator\AppData\Local\TownAnimTools\blender-4.5.18-windows-x64\blender.exe'
$OUT = 'D:\ai_game\Art\Created\Production\Animations'
$SRC = 'D:\ai_game\Art\KayKit\Adventurers\addons\kaykit_character_pack_adventures\Characters\gltf\Rogue.glb'
$TOOLS = 'D:\ai_game\Tools\BlenderArt\Animations'

# 1) 检查原骨架/动作（可选）
& $B -b --factory-startup -P "$TOOLS\00_inspect_rig.py" -- $SRC "$OUT\refs\rig_inspect_tmp.json"
# 2) 原创动作 + master blend + raw GLB/FBX（约数秒）
& $B -b --factory-startup -P "$TOOLS\10_build_animations.py" -- --src $SRC --out $OUT
# 3) 独立回读 raw 验证 / 运动指标
& $B -b --factory-startup -P "$TOOLS\21_verify_exports.py" -- $OUT
& $B -b --factory-startup -P "$TOOLS\22_validate_motion.py" -- $OUT
# 4) 最终预览帧（棚拍+预览道具，写 $OUT\_work\preview_frames），再合成 PNG 拼图
& $B -b --factory-startup -P "$TOOLS\30_render_previews.py" -- --out $OUT
python "$TOOLS\31_compose_sheets.py" -- --out $OUT
# 5) MP4（可选；ffmpeg 在 PATH 或替换为实际路径）
ffmpeg -y -framerate 30 -start_number 0 -i "$OUT\_work\preview_frames\video_Planting\f%03d.png" -frames:v 90 `
  -c:v libx264 -preset slow -crf 17 -pix_fmt yuv420p -movflags +faststart -r 30 "$OUT\previews\Planting_preview.mp4"
ffmpeg -y -framerate 30 -start_number 0 -i "$OUT\_work\preview_frames\video_Fishing\f%03d.png" -frames:v 90 `
  -c:v libx264 -preset slow -crf 17 -pix_fmt yuv420p -movflags +faststart -r 30 "$OUT\previews\Fishing_preview.mp4"
```

> `30_render_previews.py` 会自动重建 `_work/preview_frames`（交付时已清理该临时帧目录与 `source/*.blend1` 备份；重跑会再生）。`01_render_ref_clips.py` 的参考帧调用参数见脚本头注释与 §2；`20_export_and_validate.py` 由 `10_build_animations.py` 自动导入调用，不单独运行。原始包只读。最终交付不包含任何 `.uasset`。

---

**验收建议最短路径**：先看 `previews/Planting_pose_sheet.png` 与 `previews/Fishing_pose_sheet.png`（各 6 个真实时点）；再看对应 `*_rigonly_sheet.png` 确认与预览道具无关；想动态看节奏打开两个 `*_preview.mp4`；导入集成取 `raw/Planting.fbx` / `raw/Fishing.fbx`。所有逐帧数字可在 `validation/motion_metrics.json` 与两份 per-frame CSV 复核。
