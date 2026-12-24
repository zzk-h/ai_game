# Art/KayKit · 已下载的免费 CC0 素材包

> 下载与校验完成：2026-12-25（Asia/Shanghai）
> 风格定案：**B · 玩具手办小镇**，详见 [方向 B 美术定案](../美术方向/方向B-玩具手办小镇.md)。
> 本目录下是两套官方免费仓库的**完整文件树**（不含 `.git` 历史），不是截图或素材列表。解压后顶层目录从 `…-main` 重命名为 `Adventurers` / `MedievalHexagon`，内部文件未改。

## 1. 一览

| 本地目录 | 来源（GitHub 官方仓库） | 固定提交 | 文件数 | 解压后大小 | 授权 |
| --- | --- | --- | ---: | ---: | --- |
| `Adventurers/` | [KayKit-Game-Assets/KayKit-Character-Pack-Adventures-1.0](https://github.com/KayKit-Game-Assets/KayKit-Character-Pack-Adventures-1.0) | `672074b73ba276876a19e8816ecdc5241817ab47` | 126 | 118.40 MB | **CC0 1.0**（`LICENSE.txt`） |
| `MedievalHexagon/` | [KayKit-Game-Assets/KayKit-Medieval-Hexagon-Pack-1.0](https://github.com/KayKit-Game-Assets/KayKit-Medieval-Hexagon-Pack-1.0) | `84fa4e91af6a88989be7c99e0891cede11f2ca38` | 1,478 | 62.37 MB | **CC0 1.0**（`LICENSE.txt`） |

- 官方 itch 页：[Adventurers](https://kaylousberg.itch.io/kaykit-adventurers)、[Medieval Hexagon](https://kaylousberg.itch.io/kaykit-medieval-hexagon)。两套均为免费版内容；付费 EXTRA／Source 不在此目录，也没有购买。
- 作者：Kay Lousberg（KayKit）。LICENSE 写明可用于个人、教育、商业项目，可修改、可商用、无需署名。
- 校验方式：下载后逐文件对比官方 GitHub tree（同一 commit）中的 **字节数** 与 **Git blob SHA-1**。结果：**Adventurers 126/126、MedievalHexagon 1478/1478 全部通过，0 缺失、0 大小错误、0 校验错误、0 多余文件**。总大小约 180.77 MB。
- 下载说明：GitHub 自动生成的 zip 会按仓库 `.gitattributes` 的 export-ignore 漏掉 FBX、Samples、README 等文件，所以最终从同一官方 commit 经 jsDelivr CDN 补齐；最终内容与官方仓库 tree 完全一致。

## 2. Adventurers：角色、动画与配件

位置：`Adventurers/addons/kaykit_character_pack_adventures/`

| 内容 | 路径 | 数量／实测 |
| --- | --- | --- |
| **带骨骼动画的角色（glTF 二进制）** | `Characters/gltf/*.glb` | **5 个**：`Barbarian.glb`、`Knight.glb`、`Mage.glb`、`Rogue.glb`、`Rogue_Hooded.glb`；单个约 3.4–3.6 MB |
| 同一批角色的 FBX | `Characters/fbx/*.fbx` + 同名贴图 | 5 个 FBX（约 18.6–19.7 MB/个）；UE 若 glTF 导入不顺可改走 FBX |
| 角色贴图 | `Textures/*.png`（另在 gltf／fbx 目录有副本） | 4 张 1024×1024 RGBA 渐变图集：knight／barbarian／mage／rogue |
| 可拆配件／道具 | `Assets/gltf/*.gltf` + `.bin`、`Assets/fbx/*.fbx` | 27 个附件（剑、斧、盾、弩、匕首、法杖、魔杖、书、杯子、箭袋等）；glTF 与 FBX 两套 |
| 官方样张 | `Samples/*.png`、`contents.png` | 6 张角色样张；其中 `druid.png`、`engineer.png` 是 **付费 EXTRA 的宣传预览**，免费仓库没有对应 GLB，选角不要依赖它们 |
| 官方说明与授权 | `README.md`、`LICENSE.txt`、`icon.png` | README 标称 4 个核心角色＋75 段动画＋25+ 配件；实测每个角色 GLB 内嵌 **76 条动画轨道**（含 T-Pose） |

**本次实测的角色结构（用 Python 直接读 GLB JSON）**

- 每个角色：1 个 skin、41 根关节、12–15 个网格节点；所有角色共享同一套 76 条动画命名。
- 常用可用动画：`Idle`、`Unarmed_Idle`、`Interact`、`PickUp`、`Use_Item`、`Throw`、`Cheer`、`Sit_Chair_Down/Idle/Pose/StandUp`、`Sit_Floor_*`、`Walking_A/B/C`、`Walking_Backwards`、`Running_A/B`、`Running_Strafe_Left/Right`、`Jump_Start/Idle/Land`、`Dodge_*` 等；也有战斗／法术／受击片段，不进日常镜头。
- **没有专门的说话／挥手片段**；谈判先用 `Idle`＋`Interact`／`PickUp`／`Use_Item`／`Throw` 配合镜头与停顿来演。
- **装备节点是分开的，可以只隐藏、不建模**：
  - `Rogue.glb`：武器节点 `Knife_Offhand`、`1H_Crossbow`、`2H_Crossbow`、`Knife`、`Throwable`；可选 `Rogue_Cape`。
  - `Rogue_Hooded.glb`：同上武器节点；保留兜帽、披风。
  - `Mage.glb`：`Mage_Hat`、`1H_Wand`、`2H_Staff`、`Spellbook`、`Spellbook_open`；可留 `Mage_Cape`。
  - `Barbarian.glb`：`1H_Axe_Offhand`、`Barbarian_Round_Shield`、`1H_Axe`、`2H_Axe`；保留 `Barbarian_Hat`、`Mug` 可当店主。
  - `Knight.glb`：`1H_Sword_Offhand`、`Badge_Shield`、`Rectangle_Shield`、`Round_Shield`、`Spike_Shield`、`1H_Sword`、`2H_Sword`；保留 `Knight_Helmet`、`Knight_Cape` 当守卫。
- 具体选角见 [方向 B 美术定案 · 第 4 节](../美术方向/方向B-玩具手办小镇.md#4-选角方案用免费手办演完整出戏)。

## 3. MedievalHexagon：桌游式地块、建筑、自然物、道具

位置：`MedievalHexagon/addons/kaykit_medieval_hexagon_pack/`

官方仓库共 1,478 个文件，多种引擎格式并存（按文件类型统计）：

| 格式 | 文件数 | 大小 | 说明 |
| --- | ---: | ---: | --- |
| `.gltf` + `.bin` | 221 + 221 | 约 11.9 MB | 221 个 glTF 模型；UE 优先试这套（与贴图放在一起） |
| `.fbx`（含 `fbx/` 与 `fbx(unity)/` 两套） | 442 | 约 20.5 MB | 两套导出；UE 先试 `Assets/fbx/`，`fbx(unity)` 是给 Unity 的 |
| `.obj` + `.mtl` | 263 + 263 | 约 16.2 MB | 第三套通用格式，可忽略 |
| `.png` / `.jpg` | 54 / 5 | 约 5.2 MB | 贴图与官方 contents 图 |
| `.pdf` | 1 | 8.6 MB | `Medieval_Hexagon_UserGuide_v1.pdf` 官方摆放指南 |
| 其他 | — | — | `.txt` LICENSE、README.md、`Samples/sample1.jpg`、`sample2.jpg` 等 |

**221 个 glTF 模型的内容（按 `Assets/gltf/` 分类）**

- `buildings/blue|green|red|yellow` 各 18 个：`home_A/B`、`market`、`well`、`windmill`、`watermill`、`tavern`、`blacksmith`、`church`、`tower_A/B` 等；`buildings/neutral` 另有 21 个中性城墙、桥、栅栏、摊位、石料等。
- `decoration/props` 26 个：`barrel`、`sack`、`crate_A_big/small`、`crate_B_big/small`、`crate_long_*`、`wheelbarrow`、`bucket_empty/water`、`resource_lumber`、`resource_stone`、`tent`、`weaponrack`、旗帜等。
- `decoration/nature` 42 个：树、树桩、山、山丘、岩石、云、水草等。
- `tiles/`：`base`（`hex_grass`、`hex_water` 等 5 个）、`coast`、`coast/waterless`、`roads`、`rivers`、`rivers/waterless` 共 60 个六边形地块。

**备注**：免费版有 200+ 地块与建筑模型；**没有**可用的单位／士兵角色（那在付费 EXTRA 中，仓库只有预览或说明）。角色由 Adventurers 包提供；两个官方仓库作者相同、渐变图集与手办风格统一。本清单只覆盖免费内容。

## 4. 在 Unreal Engine 中先用哪些文件

> 目前只完成下载与文件级校验，**尚未在 UE 5.9 导入或运行**；以下是建议的首批路径，不是兼容性结论。

1. **角色**：`Adventurers/addons/kaykit_character_pack_adventures/Characters/gltf/Rogue.glb`（农民）与 `Mage.glb`（商人）；若 UE 5.9 的 glTF 导入异常，改用 `Characters/fbx/Rogue.fbx`、`Mage.fbx`＋同目录的 `*_texture.png`。把武器、帽子等放在单独的节点上隐藏即可。
2. **场景**：`MedievalHexagon/addons/kaykit_medieval_hexagon_pack/Assets/gltf/tiles/base/hex_grass.gltf`、`.../buildings/red/building_market_red.gltf`（颜色组可换）、`.../buildings/.../building_home_A_*.gltf`、`.../decoration/props/sack.gltf`、`barrel.gltf` 等。同目录 `.bin` 与图集贴图要一起保留相对路径。
3. **FBX 备用**：`MedievalHexagon/.../Assets/fbx/` 下同名 `.fbx`；不要混用 `fbx(unity)` 变体，除非确认单位／坐标差异。
4. 官方摆放/导入细节先看 `MedievalHexagon/addons/kaykit_medieval_hexagon_pack/Medieval_Hexagon_UserGuide_v1.pdf` 与两套 `README.md`。

## 5. 完整性复核（可重新运行）

工作区外保留了校验脚本与官方 tree：`C:\ai_game_research\kaykit\complete_adv.py`、`adv_tree.json`、`hex_tree.json`、`complete_download.log`。校验逻辑：对每个官方 blob 检查本地存在、字节数相等、`sha1("blob " + size + "\0" + content)` 等于官方 tree 的 `sha`，并确认无额外文件。2026-12-25 的结果：

```
Adventurers:     126 present / 126 official, 118.40 MB, missing 0, bad size 0, bad sha1 0, extras 0
MedievalHexagon: 1478 present / 1478 official, 62.37 MB, missing 0, bad size 0, bad sha1 0, extras 0
```

Adventurers 格式细分：FBX 32（95.3 MB）、PNG 28、GLB 5（17.2 MB）、glTF 27 + BIN 27、README/LICENSE 等。MedievalHexagon 格式细分见上表。
