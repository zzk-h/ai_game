# AI Town · Fishing｜普通鱼与原创木质钓具道具包 · manifest

- **版本 / 状态**：v1.0 · 2026-12-26 · raw 资产（GLB + `.blend`）与实拍预览已落盘；**未导入 UE、未生成 uasset、未接入游戏代码、未 commit**。
- **作者 / 许可**：AI Town 建模美术子智能体 `fish-artist`。几何、材质配色与预览均为本项目原创制作（详见 §7）。
- **交付根目录**：`D:\ai_game\Art\Created\Production\Fishing\`；生成脚本位于 `D:\ai_game\Tools\BlenderArt\Fishing\`。除这两处外未写入/修改任何 `Source`、`Content`、`Config`、`docs` 或其他子智能体文件。

## 1. 先看成品

| 预览 | 内容 |
| --- | --- |
| `previews/fish_states.png` | **主图**：未熟（左，青灰/银蓝）与成熟（右，暖橙/金色）同框；来自两枚独立 GLB 的 Cycles 实际渲染，底部标注配色/面数 |
| `previews/fish_unripe.png`、`previews/fish_ripe.png` | 两态各一张 3/4 英雄特写，附配色色卡（色值为 authored sRGB） |
| `previews/rod_bobber.png` | 蜂蜜橡木/胡桃木/黄铜原创钓竿，垂线末端挂独立红白浮漂；附木料与金属配色 |
| `previews/fish_at_waterline.png` | 场景化水面展示：不透明水面遮住下半身，仅露上半身仍可凭色带、背鳍、胸鳍、眼睛分辨两态 |
| `previews/clean/*_raw.png` | **无文字、无排版遮盖**的 Cycles 原始渲染；排版海报是在这些原图上加标题/页脚色卡，不是模型的一部分 |

> 预览里的水洼、涟漪、光点、聚光与排版均只是展示舞台（`STG_*`，只在 `.blend`/渲染脚本中），**不在任何 GLB 里**。

## 2. 交付文件与校验值

### 2.1 模型资产

| 文件（根目录） | 内容 | 字节 | SHA-256 |
| --- | --- | ---: | --- |
| `Fish_Normal_Unripe.glb` | 普通鱼·未熟待收，独立静态网格 `GEO_Fish_Normal_Unripe` | 74,152 | `fdd8fcf8686d66cd06fbcf375619177edc38c6794d7c8601a29243082ec30504` |
| `Fish_Normal_Ripe.glb` | 普通鱼·成熟可收，独立静态网格 `GEO_Fish_Normal_Ripe` | 74,044 | `43eb17f9e76c19c16f167ac1cf848b971ac48b189b586a054b4e0d453bb8f608` |
| `Prop_FishingRod.glb` | 完整钓竿：握把+尾塞+飞钓线轴+弓形竿身+5 导环+**静态外露线**+线尾黄铜环 | 129,108 | `630e925558d36fc2eb6373c870a11f88ccacf64fd8825c901204b76da7962f67` |
| `Prop_FishingRod_Core.glb` | 钓竿核心（推荐绑手）：同上竿体/线轴/卷线，但**不含外露钓线/线尾环** | 113,744 | `56554ec1426f3187e683c61c3267c591472ebec45ec2f4ef9a9b07588e636eab` |
| `Prop_Bobber.glb` | 独立红白 bobber：红顶、象牙白底、黄铜顶针/顶环/配重尾针 | 21,260 | `303846e99d99b1471fb63acb4274e4cef50cf32963e05062009b716ba3da20ef` |
| `FishingAssets.blend` | 源文件：25 个材质、全部网格、Cycles 演示舞台；**打开即见双鱼主图摆位**（见 §3.5） | 342,344 | `0f23ce6b0b1e24f81f3563e970c396fcbaaece7b1bd3829adf1479e84ac4e81a` |

### 2.2 预览 PNG（均来自本包模型的真实 Cycles 渲染）

| 文件 | 尺寸 | 字节 | SHA-256 |
| --- | --- | ---: | --- |
| `previews/fish_states.png` | 1680×1232 | 1,379,892 | `9850a9a266d0568822095919bc0924d876dd2bd196b32d617a96b54ba57d33d2` |
| `previews/fish_unripe.png` | 1500×1216 | 1,155,972 | `03bde81444575b3d50e48a0f29a28eb245de3dedfd9f8b55edc39f52967a43b2` |
| `previews/fish_ripe.png` | 1500×1216 | 1,157,027 | `8eadbae5e85f5190c7468d994df5354f5793e4a9bb814ad7b504c44ba2ea088c` |
| `previews/rod_bobber.png` | 1760×1244 | 1,373,374 | `03639feb30e129634615bb4081b109ba1acc13f5368ada072ad5afb52f44f310` |
| `previews/fish_at_waterline.png` | 1680×1080 | 1,334,160 | `dafa51e31288bab57624d2b252ffe44e3300701508b67c776c3a16f91190f195` |
| `previews/clean/fish_states_raw.png` | 1680×1080 | 1,615,748 | `52557202060683159400ec0677871a2440d5911030df60267f54e8eb66252b3e` |
| `previews/clean/fish_unripe_raw.png` | 1500×1060 | 1,348,530 | `6c5ea9234bd6df49eab986b121eb3a929c090f3608ce2da6df5a8c2544f6164f` |
| `previews/clean/fish_ripe_raw.png` | 1500×1060 | 1,356,016 | `7c6498dfaaeaca1072f9a8abd25b1a9fda76ae54d4b6460f49679f94f2670868` |
| `previews/clean/rod_bobber_raw.png` | 1760×1088 | 1,586,686 | `851f0570ca4b06e95718ff1f7dc507c1be3c26ab492b7b1dc372c34799b07047` |
| `previews/clean/fish_at_waterline_raw.png` | 1680×1080 | 1,628,509 | `ee7928fa69c6e78f1624ac09c58321d3ce7e5c64bac5cea8a4048f81eb3d09fa` |

- 清洁原图：5 次渲染分别为 2.31 / 1.84 / 1.83 / 2.14 / 2.03 秒（RTX 5070 Ti，Cycles **OPTIX GPU**，160 samples，自适应阈值 0.012，降噪 ON；完整回执 `qa/render_receipts.json`）。
- 色彩管理：**Khronos PBR Neutral，曝光 −1.25 EV**，世界色温柔暖棚拍灯。草稿中 AgX 显灰粉、−0.8 EV 仍过淡，已弃用；预览观感受 Blender 灯光影响，**authored sRGB 以 §4 为准**。
- 标注海报：`compose_fishing_panels.py` 在清洁原图上下加标题/页脚（2× 超采样 Pillow 排版），没有重绘或修改鱼/道具像素来“修形”。

### 2.3 生成与验证脚本（`D:\ai_game\Tools\BlenderArt\Fishing\`）

| 脚本 | 作用 |
| --- | --- |
| `fishing_spec.py` | **冻结规格**：调色板 sRGB/粗糙度/金属度、材质槽顺序、资产清单与原点/轴向约定、拓扑门、浮漂挂接常数 |
| `fishing_meshlib.py` | 纯 Python 自写低模几何库：旋转体/椭球/环面/闭壳枕状鳍/沿路径微管/Catmull-Rom；每壳生成后立刻做有向边平衡、闭合、符号体积定向检查 |
| `build_fishing_art.py` | Blender 无头构建：材质、全部壳、`from_pydata`、平滑法线、GLB 导出、`.blend` 保存、`qa/mesh_audit.json`（含逐壳统计、材质面数、包围盒） |
| `render_fishing_previews.py` | Cycles/OPTIX 棚拍：五镜头、灯光/水洼舞台、投影 NDC 自检、渲染回执照、重存摆好双鱼的 `.blend` |
| `validate_fishing_assets.py` | **独立验证**：解析 GLB 二进制/JSON + 在全新空场景逐个重新导入 Blender；对比面数、槽顺序、alpha/透明、法线、尺寸；写 `qa/glb_validation.json` |
| `compose_fishing_panels.py` | Pillow 标注海报排版（只读 clean 原图） |

复现：`blender.exe -b --factory-startup --python build_fishing_art.py` → `blender.exe -b --factory-startup --python render_fishing_previews.py -- --save-stage` → `blender.exe -b --factory-startup --python validate_fishing_assets.py` → `python compose_fishing_panels.py`（前两条的路径按本机脚本目录；`compose` 用带 Pillow 12.1 的系统 Python 3.14）。

### 2.4 QA 存证（`qa/`）

`mesh_audit.json`（逐资产 Blender 实测 + 逐壳闭合/体积/面材质统计 + 最终 blend/GLB 哈希）、`glb_validation.json`（每 GLB 的 JSON/accessor/材质因子 + 重导入包围盒与法线检查，`overall_pass: true`）、`render_receipts.json`（每镜头 NDC、分辨率、采样、耗时）、`build_log.txt` / `render_log.txt` / `validate_log.txt`（最终成功日志）。

## 3. 轴向、原点、尺寸、面数（Blender 实测）

### 3.1 坐标口径

- 源场景与 GLB 在 Blender 重新导入后：**右手系、米、+Z 上**；鱼 **+X = 鼻尖/前进方向**，背鳍朝 +Z，Y 为左右。1 BU = 1 m，`scale_length=1.0`。
- 单位 `FishingAssets.blend` 均为 identity mesh data；所有 GLB 节点平移 `[0,0,0]`、旋转单位四元数、缩放 `[1,1,1]`（验证通过）。
- 原始 GLB 容器按 glTF 2.0 **+Y up** 存储：`glTF X = Blender X`、`glTF Y = Blender Z`、`glTF Z = −Blender Y`。下表全部为 **Blender 源坐标/源米制**。UE glTF 导入器通常会还原为 Z-up，但**本包未做 UE 实导验证**，以实际导入器结果为准。

### 3.2 清单

| 资产 | 原点（局部 0,0,0） | Blender bbox min → max（m） | 包围盒尺寸 X×Y×Z（cm） | 顶点 / 多边形 / **三角面** | 闭合壳 |
| --- | --- | --- | --- | --- | ---: |
| `GEO_Fish_Normal_Unripe` | 躯干中心附近、左右对称面内（不是 bbox 几何中心） | (−0.225800, −0.104876, −0.105000) → (0.218300, +0.104876, +0.154000) | **44.41 × 20.98 × 25.90** | 1712 / 1892 / **3364** | 16 |
| `GEO_Fish_Normal_Ripe` | **与未熟完全相同**原点、包围盒、拓扑 | 同上 | **44.41 × 20.98 × 25.90** | 1712 / 1892 / **3364** | 16 |
| `GEO_Prop_FishingRod` 完整 | 蜂蜜橡木握把掌腹中心轴线点 | (−0.140000, −0.030000, −0.173450) → (0.732313, +0.055000, +0.051329) | **87.23 × 8.50 × 22.48**（含静态垂线/线尾环） | 3416 / 3662 / **6740** | 30 |
| `GEO_Prop_FishingRod_Core` | 同完整版原点 | (−0.140000, −0.030000, −0.095500) → (0.720800, +0.055000, +0.051329) | **86.08 × 8.50 × 14.68**（无外露线） | 2988 / 3230 / **5888** | 28 |
| `GEO_Prop_Bobber` | 球体中心 = 水平漂浮吃水线中心 | (−0.020500, −0.020500, −0.030000) → (+0.020500, +0.020500, +0.044300) | **4.10 × 4.10 × 7.43** | 494 / 534 / **976** | 4 |

- 鱼的 44.41 cm 为鼻端软唇外缘到分叉尾鳍后缘的完整长度，落在 35–45 cm 要求内；最大宽度含左右胸鳍尖；最大高度含背鳍峰到下垂尾叶尖。躯干本身是纺锤形而非球体。
- 竿全长约 87 cm，在 70–90 cm 内；竿身从握把尾塞到竿尖有一条上拱、渐细的渐缩剖面，握把最粗约 Ø42 mm，竿尖约 Ø7 mm；线轴外径约 Ø84 mm，是完整道具而非粗棍占位。`Core` 与 `Full` 都保留线轴上已绕好的青色线鼓，仅差外露钓线（`Core` 依然有 7 个槽，因为 `M_Rod_Line` 也用于绕线）。
- 三角面计数来自 `mesh.vertices/polygons/loop_triangles` 与 GLB `indices/3` 双向一致；逐材质三角面数见 `qa/mesh_audit.json → assets.*.triangles_by_material`。鱼每只：Body 120、Flank 132、Belly 524（含眼白）、Fin 980、FinEdge 312、Eye 392、Glint 256、Blush 648（含唇环）。竿材质分布：Grip 576、Walnut 544、Shaft 310、Coral 302、Line 1244、Brass 2608、Bronze 1156。浮漂：Red 220、Ivory 220、Brass 536。

### 3.3 普通鱼形体与部件（未熟/成熟同构，仅材质配色不同）

- **一体纺锤躯干**：12 个 X 站位环 × 16 边放样，圆钝头、鼓腹、拱背，向后收成细尾柄再闭合；三段环带材质：背部深色带 / 银亮侧腹 / 奶油腹。
- **分叉扇形尾鳍**：26 点外轮廓，枕状充气厚鳍有两面+外缘，中轴深凹成 V 形叉，上/下叶圆钝；外缘一圈亮色鳍缘，与身体后段和尾柄有意的隐藏嵌入。
- **背鳍**：24 点后掠圆帆形轮廓（最高点局部 z≈+0.154），枕状双面，外缘亮金/浅青描边；根部埋入背部，不悬空。
- **成对胸鳍**：左右各一片 14 点泪滴叶，沿肩部后下外侧扫出，倾斜让侧面与 3/4 都读得到；根部埋入体侧。
- **眼睛（每侧 3 层 + 2 个高光）**：奶油色巩膜椭圆托底、近黑墨色亮面大瞳、1 大 1 小两颗暖白高光珠（轻微自发光 0.20，确保阴影侧仍有神）；眼球座略微嵌入头部。
- **嘴与腮红**：鼻端前伸的玫瑰色软唇环（椭圆环面，中央有口孔，不是贴图）；左右各一枚扁椭球腮红印章。未熟腮红灰粉、成熟珊瑚粉。**未做独立鳃线/鳞片/第二背鳍/腹鳍/臀鳍**，识别特征由嘴环、眼睛、背鳍、胸鳍、尾鳍承担（如实记录）。
- **非透明**：鱼体、鳍、眼、唇全部实心不透明几何，无 alpha 贴片/玻璃；Alpha=1.0。

### 3.4 钓具形体

- 握把：16 边旋转体柔和的掌腹起伏；后端深胡桃木尾塞 + 黄铜圆珠箍；前端黄铜绕线箍、胡桃木线轴座、黄铜竿脚套箍、青铜色线轴抱箍。
- 竿身：18 个截面站位、10 边渐细，中心线 `z=0.048·t^1.9` 微上拱；最后约 2 cm 竿梢漆成珊瑚红。
- 原创飞钓线轴：青铜色圆背板、带绕线细肋纹的青绿线鼓、抛光黄铜前圆环、4 根青铜色辐条、青铜轴盖、黄铜摇臂、珊瑚红漆木旋钮；位于握把前下方，摇柄朝 +Y（预览相机侧）。
- 5 枚黄铜导线环（自竿身下方依次缩小）及黄铜吊脚，悬在竿身腹侧；青绿钓线从线轴鼓面引出、越过前环、穿过全部 5 个导环孔，在竿尖自然下垂成 S 形细线（Ø2.9 mm），末端为黄铜小环 `Line_end_eye`。它是**静态造型几何**，不可随动画摆动（见 §6）。
- `Prop_Bobber`：20×12 段低模球，上半朱红、下半象牙白；黄铜顶针、顶部小圆环（位于 XZ 平面，孔轴沿 Y）、黄铜尾针。球径 4.10 cm、全高 7.43 cm，比例可爱但不遮角色。

### 3.5 `.blend` 与舞台说明

`FishingAssets.blend` 已保存为**摆好双鱼主图的展示状态**：集合 `COL_Fish_Unripe`、`COL_Fish_Ripe`、`COL_Rod`、`COL_Rod_Core`、`COL_Bobber` 在 `Fishing_Assets` 下；`STAGE_PreviewOnly` 仅有舞台灯光/相机/水洼/涟漪。双鱼只在对象层被移动到主图位姿并旋转（未熟约 rotZ 174°、成熟约 rotZ 6°，只为面对面）；**顶点、局部原点、材质与导出 GLB 没有被舞台摆位污染**。`COL_Rod`/`COL_Bobber` 在保存的展示场景里 hide_render=true 且位于原点，要看钓竿请运行渲染脚本的 `rod` 镜头。`render_fishing_previews.py` 不写回任何 GLB；它会重摆资产并可按需重存舞台。

## 4. 材质槽与两态换色方案

方案：**两个独立静态网格 GLB（未熟/成熟）**，几何拓扑完全一致、局部原点一致，各自自带完整 PBR 材质。集成时可直接替换 StaticMesh；若想省一份网格内存，也可只载一份几何按槽位索引映射另一套材质（材质名带 `_Unripe` / `_Ripe` 后缀，**不要按同名找**）。全部材质为不透明 Principled PBR flat colors：Alpha=1，无纹理/贴图、无双面渲染、无透射。GLB 中只有 `M_Fish_Eye_*` 两个材质附带 `KHR_materials_clearcoat`（clearcoatFactor≈0.35、roughness≈0.08），`M_Fish_Glint_*` 有轻微 emissiveFactor≈0.20；其余纯 metallic-roughness。

### 4.1 普通鱼 · 8 个材质槽（两态同槽序）

| 槽位 | 用途 | 未熟材质名 / authored sRGB / Rough / Metal | 成熟材质名 / authored sRGB / Rough / Metal |
| ---: | --- | --- | --- |
| 0 | Body 背/头顶主色带 | `M_Fish_Body_Unripe` `#43788C` / 0.46 / 0 | `M_Fish_Body_Ripe` `#E86824` / 0.44 / 0 |
| 1 | Flank 侧腹亮带 | `M_Fish_Flank_Unripe` `#7FB8C8` / 0.48 / 0 | `M_Fish_Flank_Ripe` `#FFA736` / 0.46 / 0 |
| 2 | Belly 奶油腹+眼白 | `M_Fish_Belly_Unripe` `#F5ECD5` / 0.52 / 0 | `M_Fish_Belly_Ripe` `#FFEFC4` / 0.50 / 0 |
| 3 | Fin 鳍膜主色/唇环 | `M_Fish_Fin_Unripe` `#276D84` / 0.40 / 0 | `M_Fish_Fin_Ripe` `#E44F36` / 0.38 / 0 |
| 4 | FinEdge 鳍缘高光带 | `M_Fish_FinEdge_Unripe` `#92DBE0` / 0.38 / 0 | `M_Fish_FinEdge_Ripe` `#FFD45C` / 0.36 / 0 |
| 5 | Eye 墨色大瞳（带清漆层） | `M_Fish_Eye_Unripe` `#11232C` / 0.11 / 0 | `M_Fish_Eye_Ripe` `#2A1710` / 0.11 / 0 |
| 6 | Glint 高光珠（轻微自发光） | `M_Fish_Glint_Unripe` `#FFF9EA` / 0.18 / 0 | `M_Fish_Glint_Ripe` `#FFFBEE` / 0.18 / 0 |
| 7 | Blush 唇环+腮红 | `M_Fish_Blush_Unripe` `#D79CAE` / 0.50 / 0 | `M_Fish_Blush_Ripe` `#FF8872` / 0.50 / 0 |

- **未熟读色**：冷青灰/石板青蓝背带、银亮浅蓝侧腹、奶油腹、深青鳍+浅水青鳍缘、墨青眼、灰粉腮红/唇。整体冷调，明显“未熟待收”。
- **成熟读色**：暖日落橙背带、金色侧腹、奶油黄腹、珊瑚朱红鳍+金黄瓜边、暖褐色眼、珊瑚粉腮红/唇。整体暖橙金，明显“成熟可收”。两态色相冷暖相反，即使只看水面以上也一眼可辨。
- authored sRGB 转 linear 后写入 Principled Base Color；眼睛清漆、高光自发光为内置节点参数，不是纹身/贴图。预览色卡用 authored sRGB，不与受光像素混用。

### 4.2 木质钓竿 · 7 个材质槽（Full 与 Core 同槽序；Core 的 `M_Rod_Line` 用于卷线鼓）

| 槽位 | 材质名 | 部位 | authored sRGB | Rough | Metal |
| ---: | --- | --- | --- | ---: | ---: |
| 0 | `M_Rod_Grip` | 握把（蜂蜜橡木色） | `#C68B4A` | 0.49 | 0 |
| 1 | `M_Rod_Walnut` | 胡桃木尾塞/线轴座 | `#6E3F2C` | 0.43 | 0 |
| 2 | `M_Rod_Shaft` | 烘烤栗色渐细竿身 | `#9D5C2F` | 0.40 | 0 |
| 3 | `M_Rod_Coral` | 珊瑚漆竿梢/摇柄旋钮 | `#E25743` | 0.36 | 0 |
| 4 | `M_Rod_Line` | 湖青缠线/钓线 | `#58B9B3` | 0.55 | 0 |
| 5 | `M_Tackle_Brass` | 黄铜箍/前环/摇臂/导线环/线尾环 | `#F2BE55` | 0.27 | 0.78 |
| 6 | `M_Tackle_Bronze` | 青铜背板/辐条/轴盖/抱箍 | `#B77A35` | 0.34 | 0.72 |

### 4.3 红白浮漂 · 3 个材质槽

| 槽位 | 材质名 | 部位 | authored sRGB | Rough | Metal |
| ---: | --- | --- | --- | ---: | ---: |
| 0 | `M_Bobber_Red` | 球体上半朱红 | `#EA4E3B` | 0.29 | 0 |
| 1 | `M_Bobber_Ivory` | 球体下半象牙白 | `#FFF0D0` | 0.31 | 0 |
| 2 | `M_Tackle_Brass` | 顶环/顶针/尾针（与竿共享同名同值材质） | `#F2BE55` | 0.27 | 0.78 |

## 5. UE 集成建议与挂接（raw 交接；未在 UE 实测）

- **导入**：优先用 GLB（5 个文件分别作为静态网格）。节点/对象名已固定为 `GEO_Fish_Normal_Unripe`、`GEO_Fish_Normal_Ripe`、`GEO_Prop_FishingRod`、`GEO_Prop_FishingRod_Core`、`GEO_Prop_Bobber`；单位米。导入后建议核对缩放后的厘米包围盒与 §3.2 一致；如导入器对 glTF 材质转换较简，可在 UE 里直接按 §4 的 sRGB/Rough/Metal 建材质实例复刻；清漆/高光自发光可在 UE 端决定是否映射。本包没有 uasset 可引用，也没有测试过任何 UE 版本导入结果。
- **两态切换**：初始生成未熟→成熟时直接替换为 `Fish_Normal_Ripe` 静态网格（同原点同尺寸，无跳变）；或按 0–7 槽位映射另一套材质。网格无需改拓扑。模型完整不透明，上半身浮水设置只靠角色/网格高度与水面遮挡，不需为水做透明/裁面。
- **水面高度参考**：预览 `waterline` 镜头把鱼原点放在世界 Z=+0.028 m、水面 Z=0，即水线约在局部 z=−0.028 m（原点下方 2.8 cm）；露出的部分约从局部 z=−0.028 到背鳍峰 +0.154，眼睛、嘴唇环、背鳍、尾上叶、胸鳍上缘和三条色带都可见。可按玩法把鱼在水面上下微调。若要完整可见（主图），用悬空/露出水面展示即可，**网格本身没有裁掉下半身**。
- **竿绑手**：推荐 `Prop_FishingRod_Core.glb`（无外露静线，86.08 cm），局部原点就是握把掌腹中心，直接对齐手部 Socket/骨骼；+X 指向竿尖，+Y 是线轴摇柄面。完整 `Prop_FishingRod.glb` 适合陈列/已摆拍固定姿态或短时表现；其静态线不会随角色晃动。若需挥竿甩线，建议游戏中隐藏/替换完整版外露线截面，以样条或骨骼另驱动态线；本包不包含该运行时逻辑。
- **浮漂**：独立 `Prop_Bobber.glb` 原点在红白球体中心/吃水线，可单独放在水面做上下浮动动画。与完整竿的静线挂接：竿 `Line_end_eye` 圆心（Blender 源坐标）`(0.727, 0.000, −0.168) m`；浮漂顶环保管中心在局部 `(0, 0, +0.037) m`。把浮漂原点放到 `(0.727, 0.000, −0.205) m` 即顶环与线尾环同心；若想像链条/鱼钩一样相互套住，把浮漂绕其局部 Z 轴转 +90° 让两环平面垂直（`rod` 预览即如此摆，并额外将整竿绕 Z +24° 作展示构图）。此公式为源坐标，导入 UE 后按导入轴向与单位换算。
- **无碰撞/骨骼/LOD/动画**：GLB 仅静态网格+材质；未烘焙碰撞体、NavMesh、Ragdoll、LOD、UV、贴图。游戏里鱼/浮漂可按需求做简单胶囊/包围球碰撞或只用可视网格；竿/浮漂的上下浮动、摆动、动态线需在 UE 侧后续实现。

## 6. 自检证据、已知不足与边界

### 6.1 已做的检查

- **逐壳拓扑**：`fishing_meshlib.Shell` 对每个生成壳检查 0 松散点、0 非双面边、0 同向重复边、面索引合法、有符号体积>0（整体朝外）；鱼 16/16、完整竿 30/30、Core 28/28、浮漂 4/4 壳闭合朝外。总壳数/体积/面数存 `mesh_audit.json`。
- **独立 GLB 验证**（`qa/glb_validation.json`）：5/5 `pass:true`，`overall_pass:true`。每个 GLB：合法 glTF2 单 binary chunk、无外部缓冲/图片/纹理/动画/相机；单 scene/单 node，节点名与单位变换正确；primitive 数=材质槽数且顺序一致；POSITION+NORMAL、索引全三角形、无 UV/顶点色；三角面总数与分材质面数同审计；全部材质 alphaMode=`OPAQUE`、baseColor alpha=1、doubleSided=false，无透射扩展；重新导入 Blender 后节点名、三角面、材质槽顺序、平滑法线（每条 loop 均有单位法线；>97% 角法线与平面法线有可见偏离，证明不是平面硬边导出）与源包围盒匹配（容差 2×10⁻⁵ m）。
- **取景自检**（`render_receipts.json`）：五个镜头逐顶点投影全部 `inside_frame:true`；主图 max|NDC| x=0.893 y=0.470；竿含小水洼 x=0.9475 y=0.9624；水线镜头 x=0.88 y=0.551。无裁切。最终图由 GPU Cycles 160 spp 实渲并肉眼逐张检查：鱼轮廓第一眼可辨为鱼（纺锤身、V 叉尾、背帆、成对叶形胸鳍、大眼带眼神光与小嘴），不是球堆；未熟冷蓝/成熟暖橙金对比清晰；鳍根与体连接处无开缝/黑面/缺材质；竿从握把到竿尖渐细有弓度，黄铜线轴、辐条、导线环、垂线、红白浮漂均可辨，不像粗棍。曾迭代修正：插件不可用改官方便携；调色从过度曝光/粉彩改为更接近 authored 色；竿构图从过小/切边调到全入画；调淡舞台水洼/水滴避免抢模型；标注调色卡标题从重叠改分行。
- **原创与写入范围**：本次只新建/写入 `Art/Created/Production/Fishing/` 与 `Tools/BlenderArt/Fishing/`（共 23 个交付文件 + 6 个脚本）；未 commit。`git status` 里同时出现的 `Art/Created/Production/Animations/`、`Tools/BlenderArt/Animations/`、`Rice/` 等是其他子智能体并行产出，不是本包生成，我未触碰；未写入或改动任何现有 `Source`、`Content`、`Config`、`docs`。

### 6.2 不理想项 / 限制（如实交接）

1. **美术风格取舍**：刻意圆润 Q 版手办感，解剖不写实。鳍是厚实“软陶枕状”体块而非薄鳍膜/鳍条射线（鳍缘由浅色带描出层次）；无鳞片、无独立鳃线、无腹鳍/臀鳍/第二背鳍、尾鳍是不完全深叉的圆角 V 叉。近看是软胶玩具鱼而非自然鱼类图鉴；若后续要求写实鳍膜，需要另行重做鳍拓扑。
2. **多壳有意交叠**：各壳分别闭合，但整件不是单一水密实体——鳍根埋入身体、眼球座/唇环/腮红嵌入脸、线轴抱箍与握把、导线吊脚与竿身、浮漂顶针与球体均为隐藏交叠/部分嵌入。适合游戏渲染；不适合直接 3D 打印或需要严格单一流形/物理碎片的流程。插件 `audit_mesh/asm_gate` 在无 addon 环境下未跑，结论基于自写拓扑检查 + 独立 Blender 重导入，不等同于插件官方门回执。
3. **面数不算极端低模**：鱼 3364 tris/只、竿 6740（Core 5888）、浮漂 976。为圆滑手办观感保留较多环面/椭球分段；若移动端或同屏大量实例需 LOD/减面/合图集，本包未做。每鱼 8 槽、竿 7 槽、浮漂 3 槽均为 flat PBR 无贴图；绘制调用预算紧时建议后续烘焙到一个调色板图集。
4. **静态道具**：无骨架/权重/动画/形态键/碰撞/LOD/UV/贴图。钓线是固定 S 曲线几何：`Full` 整件旋转时线会跟竿一起转（预览仅绕 Z 轴偏航并水平摆放以保持重力观感）；角色手部挥杆需用 `Core` 并另做动态线，浮漂做刚体位移即可。没有写任何 UE C++ 或资产导入。
5. **预览非 UE 实机**：所有图是 Blender 5.2.3 Cycles/OptiX 棚拍；金属反射、清漆与微自发光在 UE 的观感取决于引擎灯光/后处理/材质转换。带标题/页脚的 PNG 由 Pillow 叠加，不能当纯模型像素证据时请看 `previews/clean/`。舞台水洼/涟漪/小光点为渲染专用、不透光；waterline 镜头由舞台水面遮下半身，鱼网格完整。
6. **UE 验证缺位**：未生成 uasset、未在 UE 中实导/实装。轴向、单位、材质因子的 GLB 事实已验证；UE 侧最终轴向/材质引脚匹配请主理人或集成者以一次导入实测为准。

## 7. 来源与许可

- 100% 原创程序化几何与配色：所有顶点由 `fishing_meshlib.py`/`build_fishing_art.py` 按本包手写参数生成；没有下载/复制任何第三方网格、纹理、扫描、图片或 KayKit 顶点。暖色圆润手办感仅参考 AI Town 美术方向文档（读 docs 未改 docs），未把任何外部素材放入交付。
- 预览像素来自本包模型在 Blender Cycles 的实际渲染；排版使用 Windows 系统字体（Microsoft YaHei / Segoe UI Semibold / Consolas）仅栅格化到预览 PNG，字体文件不随包分发、不嵌入 GLB。`.glb` 无图片/字体/外部依赖。
- 版权归属：AI Town 项目原创资产，可按项目许可使用/修改/再烘焙；作者 `fish-artist`（AI Town modeling art sub-agent），版本 v1.0，生成日期 2026-12-26。
- 工具环境：Blender 5.2.3 LTS（官方 portable zip，临时目录解压运行，非仓库交付物；系统另装 Pillow 12.1.0 仅用于海报排版与像素自检）。Blender GUI addon 断连/无可执行文件的问题见交付汇报，不影响 raw 最终产物；`.blend` 由 Blender 5.2.3 保存（仅在该版本实测打开/渲染，更低版本兼容性未测试），GLB 为标准 glTF 2.0。
