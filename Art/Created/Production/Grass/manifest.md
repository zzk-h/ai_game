# P12 原创草被 / 地表样板 · manifest v1.0

> 范围：只写 `Art/Created/Production/Grass/` 与 `Tools/BlenderArt/Grass/`。未改 Source / Content / Config / docs / 其他子智能体文件，**未 commit**，**未导入 UE、未生成 uasset**。
> 素材来源：**全部原创程序化建模**（`grass_build.py` 手写参数表 + 贝塞尔折叠叶片 / 三棱茎 / 纺锤穗 / 五瓣花穹顶花心）；没有外部网格、扫描、贴图、第三方模型、视频抽帧或 AI 生成图。P10 水田预览仅用于观察暖色低多边形调性。
> 结论：**12/12 核心资产完成，三角面预算全部达标；机器校验 `Grass_QA.json` → `verdict: pass`（6/6 项检查通过）；三张标注图与六张 clean 原图均已实际打开查看。** 未做的部分与导入实测边界见 §7。

![三套配色同场预览](Preview_01_PaletteTriptych.png)

## 1. 资产清单与实测数据

单位与坐标：Blender 米制，**+Z 上**，正面 −Y；原点 = 根丛贴地中心（根部均值 XY 归零），落地 **Zmin = 0**（实测全部精确 0）；对象变换 identity。尺寸为 Blender 轴 **X × Y × Z（cm）**，高度 = 实测 Z 尺寸 = 编目目标高。

| 资产 ID | 中文名 | 类别 | 尺寸 X×Y×Z cm | Tris（预算） | 源 mesh 顶点 | GLB 顶点 | 材质槽（槽内 tris） | 结构/元素 |
|---|---|---|---|---:|---:|---:|---|---|
| `SM_Grass_Short_A` | 晨露短丛 | 短草 | 19.8 × 17.8 × **25.0** | **120**（80–180 ✓） | 110 | 360 | `Grass_Blade` 120 | 8 宽叶：5 行×2、4 行×6；中心高外缘低、向不同方向外展 |
| `SM_Grass_Short_B` | 星芒矮丛 | 短草 | 21.6 × 22.0 × **21.5** | **110**（80–180 ✓） | 100 | 330 | `Grass_Blade` 110 | 7 宽叶：5 行×3、4 行×4；矮星芒旋展、强卷扭 |
| `SM_Grass_Short_C` | 风斜短丛 | 短草 | 30.7 × 27.6 × **30.0** | **154**（80–180 ✓） | 138 | 462 | `Grass_Blade` 154 | 9 叶：6 行×2、5 行×3、4 行×4；不对称迎风斜披 |
| `SM_Grass_Lush_A` | 阳光草甸 | 丰茂 | 32.1 × 26.2 × **36.0** | **256**（180–420 ✓） | 227 | 768 | `Grass_Blade` 256 | 14 宽叶：6 行×3、5 行×9、4 行×2；分层莲座 |
| `SM_Grass_Lush_B` | 林荫丰丛 | 丰茂 | 30.8 × 35.4 × **45.5** | **300**（180–420 ✓） | 265 | 900 | `Grass_Blade` 300 | 16 宽叶：6 行×5、5 行×9、4 行×2；更高更披垂的喷泉形 |
| `SM_Grass_Dry_A` | 暖金稻草丛 | 干草 | 23.1 × 26.1 × **31.5** | **224**（100–300 ✓） | 218 | 672 | `Grass_Blade` 224 | 12 细叶（8×4 行、4×3 行）+ 2 籽秆（5 行）+ 4 小穗（各 6 tri）+ 2 芒（各 6 tri） |
| `SM_Grass_Dry_B` | 长芒野燕麦 | 干草 | 31.0 × 31.7 × **43.5** | **260**（100–300 ✓） | 255 | 780 | `Grass_Blade` 260 | 12 细叶（9×4 行、3×3 行）+ 3 籽秆（2×5 行、1×4 行）+ 6 小穗 + 3 芒 |
| `SM_Flower_White_A` | 星白雏菊 | 野花 | 12.3 × 8.9 × **26.5** | **176**（60–180 ✓） | 161 | 528 | `Flower_Petal` 100；`Flower_Heart` 12；`Flower_Foliage` 64 | **2 朵**五瓣花：每瓣 10 tri（3 行折叠圆瓣），每朵 5 瓣 50 tri；花心六边穹顶 6 tri；茎 2 根（25+19 tri）+ 2 小叶（各 10 tri） |
| `SM_Flower_Pink_A` | 桃粉野花 | 野花 | 14.5 × 9.8 × **27.8** | **180**（60–180 ✓） | 168 | 540 | `Flower_Petal` 100；`Flower_Heart` 12；`Flower_Foliage` 68 | **2 朵**五瓣花：宽圆杯瓣 10 tri×5/朵；花心 2×6 tri；茎（25+13 tri）+ 3 小叶（30 tri） |
| `SM_Flower_Yellow_A` | 暖黄毛茛 | 野花 | 13.9 × 9.2 × **20.8** | **173**（60–180 ✓） | 176 | 519 | `Flower_Petal` 90；`Flower_Heart` 18；`Flower_Foliage` 65 | **3 朵**五瓣小花：每瓣 6 tri（2 行圆扇瓣）；花心 3×6 tri；茎（19+13+13 tri）+ 2 小叶（20 tri） |
| `SM_Reed_A` | 香蒲·烛穗 | 芦苇/香蒲 | 20.7 × 25.2 × **78.0** | **185**（100–300 ✓） | 136 | 547 | `Reed_Foliage` 121；`Reed_Spike` 64 | 6 细长折叶（3×5 行=18 tri、3×4 行=14 tri）+ 1 三棱长茎（25 tri）+ 1 枚 8 边纺锤棕穗（64 tri） |
| `SM_Reed_B` | 芦苇·垂穗 | 芦苇/香蒲 | 33.6 × 43.5 × **82.0** | **258**（100–300 ✓） | 187 | 772 | `Reed_Foliage` 138；`Reed_Spike` 120 | 5 细折叶（3×18、2×14 tri）+ 2 三棱茎（31+25 tri）+ 2 枚 6 边下垂纺锤穗（各 48 tri）+ 4 根穗芒（各 6 tri） |

脚注：
- 全部 **单 mesh、单对象**，低多边形硬朗折面（plane shading）。GLB 顶点 = 平面着色按角点拆分后实际数量，通常 = 3×Tris；`Reed_A` 的茎顶平面封口与 `Reed_B` 对应位置被 glTF 导出器合并了少量完全相同的角点（547 vs 555、772 vs 774），三角形数不变。源 blend 顶点数见上表。
- 叶片/花瓣/花萼是由 3 列截面（左缘—隆起中脊—右缘）折叠、沿脊线收束到单个叶尖的**薄片开壳**，各叶独立岛（根部相互隐藏重叠、不焊接）；没有用圆柱、三角尖刺或椭球充当叶片。花心为不透明六边低模穹顶，不是透明面片。无透明贴图。
- **材质槽说明（有意偏离 0/1 槽之处）**：7 件草各 **1 槽** `Grass_Blade`；芦苇 2 槽、野花 3 槽。这样 UE 可直接按槽给花瓣/花心上色、给棕褐穗棒单独上色，满足“花瓣/花心颜色可辨、穗棒棕褐”。所有槽在源 blend 中均为**中性灰占位材质**（线性灰 0.50/0.46/0.38/0.72/0.34/0.42，金属 0、粗糙 0.52–0.70），没有最终颜色、没有贴图；预览的绿/深绿/金/粉等全部是渲染脚本在内存中换入的属性驱动材质，**不回写** blend/GLB/FBX。

### 1.1 文件与 MD5（原始交付件，最终落盘后复算）

| ID | GLB 字节 | GLB MD5 | FBX 字节 | FBX MD5 |
|---|---:|---|---:|---|
| `SM_Grass_Short_A` | 16476 | `784268d41e6f27b44f8fde942e549c1e` | 21452 | `2516e4a66e718f57f36b9aa3eb455155` |
| `SM_Grass_Short_B` | 15228 | `0228b4ed2a1e00809aee4d0d4c1daa26` | 21196 | `bfc493b3efe0cbe1b26f4e509b32440e` |
| `SM_Grass_Short_C` | 20772 | `0ffca38a0d1fb6998c2819b30ac8c9c0` | 23356 | `6085d3d65b9d6022fffddd988772eba7` |
| `SM_Grass_Lush_A` | 33620 | `1c3bd177d49f6ee949f1060bb656caeb` | 28204 | `0eef3a742384ca3109d5ceb5cc257195` |
| `SM_Grass_Lush_B` | 39172 | `f55a559bfdc23a3e408370e030319dc0` | 30316 | `065d4b497a04b5e082a776dcce2bbe60` |
| `SM_Grass_Dry_A` | 29592 | `ed057f6a65e8385cb0ed8f6666d63e25` | 26796 | `e87c14c6e5156c09f19ba162d2602df2` |
| `SM_Grass_Dry_B` | 34128 | `1dac49c6be4243b8719a3a61b4f9abab` | 28588 | `b4ea9c376161c268662e2e6cad2018ae` |
| `SM_Flower_White_A` | 25796 | `b870ef28fc95fd2ce017ae6dc8e4b08b` | 26412 | `e65fc8481c713c072b3d2df43ac4c918` |
| `SM_Flower_Pink_A` | 26300 | `326923011e0dd49075f462a8f853a056` | 26716 | `67a61a5b92cf9f47caeed2d21d39938a` |
| `SM_Flower_Yellow_A` | 25428 | `79e6251e7499a07c8aa981c22dfd6d96` | 26652 | `94f4609394b2f27a6ac7e277a0829fb7` |
| `SM_Reed_A` | 25492 | `e64b5370ab8926a26f980af29e0da240` | 25052 | `41352c29379468613e2edbfefff6b858` |
| `SM_Reed_B` | 34924 | `c11e032d883e069b82dd828eabd8379c` | 28204 | `0297de174e4cfcfcaa88da8d62253b90` |

- `Grass_Atlas.blend`：167,555 B；MD5 `c4d4bd1e737feb45b56e2a7603924cca`；SHA-256 `1df067fe172351da42fc8619d451b1d1c4c274bf8917f482d4ebc5876c996d5c`。场景 `GRASS_ATLAS`，单位 METRIC / scale_length 1.0，集合 `GRASS_ASSETS` 内 12 个可编辑独立网格对象，全部留在原点（重叠摆放是刻意的；在 Blender 中 Solo/局部视图查看）。只有资产与中性灰源材质，不含预览灯光/土台/实例。
- 原始GLB与FBX速查：`Grass_QA.json` 的 `glb_raw_decode[id]` / `fbx_raw[id]` / `reimport` 保存逐资产完整实测；`previews` 保存 PNG IHDR/MD5；`render_report` 为渲染回执。

## 2. 顶点属性契约（已对最终文件逐字节实测）

### 2.1 `UV0`（Blender UV Map，float2，逐角点；同一顶点各角点同值）

- **u = 局部根→尖参数 0..1**：每片叶/细叶/茎秆从各自附着点 0 到尖端 1；花瓣从花心附着处 0 到瓣尖 1；花心恒 u=1.0。
- **v（Blender 源）= 风权重 wind ∈ [0,1]**：
  - 短草/丰茂/干草叶片、芦苇叶：`w(u) = u^p`，`p ∈ [1.40, 1.58]` 按件微调（配方参数 `wind_p`）；根 w=0、尖 w=1。
  - 干草籽秆同叶片幂函数；小穗 `w = w_attach + (1−w_attach)·u^1.3`，芒 `u^1.2`，`w_attach = u_attach^p` 为着生点处茎的权重 → 小穗/芒随茎顶连续增权，不脱离。
  - 芦苇秆：`w(u) = 0.93·u^p`（p≈1.44）；芦苇穗棒（slot `Reed_Spike`）：`w = 0.93 + 0.07·smoothstep(u)`（u 为纺锤轴向参数）→ 基部与秆顶 0.93 连续，穗尖 1.0；穗芒同样从着生点权重→1.0。芦苇叶仍到 1.0。
  - 花资产（仅这 3 件）：花茎/基生小叶 `w(u) = 0.90·u^p`（p≈1.52–1.58 / 1.55）；花瓣 `w = 0.90 + 0.10·u^1.4`（基 0.90→瓣尖 1.0）；花心 `w ≡ 0.90`（u≡1.0）→ 整株根 0 固定，花茎渐弯至 0.90，花头/花瓣在 0.90→1.0 轻微柔摆，不是整株硬移，也不是花头脱离。
- **实测各格式差异（关键）**：

| 载体 | u | v / wind | 实测证据 |
|---|---|---|---|
| Blender 源 `UV0` | 局部 u | **= wind** | `COLOR_0.G − UV0.v` 最大绝对差 **0.0**（12/12） |
| GLB `TEXCOORD_0`（float VEC2） | 局部 u，范围 [0,1] | **原始值 = 1 − wind**（Blender glTF 导出器按 glTF 约定翻转 V） | `COLOR_0.G + TEXCOORD_0.y − 1` 最大 **8×10⁻⁶**（12/12，uint16 量化级） |
| FBX 原始 `LayerElementUV "UV0"`（double，ByPolygonVertex/IndexToDirect） | 局部 u，范围 [0,1] | **原始值 = wind（不翻）** | 逐多边形顶点 `raw UV.v − raw COLOR_0.G` 最大 **0.0**（12/12）；同时 raw UV.v 与 1−G 差最大 1.0 |
| Blender 重导 GLB | 层名 `UVMap` | 导入器翻回 → v=wind | 重导 `UV.v` 与导入线性 `color.G` 差最大 **0.004394**（导入为 8-bit BYTE_COLOR 量化误差；u16 原始 GLB 精度更高） |
| Blender 重导 FBX | 层名 `UV0` | v=wind | 原始线性色被导入器当作 sRGB 再转线性（见 §6 注意事项）；UV.v 仍=wind |

**给 UE / grass-engineer 的结论：把 `COLOR_0.G` 当作唯一权威风权重（线性、不依赖 V 约定、GLB 与 raw FBX 都精确等于 wind）。局部高度用 `TEXCOORD_0.x`，全局高度用 `COLOR_0.R`。若坚持用 UV 的 v，请核对目标导入器是否翻转 V：GLB 原始是 1−wind，FBX 原始是 +wind。**

### 2.2 `COLOR_0`（Blender `FLOAT_COLOR` / `CORNER` / 线性 RGBA，名字 `COLOR_0`，active_color）

- **R = 全局高度权重**：`(z − zmin)/(zmax − zmin)`，整件资产归一化 0..1（不是单叶局部）；底根暗、最高处亮，低处外叶自然低于中心叶。
- **G = 风权重 wind**：与 Blender `UV0.v` 同值（见 §2.1 各角色规则）；`G∈[0,1]`，落地根顶点全部 G=0，整件最大 G=1.0。分槽实测：花 `Flower_Petal` G∈[0.900,1.0]（uint16 存得 0.900008），`Flower_Heart` G 恒 0.900008，`Flower_Foliage` G∈[0,0.900008]；芦苇 `Reed_Spike` G∈[0.930007,1.0]，`Reed_Foliage` G∈[0,1.0]；其余单槽草 G∈[0,1.0]。
- **B = 逐元素随机 ID**：0.05..0.95（每件的具体范围在 `Grass_QA.json`），同一片叶/茎/花瓣/小穗/芒/花心内恒定；花心与所属花茎共享同一值。件内不同 B 值个数实测 = 元素数：Short 8/7/9、Lush 14/16、Dry 20/24、White 14、Pink 15、Yellow 20、Reed_A 8、Reed_B 13（花心共享花茎故不增计数）。建议用途：逐叶色相/明度差异、或作为风相位哈希。
- **A = 1.0**：所有文件所有顶点实测恒定 1。

实测通道范围与格式：

| 检查项 | 结果（12/12 通过） |
|---|---|
| Blender 源 mesh.color_attributes | `COLOR_0`, `FLOAT_COLOR`, `CORNER`, active_color=`COLOR_0`；UV 层仅 `UV0` |
| 源 G 与源 UV0.v | 最大差 0.0 |
| 源 R 与 z/H | 最大差 < 1×10⁻⁶ |
| 源 A | 1.0；落地根顶点（z≤1e−7）G 最大 = 0.0；每件 Gmax = 1.0 |
| GLB accessor | `COLOR_0` = VEC4 `UNSIGNED_SHORT` normalized（u16/65535），glTF **LINEAR，无 sRGB 变换**；`TEXCOORD_0` = float VEC2 |
| GLB R vs 归一化 glTF Y | 最大绝对差 **8×10⁻⁶**（≈0.5 LSB）；R 与 +Y 高度相关系数 **1.000000000**；glTF Ymin=0、Ymax=目标高（误差<1e−5 m） |
| GLB G 与 `1 − TEXCOORD_0.y` | 最大差 7–8×10⁻⁶；与 z/H 归一化的 R 各自独立成立 |
| GLB 法线 | 全部单位长；与三角形几何法线（CCW 绕向）点积最小值 **1.0**（逐件所有三角形）；最小三角面积 >1.4×10⁻⁶ m²，无零面积面 |
| GLB A | min=max=1.0；B 值域位于 0.05..0.95；B 唯一值数=元素数 |
| GLB 包围盒回投影 (x,−z,y) 对齐源 Blender bbox | 最大误差 **0.0 m** |

**未做 sRGB 编码的实证**：若 glTF 颜色被错误地按 sRGB 编码，R 不会与线性 Y/H 在 8×10⁻⁶ 内一致，G 也不会与 1−TEXCOORD_0.y 一致。R/G 对高度和风权重均线性吻合（G 由源线性值直接 uint16 量化；R 对 Y/H 误差约半 LSB），因此可确认 GLB `COLOR_0` 是线性数据。

### 2.3 轴向 / 轴心 / 单位（三种载体实测）

- **Blender 源**：米，+Z up，正面 −Y。每件 root-crown XY 均值 = (0,0)，`zmin=0`，对象 + mesh 缩放/旋转/位移均 identity。根部略微散开在贴地中心附近是“丛生”造型的一部分。
- **GLB**：glTF 2.0，标准 **+Y up**；单一 node `{name: SM_..., mesh: 0}`，无 translation/rotation/scale/matrix；单 mesh；每 primitive 只有一个材质。向上为 +Y，原 Blender Z → glTF Y，Blender −Y → glTF Z（+Y 高度与 R 相关系数 1.0；与源 bbox 误差 0）。
- **FBX（原始二进制）**：FBX 7.4（binary 7400）。原始 `Geometry/Vertices` 顶点存储为 **Blender 坐标：Z-up、单位米**；`Model` 节点带 `Lcl Rotation = [-90.000009, 0, 0]`、`Lcl Scaling = [100, 100, 100]`，`GlobalSettings.UpAxis=1(Y)`、`FrontAxis=2`、`CoordAxis=0`、`UnitScaleFactor=1.0`、`OriginalUnitScaleFactor=1.0` → 标准 FBX 世界解释下为 **Y-up、厘米级节点缩放**（3D 软件按节点变换导入后与源一致）。Blender 重新导入 FBX 后世界 bbox 对源最大误差 ≤ **2×10⁻⁷ m**（Z-up、单位米，三角形/槽/名称一致）。**FBX 生成参数**：`axis_forward='-Z', axis_up='Y', apply_unit_scale=True, apply_scale_options='FBX_SCALE_NONE', use_triangles=True, colors_type='LINEAR', prioritize_active_color=True, mesh_smooth_type='OFF'`。
- 双面：源所有材质 `use_backface_culling=False`。GLB 全部材质 `doubleSided: true` 实测。FBX 材质无 `TwoSided` 属性，但所有 `Model` 实测 `Culling = "CullingOff"`；不同导入器对该 FBX 字段处理可能不同 → **UE 里两种格式都请给草材质开 TwoSided**。原始法线：GLB 全部三角形 normal·几何法线 min=1.0；FBX `LayerElementNormal` 每个三角面一个单位法线（长度误差 ≤2×10⁻⁷，`NormalsIndex` 合法，normal·几何法线 min=1.0）。

### 2.4 材质槽名与用途（GLB material 名/顺序一致）

| 槽名 | 使用资产 | 源占位灰（linear） | 建议 UE 槽用途 |
|---|---|---|---|
| `Grass_Blade` | 全部草类 7 件 | 0.50 | 草叶/细叶/籽秆/小穗/芒统一由属性着色：R/u 渐变 + B 色差 |
| `Reed_Foliage` | Reed_A/B 槽 0 | 0.46 | 芦苇叶+秆（绿/橄榄→金尖） |
| `Reed_Spike` | Reed_A/B 槽 1 | 0.38 | 棕褐香蒲穗棒/下垂穗（暖褐→焦糖高光） |
| `Flower_Petal` | 三种花槽 0 | 0.72 | 花瓣（白/桃粉/暖黄，可用实例 Custom Data 或独立 MI） |
| `Flower_Heart` | 三种花槽 1 | 0.34 | 金黄花心（不透明低模穹顶） |
| `Flower_Foliage` | 三种花槽 2 | 0.42 | 花茎 + 基生小叶（绿） |

## 3. 预览图清单（均为真实 Blender 渲染，实际查看过）

工具与设置：Blender 5.2.3 LTS，Cycles，OPTIX（NVIDIA GeForce RTX 5070 Ti），`use_denoising=True`；颜色图 AgX / AgX – Medium High Contrast，128 spp；属性图为纯发射 Standard 视图、无灯光、192 spp。

| 交付图（带标注，Pillow 排版） | Clean 原图（`Previews_Clean/`） | 分辨率 | 内容与实测取景 |
|---|---|---|---|
| `Preview_01_PaletteTriptych.png` | `Clean_01_PaletteTriptych.png` | Clean 2400×1350；标注 2600×2000 | **① 三套配色同一暖光场景**：左 草甸·明绿（Lush_A×3 + Short_A/B/C；共 9 实例），中 林下·深绿（Lush_B×3 + Short_A/B/C；8 实例），右 干草·暖金（Dry_A/B + Short_A 试色；7 实例）。24 实例，同一暖色太阳+面光+无缝棚景，三块低模土台仅预览道具。`worst_ndc=0.9488`，所有顶点在画内，3.73 s。 |
| `Preview_02_FlowersReeds.png` | `Clean_02_FlowersReeds.png` | Clean 2400×1500；标注 2600×2080 | **② 野花 + 芦苇/香蒲细节**：White/Pink/Yellow 三种野花（真实比例，稍微 1.05–1.06 实例缩放）+ Reed_A、Reed_B + 3 丛短草作前景比例参照；暖赭桃色棚景更衬白花瓣。pin 1–5 对应标签。`worst_ndc=0.9236`，4.08 s，128 spp。 |
| `Preview_03_Attributes.png` | `Clean_03_Attr_Height_R.png`、`Clean_03_Attr_Wind_G.png`、`Clean_03_Attr_Random_B.png`、`Clean_03_Attr_RawRGB.png` | 每张 clean 1800×1200；标注 2500×2300（2×2 面板） | **③ 属性可视化**：同一组 5 个代表资产（Lush_A、Short_C、Dry_B、Reed_A、Flower_Pink_A）只换纯发射材质。上左 R 全局高度灰度；上右 G=UV0.v 风权重灰度（根黑→叶尖白；花头/穗棒高权重亮白）；下左 B 逐元素随机灰度；下右 RGB 原始合成（根蓝紫→尖黄青，花头/棕穗高权重）。`worst_ndc=0.9469`，Standard 无灯光，192 spp。 |
| — | `Clean_Batch1_Attr_Height_R.png` / `Clean_Batch1_Attr_Wind_G.png` / `Clean_Batch1_Attr_Random_B.png` | 1800×1200 | 首批中间留档（仅 7 种草的通道灰度图；文案/结论以最终 `Clean_03_*` 为准）。 |

- 标注图用 Pillow 12.1.0（系统 Python 3.14）排版：标题、配色渐变条、实例组成说明、1–5 编号 pin、通道公式、实测脚注。除编号 pin 外不改动 clean 原图像素。
- 预览材质是渲染脚本运行时新建的节点：Attribute(`COLOR_0`) + UVMap(`UV0`) → t 渐变 → 两条色带按 COLOR_0.B 混合 → Principled + 部分 Translucent；**不是**源材质，也不属于 GLB/FBX。
- 棚景土台、无缝背景、太阳/面光、实例副本均只在渲染进程内存存在，关闭即消失；未污染 master。

## 4. 机器校验（`Grass_QA.json`，verdict = pass）

运行 `grass_qa.py`（Blender 5.2.3 LTS 内，独立读回已保存文件，不写原始交付件；耗时约 1.05 s）：

| check id | verdict | 内容与关键实测 |
|---|---|---|
| `files_present` | pass | 12 GLB + 12 FBX + blend + 6 clean PNG + 3 标注 PNG 全部存在；PNG 签名/IHDR 合法（8-bit RGB） |
| `blend_assets_contract` | pass | 12 对象；全部 identity、单 mesh 全三角、命名/槽/预算符合；UV0 + COLOR_0(FLOAT_COLOR/CORNER) 齐全；G==v、R==z/H、A==1、落地根 wind=0、最大 wind=1、B 唯一值=元素数；Zmin 误差<1e−7；高度=目标±1e−4 |
| `glb_raw_decode` | pass | 12/12 独立 GLB 容器/二进制解码：glTF 2.0；单 mesh 单 node 无 TRS；材质名/顺序/灰值/doubleSided/无贴图/不透明；accessor 格式；tris 与逐槽预算吻合；bbox +Y up 回投影=源；R/G/B/A 逐顶点核对；法线对齐 CCW 几何法线 min dot=1.0；无退化面；无 NaN/越界 |
| `fbx_raw_binary` | pass | 12/12 FBX 7400 原始二进制解析：各 1 Geometry + 1 Model，3×tris 多边形顶点全部为三角形；顶点数=源；`LayerElementUV "UV0"` 与 `LayerElementColor "COLOR_0"` 均 ByPolygonVertex/IndexToDirect；逐多边形顶点 raw UV.v==raw color.G（差 0.0）、A≡1、颜色/法线范围与索引合法；法线单位且对齐几何法线 min dot=1.0；材质名/灰值与预算一致；Model 名、CullingOff 实测 |
| `reimport_glb` | pass | 12/12 在干净 Blender 场景重新导入 GLB：每件 1 个 mesh、0 灯光/相机；tris=源；材质槽名一致；世界 bbox 与源最大差 0.0 m；UV 层 `UVMap`、颜色属性 `Color`(BYTE_COLOR/CORNER) 均在；导入 V 翻回=R面 wind；线性 G 相对 UV.v 最大偏差 0.004394（8-bit 量化，非原始数据误差） |
| `reimport_fbx` | pass（带导入器色彩空间注意） | 12/12 重新导入 FBX：每件 1 mesh；tris 一致；槽名一致；世界 bbox 与源误差 ≤2×10⁻⁷ m；UV 层 `UV0` 与 `COLOR_0`(BYTE_COLOR) 存在；**注意** Blender FBX 导入器把 raw 线性色按 sRGB 再转线性而变暗（直接读 .color 的 G 与 UV.v 差最大 0.28876）；把导入的 G 做 linear→sRGB 后与 UV.v 最大差仅 0.001961。**raw FBX 原始层实测是线性且精确等于 wind/height；不要拿 Blender 的 FBX 颜色回读值当 raw 值。** |

`Grass_QA.json` 顶层还含：`contract`（通道契约快照）、`fbx_raw` 每件 raw 层范围、`reimport.glb/fbx` 每件（含 `importer_color_notes`）、`render_report`、`limitations`、`checks`、`failed_checks=[]`。**未在 UE 5.9 内实际导入验证**；`reimport_*` 是 Blender 侧闭环证据，不等同于 UE 实机验收。

## 5. 给集成的建议（设计建议，非实测数值）

以下是给 `grass-engineer` / 关卡摆放调密的**起始建议值**，不是帧率或实机测量；请以实际 UE HISM/材质性能测试收敛。所有草类请随机偏航、允许 0.80–1.20 均匀缩放（不要非均匀拉伸，以免破坏风权重/高度语义）。

| 物种 | 推荐 HISM 近景密度（0–12 m 视野核心） | 中景（约 12–25 m） | 建议 cull / 降密 | 备注 |
|---|---|---|---|---|
| 短草 Short_A/B/C | **18–32 丛/m²**（三者混合 1:1:1，随机色相） | 8–16 丛/m² | 约 25–35 m 淡出/切 LOD/地形色底 | 单丛占地约 0.20–0.30 m 宽；贴地铺满可先以 24/m² 试铺；路缘/裸土降到 6–12/m² |
| 丰茂 Lush_A/B | **8–16 丛/m²**（Lush_A 阳光绿密植 9–16；Lush_B 林荫/水岸 8–14） | 3–7 丛/m² | 约 30–40 m | 做草甸主视觉/层次；与短草混铺时总量控制在 ~18–24 丛/m²；每丛 256–300 tri |
| 干草 Dry_A/B | **6–14 丛/m²**（Dry_A:Dry_B ≈ 2:1） | 3–6 丛/m² | 约 30–40 m | 干草坡/秋色地块；可稀疏留土做出枯金层次；小穗/芒细，建议中景 cull 早于 Lush |
| 野花 White/Pink/Yellow | 平均 **0.4–1.5 朵丛/m²**；聚簇斑块内 2–4 /m² | 0.2–0.8 /m² | 约 18–25 m（依显存/填率） | 做颜色点缀不做底面；按斑块 3–7 丛聚集、三色比例 4:3:3；单株 173–180 tri；白花在暖光下需避免背景同为亮米色 |
| 芦苇/香蒲 Reed_A/B | 岸边带 **3–8 丛/m²**（带宽约 0.25–0.9 m 湿岸），Reed_A:Reed_B ≈ 1:1.5 | 1.5–4 丛/m² | 约 35–45 m | 仅沿水线/浅水边成簇；不要把 78–82 cm 的湿地植株混入草甸；可与 P10 水田池边呼应 |

材质/风动建议：
- UE 材质取 `COLOR_0.G` 作为 wind 权重；`COLOR_0.R`（整件高度）或 `TEXCOORD_0.x`（局部 u）做根深→尖亮渐变；`COLOR_0.B` 做逐叶色相/亮度差异或风相位偏移。按线性读顶点色，不要再做 sRGB→linear。
- WPO 可令位移量 ∝ wind（根=0 天然固定），相位 = 实例随机相位 + B；花的花瓣/花心在 0.90→1.0 区间内小幅度摆动即可，花茎本身从 0 渐增，不会整株平移。`COLOR_0.R` 的渐变也可驱动双层色/透光感。
- 材质设 TwoSided、`OpacityMask` 不开（全不透明）；无贴图可省采样。GLB 自带 doubleSided；FBX 依赖导入器/UE 材质设置。UE 材质命名可参考槽名建 Material Instance；草类单槽最省 draw state，花/芦苇按需分槽。
- 全部是 LOD0 级别原始资产；没有 LOD1+、Billboard、风动 impostor；近景 0.1–0.2 m 细看可见平面折面（这是暖色低多边形风格的一部分）。

## 6. 复现步骤（固定随机种子；约 10 s 内可全部重跑）

便携 Blender（不在仓库内）：`C:\Users\Administrator\AppData\Local\Temp\fishing-art-blender\blender-5.2.3-windows-x64\blender.exe`（**Blender 5.2.3 LTS**，build hash e13b728c6880，built 2026-10-22；内置 Python 3.13.13，NumPy 2.3.4；glTF 导出器 Khronos Blender I/O v5.2.41；FBX 导出器随附 io_scene_fbx，binary 7400）。系统 Python 3.14.2：Pillow 12.1.0、NumPy 2.5.2（只用于标注排版，另 `grass_make_sheets.py` 仅 Pillow）。

```powershell
$b='C:\Users\Administrator\AppData\Local\Temp\fishing-art-blender\blender-5.2.3-windows-x64\blender.exe'
# 1) 生成 master + 24 个原始交换件 + Tools/BlenderArt/Grass/grass_build_stats.json
& $b -b --factory-startup --python Tools\BlenderArt\Grass\grass_build.py -- --only all
# 2) 重渲全部 clean 预览（palette / flowers / attr 含 RGB）
& $b -b --factory-startup --python Tools\BlenderArt\Grass\grass_render.py -- --shot all --attr-rgb
# 3) Pillow 排版标注图
python Tools\BlenderArt\Grass\grass_make_sheets.py
# 4) 独立 QA（读回 blend + 解 GLB + 解析 raw FBX + 重导）
& $b -b --factory-startup --python Tools\BlenderArt\Grass\grass_qa.py
```
- 单步调试：`grass_build.py -- --only batch1`（只 7 草）；`grass_render.py -- --shot palette --quick`（1200×675 草稿）。草稿写回同名 clean 文件，正式交付前务必重新跑第 2 步完整分辨率。
- 脚本：`grass_spec.py`（冻结契约/槽名/预算/调色板）、`grass_build.py`（全部参数表与几何）、`grass_render.py`（属性驱动预览与棚景）、`grass_make_sheets.py`（Pillow 标注）、`grass_qa.py`（机器校验）；统计/渲染回执在 `Tools/BlenderArt/Grass/*.json`。
- 确定性：几何与动画权重全由固定 random.Random 种子与参数表决定，重跑几何/拓扑一致；导出文件与 PNG 可能因 Blender/驱动版本或编码元数据不同产生字节差异（本 manifest 的 MD5 对应当前落盘版本）。修改配方后请重跑 `grass_build → grass_render → grass_make_sheets → grass_qa` 并更新 MD5。

## 7. 未达项、限制与原创边界

**已完成并自检**：短草×3、丰茂×2、干草×2、野花×3、芦苇/香蒲×2 共 12 件；全部在给定三角面预算内、没有超支；全部单 mesh 多槽（草类单槽）且每件 GLB/FBX 齐备；UV0+COLOR_0 双通道实际落入 GLB/FBX；属性驱动渐变/三套配色实际渲染并查看；机器 QA `pass`。

**未完成 / 明确边界**：
1. **未做 UE 5.9 导入、uasset、UE 材质/HISM 铺设/FPS 测试**（不在授权范围，只交 raw）。§5 密度是建议区间，不是实测性能。
2. **未做可选三叶草/苔草小丛**（占位名额可选项）；12 件必需项已齐，不为可选项拖延验收。
3. **野花 3 槽、芦苇 2 槽**是对“尽量 0/1 槽”的有意例外：为了 UE 能分槽把花瓣/花心/绿叶及棕褐穗棒明确区分。草类 7 件全部 1 槽。若集成必须压到更少槽，请告知，可在后续 revision 用额外通道替代。
4. **GLB 的 V 翻转**：raw `TEXCOORD_0.y = 1 − wind` 是 glTF 约定与 Blender 导出器的正常行为；不是丢数据。推荐统一用 `COLOR_0.G` 作为风权重；原始 FBX 的 UV.v 不翻、等于 wind。
5. **FBX 导入器色彩空间**：raw FBX 的 `Colors` 实测是线性并精确等于 wind/height/R；但 Blender 5.2.3 的 FBX **导入器**把它当 sRGB 再转一次而变暗（仅影响 Blender 回读显示，不改 raw）。若走 FBX 进 UE，请先用一小件测试目标 UE 导入器是否对顶点色做 gamma；最稳妥的带属性集成路径是 **GLB**。另 raw FBX 顶点是 Z-up/米、Y-up 与 100× 缩放写在 Model 节点变换里；用标准“带变换导入/Convert Scene”流程。
6. **重导颜色精度**：GLB raw 是 uint16 normalized；Blender 重导会用 BYTE_COLOR（8-bit）承接，故重导回读的颜色/风权重有最多约 0.0044 的量化误差（原始 GLB 精度远高于此）。不要以 Blender 重导后的 8-bit 数据做精密风权重测量，raw uint16 才是交付值。
7. **薄壳双面**：叶/瓣为单层开口折叠面，非闭合实体、无厚度；依赖 TwoSided。双面渲染在 UE 可能带来额外过绘制，密度需实测。无 LOD1+、无骨骼/形态键、无动画片段、无碰撞体/光照贴图 UV（UV0 被数据通道占用）。
8. **预览为棚拍说明图**：低模土台/暖色无缝棚景/灯光只服务风格与属性阅读；图中多实例是 HISM 式散布示意，不是可摆放场景资产。属性可视化用 Standard 纯发射，灰度/颜色只表示通道数值，不是最终外观。白花在暖桃背景上对比相对柔和；实际游戏可用冷一点的背景/阴影或略大 MI 对比。
9. 风格协调只做到“查看既有 P10 渲染与项目潮流暖色低多边形方向后在本包内保持同调”，**未做与本机 P10 资产的联合引擎截图**；最终与 P10 水田/鱼/竿同场是否协调由 Lead 在集成验收判断。

**原创来源限制**：所有几何、参数表、配色色板、标注文案与预览棚景由本子智能体原创生成；无外部模型/扫描/贴图/视频素材，无 AI 生成图，无第三方授权义务争议。素材版权归本项目（AI Town P12）所有。本子智能体只写 `Art/Created/Production/Grass/` 与 `Tools/BlenderArt/Grass/`，未 commit。
