# AI Town · 玩家种植水稻美术包 · manifest

> 阶段：未熟稻苗（Unripe）＋成熟水稻（Mature）· 2026-12-26
> 范围：仅本交付目录与 `Tools/BlenderArt/Rice/` 生成脚本。未改 Source / Content / Config / docs，未 commit，未导入 UE。
> 结论先说：**原始资产完成并通过本地几何/导出/渲染自检；UE 5.9 实际导入与 uasset 未执行、未验证。**

## 1. 一眼看完 / 集成推荐

| 项目 | 结果 |
|---|---|
| 主推变体 | **Paddy**（含小水田底座）：`SM_Rice_Unripe_Paddy.glb`、`SM_Rice_Mature_Paddy.glb` |
| 为什么推 Paddy | 水田浅池 + 泥墩 + 浮萍/涟漪让两阶段都一眼读成水生稻作；底座让单丛自带落地与小景，两阶段底座完全相同（1268 tris），换阶段时脚线不跳；成熟株明显高于未熟株，形成成长叙事 |
| 何时用 Clump | 想保留干田格原貌、不要水盘；或省 1268 tris/株（每格 3 株省 3804 tris）。Clump 是去底座后的植株本体，最低点已归 Z=0 |
| 单株规模（Paddy，X×Y×Z） | 未熟 **44.98 × 47.07 × 38.80 cm**；成熟 **55.06 × 49.04 × 52.58 cm**（宽含底座与披叶；高为目标口径） |
| 三株一格的间距可行性 | 参考 `TownEconomyVisuals.cpp` 现有本地偏移 `(72,0) / (-36,62) / (-36,-62)` cm（只读参考，未修改代码）：三中心两两相距约 124 cm，Paddy 最大占地半径约 27.5 cm，放 3 株不会互相压叠；最近一株底座离中心玩家约 47 cm。**仅几何推算，未进引擎实测** |
| 坐标 | 米制；**+Z 上，正面朝 −Y**；原点 = 底座占地中心、地面 **Z=0**；无额外旋转/缩放，节点矩阵为单位（identity） |
| 面数 | 未熟 Paddy **5,180 tris** / 未熟 Clump **3,912 tris**；成熟 Paddy **16,654 tris** / 成熟 Clump **15,386 tris**（均为 LOD0 三角面） |

**预览（全部由本包模型在 Blender 5.2.3 LTS / Cycles 实际渲染，无网图、无占位截图）**

![未熟稻苗](Preview_Rice_Unripe.png)

![成熟水稻](Preview_Rice_Mature.png)

![同框对比](Preview_Rice_Compare.png)

## 2. 文件清单

目录：`Art/Created/Production/Rice/`

| 文件 | 内容 | 大小 |
|---|---|---:|
| `Rice.blend` | 可编辑源文件：集合 `RICE_Unripe` / `RICE_Mature` / `STUDIO`，全部部件独立命名、独立闭合 mesh；内含相机、三灯、暖沙色无缝棚 | 297,993 B |
| `SM_Rice_Unripe_Paddy.glb` | **主推** 未熟＋水田底座，单节点单 mesh 多材质 primitive | 292,660 B |
| `SM_Rice_Mature_Paddy.glb` | **主推** 成熟＋水田底座 | 956,492 B |
| `SM_Rice_Unripe_Clump.glb` | 可选：仅未熟植株（无底座），底部归零 | 217,128 B |
| `SM_Rice_Mature_Clump.glb` | 可选：仅成熟植株（无底座），底部归零 | 880,948 B |
| `Preview_Rice_Unripe.png` | 未熟主视觉：2400×2400，RGB 8-bit，320 spp | 5.41 MiB |
| `Preview_Rice_Mature.png` | 成熟主视觉：2400×2400，RGB 8-bit，320 spp | 5.81 MiB |
| `Preview_Rice_Compare.png` | 两阶段同棚同帧对比：3840×2160，320 spp | 7.93 MiB |
| `Preview_Rice_Mature_Panicle_Closeup.png` | 成熟垂穗特写：1800×1800，256 spp（右前蘖稻穗全入画；属有意拍近景） | 3.04 MiB |
| `Preview_Rice_Unripe_Closeup.png` | 未熟叶部特写：1800×1800，256 spp（上部叶片完整；下部被构图裁出，属有意拍近景） | 3.05 MiB |
| `Previews_QC/` | 每阶段 5 角度（front / threequarter / right / back / top）各 1000×1000，共 10 张；另 `QC_Sheet_Rice_Unripe.png`、`QC_Sheet_Rice_Mature.png` 两张 2376×1800 带标注联络表 | — |
| `Rice_BuildStats.json` | 生成脚本自测：每部件 verts/tris/材质、叶片端点、稻穗峰值/末梢、调色板 | — |
| `Rice_RenderReport.json` | 渲染回执：设备、视图变换、每张图的相机距离/投影 NDC/耗时 | — |
| `Rice_Verification.json` | **独立复核回执**：逐壳拓扑、逐 GLB 解析、PNG IHDR、MD5/SHA-256、GLB 重导入结果 | — |
| `manifest.md` | 本文件 | — |

脚本目录：`Tools/BlenderArt/Rice/`

| 脚本 | 作用 |
|---|---|
| `rice_build.py` | 全程序化建模 → 保存 `Rice.blend` → 导出 4 个 GLB → 写 `Rice_BuildStats.json`（核心生成器，约 44 KB） |
| `rice_render.py` | 打开源 blend，配置 Cycles/OPTIX，投影自适应取景并渲染全部预览；`--shot quick` 可单张试渲 |
| `rice_verify.py` | 独立读回 blend + GLB 做复核，写 `Rice_Verification.json`（Blender 内运行；纯 Python 可跑 GLB/PNG 部分） |
| `rice_make_qc_sheets.py` | 用 Pillow 把 10 张 QC 视角拼成带标注的联络表 |

### 2.1 核心文件校验和

| 文件 | MD5 | SHA-256 |
|---|---|---|
| `Rice.blend` | `386a458914e97e098fc40ba15f0d997e` | `e81c1e05173e3db7c188cb19cacc8853ae390d91554995319526b6fc99f2a89c` |
| `SM_Rice_Unripe_Paddy.glb` | `9cf5216ae02e2e88949df17d90e569db` | `a0aacaa4c8eea5b124a48ab314f5296272b4f0368bcbb06d69fe8a6eba25f2f1` |
| `SM_Rice_Mature_Paddy.glb` | `d83def4be929946a1f24d727df919c81` | `0f3104b06e63a35c25a9cc1518fcec114b7bb151c16331a0de062c664a210902` |
| `SM_Rice_Unripe_Clump.glb` | `a1de2b403214056b483fc1f46bc2dad8` | `1233b7f1d54c3ee496ea88550fbacd4f30bf91ff6013bcba49235d9d92310d9e` |
| `SM_Rice_Mature_Clump.glb` | `8324b741c0cb6cd2d837c4aa0e1832a6` | `4ce532bd5312eec31ca7271514a8c9be1b5848e6d7eac28a2cd32a042b86c546` |

PNG 的逐文件 SHA-256 在 `Rice_Verification.json` 的 `png_audit` / `png_audit_qc`。

## 3. 规模、尺寸、轴向、原点（精确口径）

单位：Blender 场景单位 1 BU = 1 m；`scale_length=1.0`。下表 bbox 为源 blend 中根节点归零后的**世界轴对齐包围盒**（含全部壳；米，后附 cm）。

### 3.1 未熟 / 成熟 Paddy（推荐）

| 项 | Unripe Paddy | Mature Paddy |
|---|---|---|
| BBox min (m) | `(-0.211747, -0.237967, 0.000000)` | `(-0.274017, -0.232655, 0.000000)` |
| BBox max (m) | `( 0.238031,  0.232771, 0.388041)` | `( 0.276557,  0.257787, 0.525837)` |
| 尺寸 X×Y×Z (cm) | **44.98 × 47.07 × 38.80** | **55.06 × 49.04 × 52.58** |
| 高度（Z） | 38.80 cm（目标 25–40 cm ✔） | 52.58 cm（目标 40–55 cm ✔） |
| 最低点 | Z = 0.000000（土埂底面） | Z = 0.000000（土埂底面） |
| 原点 / 脚底 | 原点在底座几何中心的 Z=0 地面点；底座绕 Z 平放 | 同上；与未熟阶段同一套底座（同一 1268 tris、同一轮廓与材质） |
| Blender 网格顶点数 | 2,658（共享顶点，编辑态） | 8,791 |
| 三角面 LOD0 | **5,180** | **16,654** |
| GLB `POSITION` 数（硬边法线拆分后） | 10,480 | 35,068 |
| GLB 节点 / mesh | 1 节点 `SM_Rice_Unripe_Paddy`，无变换 | 1 节点 `SM_Rice_Mature_Paddy`，无变换 |
| Blender 材质槽（=GLB material 数） | 12 | 18 |
| 独立闭合壳数 | 34（全部朝外） | 232（全部朝外；多壳来自 135 粒谷与每根枝） |

**部件与三角面拆分**

| 组成 | Unripe | Mature | 说明 |
|---|---|---|---|
| 水田底座（两阶段相同） | **1,268 tris** | **1,268 tris** | 土埂土台 Bank 356；水体透镜 Water 288；中央泥墩 Mound 214；4 条环形涟漪 Ripple 272；3 片圆浮叶 Pad 138；合计 10 个独立部件（654 verts） |
| 分蘖茎 Stem | 780 tris / 6 根 / 402 v | 780 tris / 6 根 / 402 v | 6 边截面、微弯渐细，底端埋入泥墩顶面下（Z_BASE=0.0302 m），顶点为封闭圆头 |
| 长叶 Leaf | **3,132 tris / 18 片** | **2,958 tris / 17 片** | 每片独立闭合厚叶；截面 8 点、沿轴 11 环＋尖顶；折脊(V 折)＋两侧下垂给出方向与弯度。未熟：Flag 5、Mid 6、Low 4、Young 2、生长芽 1；成熟：Flag 6、Mid 5、Low 6 |
| 稻穗穗轴+一次枝 Panicle Stalk | — | **3,548 tris / 6 个对象**（1,902 v） | 每个对象含弯垂主穗轴(6 边管)＋沿轴互生下垂短枝(4 边管)；暖草金色 |
| 谷粒 Grains | — | **8,100 tris / 135 粒**（6 个按穗分组的对象） | 6 个成熟分蘖各 1 穗（T1/T2/T3/T4/T5/T6）；每粒 6 边×5 环鼓腹纺锤形，60 tris/粒；含逐粒随机抖动后长约 **2.4–3.0 cm**、最大直径约 **1.4–1.8 cm**（夸张到缩略图可读的饱满谷粒）；三色金：FDC03A / E99624 / FFD765 |
| **合计** | **5,180 tris / 2,658 v / 34 对象** | **16,654 tris / 8,791 v / 45 对象** | |

**成熟株稻穗实测（源几何）**：6 穗峰顶 Z = 0.4044–0.5015 m，主穗轴末梢 Z = 0.305–0.387 m，即每穗先上扬后明显下垂，末梢低于峰值约 7.6–10.1 cm；含垂挂谷粒后轮廓垂到约 Z≈0.28–0.38 m。穗主轴长 Lr = 0.235–0.300 m。未熟株最高 leaf_01 顶 Z=0.388 m；成熟株最高 leaf_01 顶 Z≈0.524 m、最高穗峰 Z=0.5015 m。逐叶端点坐标在 `Rice_BuildStats.json → unripe.leaf_tips / mature.leaf_tips / mature.panicles`。

### 3.2 可选 Clump（无底座）

| 项 | Unripe Clump | Mature Clump |
|---|---|---|
| BBox min / max (m) | `(-0.20844,-0.23797,0)` .. `(0.23803,0.23277,0.35873)` | `(-0.27402,-0.23266,0)` .. `(0.27656,0.25779,0.49627)` |
| 尺寸 X×Y×Z (cm) | **44.65 × 47.07 × 35.87** | **55.06 × 49.04 × 49.63** |
| 三角面 / 源顶点 / GLB POSITION | **3,912 tris / 2,004 v / 7,920** | **15,386 tris / 8,137 v / 32,508** |
| 材质数 | 4（UnripeDeep/Fresh/Lime/Stem） | 10（Ripe* 5 种叶/茎/穗轴/3 色谷） |
| 原点与落地 | 由带底座几何整体沿 −Z 平移：未熟 −0.02931 m、成熟 −0.02956 m，使**最低可见顶点 Z=0**；原点仍为 X/Y 包围盒设计中心（≈ paddy 中心），茎脚/最低叶尖落在 Z=0 | 同左（−0.02956 m） |
| 备注 | 无土、无水体、无浮叶；茎底端仍为原来嵌入泥墩的圆截面，放在硬地面上时底部是被地面遮住的封口 | |

### 3.3 坐标与朝向（写明）

- **建模/源文件坐标系**：右手系，+X = 观者右、+Y = 后、+Z = 上；**正面 = −Y**（英雄机位位于 −Y 一侧略偏 +X，方位角 +22°，俯角 +17°）。
- **原点**：所有 Paddy 变体是 (0,0,0)= 底座占地中心的地面点；实体最低 Z 恰为 0（测试 `min_z_is_zero=True`）；Clump 同原点 XY、最低点也归 0。
- **导出轴向**：GLB 是标准 Khronos glTF 2.0，**+Y up**；导出器已把坐标烘进顶点，节点无旋转/平移/缩放。映射：`gltf(x, y, z) = blender(x, z, −y)`。例：未熟 Paddy GLB bbox `[-0.21175, 0, -0.23277] .. [0.23803, 0.38804, 0.23797]`；成熟 `[-0.27402,0,-0.25779] .. [0.27656,0.52584,0.23266]`。验证脚本做往返映射，误差 ≤ 0.000005 m。
- **`.blend` 展示布局**：`RICE_Unripe_Root`、`RICE_Mature_Root` 两个 Empty 仅为同屏并排查看而分别放在 X=−0.27 m / +0.27 m；子部件局部坐标仍为上面的规范坐标。导出脚本会临时把根归零后再导出，所以 GLB 本身在原点。做后续编辑请把子部件当规范坐标，或把根移回 0。
- **姿态**：静态 A/T-pose 无关；无骨架、无动画、无形态键。两阶段各自摆放的叶/穗方向不同（非同一套拓扑简单变色）。

## 4. 材质 / 贴图

- **无贴图、无 UV、无外部依赖**：未使用任何图片/HDR/外部模型；`images=0, textures=0`，GLB 仅内嵌一个 BIN。材质全部是 Principled BSDF 的纯色因子 → glTF `pbrMetallicRoughness`（`baseColorFactor` 线性 RGBA、`roughnessFactor`、`metallicFactor=0`、`alphaMode=OPAQUE`；无 clearcoat/transmission/emissive 扩展，`extensionsUsed=[]`）。
- 全部面平直着色（硬边法线），不依赖 auto-smooth modifier；造型的明暗层次来自折面、折脊与三色渐变，而非法线贴图。
- 下表 sRGB hex 为材质 `Base Color` 从线性回算的展示值；roughness 直接取 Blender/GLB 因子（小数位四舍五入）；metallic 全 0。

| 材质名（Blender = glTF） | sRGB | Roughness | 使用阶段/部位 |
|---|---|---:|---|
| `MAT_Rice_UnripeDeep` | `#1B9557` | 0.56 | 未熟 深翡翠绿：低垂老叶、幼株深叶（5 片叶对象） |
| `MAT_Rice_UnripeFresh` | `#35BF58` | 0.54 | 未熟 鲜绿中层叶（5 片） |
| `MAT_Rice_UnripeLime` | `#98DA55` | 0.52 | 未熟 嫩黄绿：顶生旗叶/新叶/芽（8 片） |
| `MAT_Rice_UnripeStem` | `#79CB68` | 0.52 | 未熟 6 根茎 |
| `MAT_Rice_RipeFresh` | `#2FB454` | 0.55 | 成熟 鲜绿旗叶/中层（6 片） |
| `MAT_Rice_RipeFresh2` | `#1E9D62` | 0.55 | 成熟 玉绿中层叶（4 片） |
| `MAT_Rice_RipeLime` | `#8FD052` | 0.52 | 成熟 黄绿新叶/旗叶（3 片） |
| `MAT_Rice_RipeDeep` | `#178F54` | 0.56 | 成熟 深绿披叶（1 片） |
| `MAT_Rice_RipeOlive` | `#C4AE43` | 0.56 | 成熟 老叶黄绿/橄榄金转色（3 片低叶） |
| `MAT_Rice_RipeStem` | `#86C25B` | 0.52 | 成熟 绿色茎/秆（6 根，托起稻穗） |
| `MAT_Rice_RipeStraw` | `#E8BB4C` | 0.48 | 成熟 暖草金穗轴＋枝（6 个对象） |
| `MAT_Rice_RipeGold` | `#FDC03A` | 0.36 | 成熟 谷粒主金：69 粒 / 4,140 tris |
| `MAT_Rice_RipeAmber` | `#E99624` | 0.38 | 成熟 谷粒暖赭琥珀：30 粒 / 1,800 tris |
| `MAT_Rice_RipeLight` | `#FFD765` | 0.34 | 成熟 谷粒亮香槟金：36 粒 / 2,160 tris |
| `MAT_Rice_PaddySide` | `#8A5837` | 0.78 | 两阶段 土埂暗侧壁 |
| `MAT_Rice_PaddyRim` | `#B77D4B` | 0.72 | 两阶段 土埂亮暖陶土肩/沿 |
| `MAT_Rice_PaddyBowl` | `#6B4429` | 0.86 | 两阶段 池内湿泥暗壁 |
| `MAT_Rice_PaddyMud` | `#6E472B` | 0.74 | 两阶段 中央泥墩侧/底 |
| `MAT_Rice_PaddyMudtop` | `#8D5D39` | 0.72 | 两阶段 泥墩顶面（茎丛长出点） |
| `MAT_Rice_Water` | `#25B4C6` | 0.10 | 两阶段 浅池不透明青绿水面（仅低粗糙度，无折射/透明，避免排序问题） |
| `MAT_Rice_Ripple` | `#BFF2EE` | 0.22 | 两阶段 4 条细涟漪高光管 |
| `MAT_Rice_Pad` | `#62C586` | 0.46 | 两阶段 3 片小圆浮叶 |

> 谷粒三色分配：每穗的顶粒与侧粒按固定模式交替使用 Gold / Amber / Light（同一粒所有面同色，平直着色产生明暗切面）；GLB 中按材质合并为 3 个 primitive（Gold 69 粒=4,140 tris、Amber 30 粒=1,800 tris、Light 36 粒=2,160 tris；总 135 粒 = 8,100 tris）。完整色值与节点回读见 `Rice_Verification.json → blend_audit.material_node_audit`。
>
> 底座共用 8 个材质，在 GLB 中与植株合并为一个 mesh 的多个 primitive；Paddy Unripe 12 primitive = 8 底座＋4 未熟；Mature 18 = 8 底座＋10 成熟；Clump Unripe 4、Mature 10。

## 5. 复现方法（实际运行记录）

**实际工具状态**

- 本机预装环境里没有可用 Blender：PATH 无 `blender`；`blender_viewport(op="status")` 后端 9877 在跑但 Blender addon 127.0.0.1:9876 不在线；`blender_viewport(op="launch", dry_run=true)` 报「没找到 blender.exe」。因此**未使用 GUI / 插件建模通道**，也未修改共享插件配置。
- 实际成功的建模与渲染工具：**仓库外便携版 Blender 5.2.3 LTS（Windows x64）**，无头 `-b` 模式；路径 `C:\Users\Administrator\AppData\Local\Temp\fishing-art-blender\blender-5.2.3-windows-x64\blender.exe`（build date 2026-10-22，build commit e13b728c6880），内置 Python 3.13.13。首次另尝试下载官方 4.5.18 便携包无进展后放弃，未用于任何产物。
- 渲染：Cycles，`scene.cycles.device='GPU'`，**OPTIX / NVIDIA GeForce RTX 5070 Ti**，OptiX 降噪开；`view_transform=Standard`、`look=None`、`exposure=-0.40`；主视觉/对比 320 spp、特写 256 spp、QC 96 spp；色彩管理回执写在 `Rice_RenderReport.json`。实测本轮耗时：主视觉未熟 11.2 s、成熟 11.6 s、对比 17.2 s、特写 6.9/5.6 s、QC 每张约 1.1–1.2 s（仅本机条件）。工具为通用 Blender，不是本交付包随附的二进制；脚本只用 bpy/bmesh/mathutils/标准库。

**一条龙重跑（PowerShell，在仓库根 `D:\ai_game`）**

```powershell
$BLENDER = 'C:\Users\Administrator\AppData\Local\Temp\fishing-art-blender\blender-5.2.3-windows-x64\blender.exe'
& $BLENDER -b --factory-startup -P Tools\BlenderArt\Rice\rice_build.py
& $BLENDER -b -P Tools\BlenderArt\Rice\rice_render.py -- --shot final
& $BLENDER -b -P Tools\BlenderArt\Rice\rice_verify.py
python Tools\BlenderArt\Rice\rice_make_qc_sheets.py    # 仅重拼 QC 联络表，需要 Pillow（本机系统 Python 3.14 + Pillow 12.1.0）
```

- 随机性：`rice_build.py` 固定 `random.Random(20261226)`（未熟）与 `Random(20261227)`（成熟）；无外部数据。重复生成会得到同一几何/颜色；渲染耗时、PNG 字节哈希可能因驱动/版本有小差。
- 只改某张预览：`& $BLENDER -b -P Tools\BlenderArt\Rice\rice_render.py -- --shot quick --stage unripe --res 1000 --samples 64 --out D:\somewhere\test.png`（可加 `--az --elev --margin --lens`）。`rice_render.py` 只读打开 `Rice.blend`，不覆盖源文件。
- 脚本入口/参数/路径都在文件头 docstring；`rice_build.py` 从自身位置推导仓库根，不写仓库外路径（临时日志除外）。

## 6. 验收自检（已实际执行）

### 6.1 数值自检（见 `Rice_Verification.json`，`rice_verify.py` 实际读回）

| 检查 | Unripe | Mature |
|---|---:|---:|
| 独立 mesh 部件数 | 34 | 45 |
| 顶点 / 三角面 | 2,658 / 5,180 | 8,791 / 16,654 |
| 开边 `boundary_edges` | **0** | **0** |
| 非流形边 `nonmanifold_edges` | **0** | **0** |
| 孤立边 / 孤立点 | **0 / 0** | **0 / 0** |
| 退化面 / 零面积三角 | **0 / 0** | **0 / 0** |
| 非有限坐标 | **0** | **0** |
| 连通闭合壳数 / 其中朝内（有符号体积≤0） | 34 / **0** | 232 / **0** |
| 原地最小 Z | 0.0 m | 0.0 m |
| 全部阶段 `pass` | **true** | **true** |

- **逐壳定向**：每个闭合壳有符号体积均为正（法线朝外）；材质槽全部有效，使用材质 12 / 18 个，无黑色材质（所有 Base Color 亮度正常），无任何 image texture 节点。
- **GLB 独立解析**（Magic/版本/长度/分块/JSON 名称）：4 个文件均单节点、单 mesh、无 TRS、无外部 URI、内嵌 BIN，所有 primitive 有 `NORMAL`、无 `TEXCOORD`、无贴图图片、全 OPAQUE α=1、metallic=0；三角面与外接 BBox 与源模型一致（回算误差 ≤ 0.000005 m）。
- **GLB 回读闭环**：把每个 GLB 重新导入空白 Blender 场景，均得到 1 个 mesh 对象、同名材质与完全相同 tris / bbox：Unripe Paddy (5180, True)、Unripe Clump (3912, True)、Mature Paddy (16654, True)、Mature Clump (15386, True)；`all_glb_pass=true`。
- **PNG 自检**：主视觉/对比/特写均为 RGB 8-bit PNG 真彩色（非透明、非灰度），尺寸见 §2；预览全部是在 Cycles 中对本包生成的 `Rice.blend` 实际出图，未使用外部图片或占位截图。

### 6.2 视觉自检（本人实际打开最终 PNG 检查）

- **轮廓与语义**：未熟 = 多方向拱出的带状长叶＋中央直立嫩旗叶＋分蘖小丛，叶片从深翡翠/鲜绿到嫩黄绿三层；成熟 = 同一丛形基础上 6 根绿秆托起 6 串明显弯垂的金色稻穗，135 粒饱满谷粒成串悬垂，底部仍保留 17 片有分量的绿叶（含 3 片老叶橄榄金转色）。两阶段高度差约 13.8 cm、轮廓/主色一眼可分。
- **构图**：主视觉投影实测最大 NDC 未熟 **0.8400**、成熟 **0.8396**、对比 **0.8330**、10 张 QC **0.8762–0.8770**（均 ≤1，四边留白完整无切边；NDC 计算含全部顶点）。同棚同灯同机位使两阶段可直接对比；对比帧两株根节点并排于 X=∓0.27 m、同地面 Z=0。
- **多角度**：亲自查看每阶段 front / 3/4 / right / back / top 及两张联络表；**未见缺面破洞、背面漏面、黑材质、脱离悬空的部件或明显穿插穿帮**。茎脚被泥墩遮住，叶基/谷粒与茎枝的相接处在多角度下均连贯。由背后/侧面可见穗轴与谷粒仍成串连接，顶部视角可见 18/17 片叶在茎周围 360° 有方向的放射，水面与浮叶/涟漪正常显示。
- **艺术方向**：低多边形圆润手办比例；暖砂棚、暖主光、饱和金/翠绿与青色水面和 AI 小镇暖色低模一致；大面积色块尺度在缩略图仍可读（谷粒约 2.5 cm 级别，未做细碎纹理/高频噪点）。
- **分级局限如实说**：未熟的轮廓本质上是「稻苗/草丛」——它的稻作身份主要靠水田底座、分蘖结构与成熟阶段的穗形完成闭环；它不包含抽穗前的幼穗或杂草级细节。成熟阶段最清晰。

## 7. UE 5.9 集成说明（建议；未在引擎验证）

1. **没有交付 uasset**：本轮未启动 UE、不写 `Content/`、未做 uasset。GLB 为标准 2.0，可经 UE Interchange / glTF 导入；若导入器有版本兼容问题可再走离线 FBX 重导，但不包含在本包已验证范围。
2. 建议把 `SM_Rice_Unripe_Paddy.glb` / `SM_Rice_Mature_Paddy.glb` 导入到 `Content/AITown/Art/Created/Rice/`（或由 lead 指定目录）；单个 GLB 即一个静态 mesh（多材质 section），不要勾选动画/骨骼相关项。
3. **Uniform scale 1.0、位置在田格地面、yaw 任意**：源为真实米制；导入后先在编辑器核对包围盒：未熟约 **44.98 × 47.07 × 38.80 cm**、成熟约 **55.06 × 49.04 × 52.58 cm**。若编辑器读到的是 0.39 m 高而非 38.8 cm，说明导入单位未转 cm，请乘 100；若模型上下颠倒，说明导入器按 Blender Z-up 原样读 GLB，需设 +X 旋转 90° 或重新导出 Y-up。**这些是通用排障建议，该 UE 版本实际行为未测。**
4. 建议将轴心/Pivot 设为包围盒底中心（GLB 原点已是该点）；放置高度使 bbox 最低 Z 与田格地面贴合即可，不要额外埋入或抬高。参考现有占位 `TownEconomyVisuals.cpp`（只读）：三株偏移 `(72,0), (-36,62), (-36,-62)` cm；本资产最大占地约 55×49 cm，三套 124 cm 中心距可容纳，但原占位在土壤圆盘上有 +Z 偏移，实际落地高度以关卡地面为准。三株可适当绕 Z 旋转 0/120/240° 作变化（未实机验证）。
5. 导入材质：GLB 的 12/18 个材质是纯因子色，开启导入材质即可得到分 section 的颜色。若 UE 的 glTF 材质图默认没有应用因子色，直接按 §4 表建 Material Instance / 常量色材质按名字替换即可；无贴图需要拷贝。
6. 替换逻辑（供 lead 自行实施，本包不改代码）：未熟→成熟切换时建议对同一株位替换静态 mesh 为对应阶段；两阶段 Paddy 底座一致，切换不会移动脚底。若当前玩法有「0→100% 生长」的连续缩放/缩放插值，本包只有两个离散阶段，不含生长 blend/morph；可由玩法按 readiness 切成熟资产或自行插值 scale（未验证）。

## 8. 限制与未完成项（如实）

- **未做 UE 导入**：无 uasset、无引擎内截图、无 PIE/性能实测；材质在 UE 默认光照下可能与 Cycles 预览的饱和度/反光观感不同（预览为 Standard + 曝光 −0.4 的暖棚照明）。
- **无 LOD / 无动画 / 无骨骼 / 无 UV / 无碰撞体/导航设置**：如果一格 3 株满放，成熟 Paddy 约 3×16,654≈49,962 tris、未熟约 3×5,180≈15,540 tris；对当前小规模场景应可接受但未做引擎帧率验证。
- **水为不透明低粗糙度材质**：在 Cycles 有反射高光但无真实折射/透明；UE 里是否有相近高光取决于其光照与粗糙度处理。
- **自交/穿插口径**：本包是按出图与游戏资产标准做的多闭合壳组合件；叶鞘抱茎、茎根入泥、谷粒挂在枝上、邻粒/邻叶的轻微接触交叠是设计内的可见隐藏装配。已证每壳闭合、朝外、无退化；**未声称全模型三角级零自交**，也未做 3D 打印级布尔合并。
- **风格化而非植物志精度**：谷粒放大增粗、叶片较宽厚、只 6 个分蘖/穗；未熟阶段没有花序，稻作辨识更多依赖水田底座与阶段对比。叶尖在前后重叠处偶尔形成分叉剪影（如未熟左前两片绿叶），已在三视/五视检查中确认不是破面；若集成时在极近距离特写觉得像裂叶，可改 `UNRIPE_LEAVES` 中对应方位角或在引擎旋转整株。
- **Paddy 底座占 1268 tris/株且视觉占位较大**：若田格已有其它地表装饰或不想显示水盘，请用 Clump 变体（tris 更少、无底座），但会失去「水田」语境且更接近普通草丛。
- **可复现性依赖便携 Blender**：脚本不需要插件，但未在 Blender 4.5 实测；本机实际验证版本为 5.2.3 LTS。PNG 字节哈希可能随显卡/Blender 小版本变化。

## 9. 来源与授权

- **全部原创**：几何（每片叶、每根茎、穗轴/枝、谷粒、土台/水体/泥墩/涟漪/浮叶）、程序参数、配色、材质、棚拍布景与全部预览图均为本次任务新生成；未拷贝、未导入、未再分发任何 KayKit 模型/贴图或其它第三方模型、图片、HDRI、字体（QC 联络表仅用 Windows 自带显示字体栅格化文字，不随包分发字体文件）。
- 参考仅限风格方向：阅读了本仓库 `Art/TownShots/ResidentialV3_Hero.png`、`P9-Rice-*.png`（当前占位外观）与 `Source/AITown/TownEconomyVisuals.cpp`（只读占地/高度背景），以及 `Art/KayKit/README.md` 的许可说明；没有使用 KayKit 的像素/几何/UV/贴图作为本资产内容。
- 本交付包（模型、GLB、脚本、预览）为项目自有原创成果，可按项目需要以 **CC0-1.0 / 与 AI Town 项目一致的自有资产条款** 使用、修改与再分发；不附带第三方担保。Blender 是生成工具（GPL，仅运行时使用，未复制其二进制入包）。
- 作者：AI Town 建模美术子智能体 `rice-artist`（委派于 `lead`），2026-12-26。未创建 git commit。
