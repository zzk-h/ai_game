# 设计与验收目录

本目录放“美术方向定案、居住区规划/定稿、UE 场景验收”的说明文档。**可执行数据、生成脚本和图片资源仍在原技术目录**，避免文档归档破坏生成链路。

## 当前版本（生效）

| 文档 | 状态 | 对应资产/代码 |
| --- | --- | --- |
| [居住区规划定稿 v3：R7 · 连片月牙湖 · 真正道路砖](居住区布局草稿-v3.md) | 已批准并已实现；规划图里的图例/配色是蓝图，实际材质以验收截图为准 | [布局 JSON](../../Design/TownPlan/TownLayout_ResidentialDraft_v3.json)、[规划图 PNG](../../Design/TownPlan/TownLayout_ResidentialDraft_v3.png)、[13种道路砖对照](../../Design/TownPlan/KayKit_hex_road_options.png)、[图生成器](../../Tools/Design/generate_town_layout_draft_v3.py) |
| [场景验收单 · 居住区 v3（R7 大岛已落地 UE）](场景验收单-居住区-v3.md) | **当前默认关卡** `/Game/AITown/Maps/L_ToyTown_Residential_v3`；静态美术，470 Actor；无玩法/服务端/PIE验收 | [UE 重建脚本](../../Tools/Unreal/toytown_residential_v3.py)、[英雄图](../../Art/TownShots/ResidentialV3_Hero.png)、[俯视图](../../Art/TownShots/ResidentialV3_PlanTop.png)、[商店近景](../../Art/TownShots/ResidentialV3_ShopCloseup.png)、[湖景](../../Art/TownShots/ResidentialV3_Lake.png)、[农场](../../Art/TownShots/ResidentialV3_Farm_Windmill.png) |

**v3 实景与规划的主要差异**：金色麦茬只有一种现成外观（统一金色，靠旋转错纹）；草甸没有花丛模型，实际用圆冠树丛、单棵小树、灰石与真实草地；其他布局/路砖/水域均按定稿。详见验收单的“审视与微调”。

## 历史版本（保留对照，不作为当前默认场景）

| 文档 | 历史意义 | 对应资产 |
| --- | --- | --- |
| [场景验收单 · 居住区 v2](场景验收单-居住区-v2.md) | R4/61格，陶土路叠层、环城水带、9格农田；当前默认已由 v3 接替，但关卡保留 | `Content/AITown/Maps/L_ToyTown_Residential_v2.umap`、[v2 脚本](../../Tools/Unreal/toytown_residential_v2.py)、`Art/TownShots/ResidentialV2_*.png` |
| [居住区布局草稿 v2：围城池塘 + 连续农田](居住区布局草稿-v2.md) | 第一轮按“水景增多、池塘连片农田”反馈后的方案；部分表述现为历史语境 | [v2 JSON](../../Design/TownPlan/TownLayout_ResidentialDraft_v2.json)、[v2 图](../../Design/TownPlan/TownLayout_ResidentialDraft_v2.png)、[v2 生成器](../../Tools/Design/generate_town_layout_draft_v2.py) |
| [居住区布局草稿 v1](居住区布局草稿-v1.md) | 最初 61 格居住区讨论稿，保留修改轨迹 | [v1 JSON](../../Design/TownPlan/TownLayout_ResidentialDraft_v1.json)、[v1 图](../../Design/TownPlan/TownLayout_ResidentialDraft_v1.png)、[v1 生成器](../../Tools/Design/generate_town_layout_draft.py) |
| [场景验收单 · 午后集市 v2](场景验收单-MarketDay-v2.md) | 更早的19格美术评审场景；完整 FBX 蒙皮角色；与现行居住区布局无直接继承 | `Content/AITown/Maps/L_ToyTown_MarketDay.umap`、[旧场景脚本](../../Tools/Unreal/toytown_scene.py)、`Art/TownShots/MarketDay_*.png` |
| [美术方向 B · 玩具手办小镇（归档）](方向B-玩具手办小镇.md) | 2026-12-25 选定的美术定案：暖色手办镇/两枚金币谈判；文中“尚未导入UE”等是当时快照 | [风格对照 HTML](../../Art/美术方向/风格对比.html)、[参考图/来源](../../Art/美术方向/参考/来源.txt)、[素材校验](../../Art/KayKit/README.md) |

## 目录约定

- 本目录只放说明/记录；**截图**在 [`Art/TownShots/`](../../Art/TownShots/)，**美术参考资产**在 [`Art/美术方向/`](../../Art/美术方向/)。
- **布局 JSON / 规划 PNG / 地图截图/脚本**的原始位置不要随意搬动；如需改文件名，必须同步生成器、验收记录与 `AGENTS.md`。
- [v3 规划定稿](居住区布局草稿-v3.md) 已实现；如果后续服务端工作调整玩法，不改这里的历史地图账本，应新建设计/ADR 文档并写明生效范围。

> 下一步方向不在这里继续加美术；UE 服务端学习请前往 [学习计划](../02-学习计划/README.md)。


## 最新验收

- **[P10 玩家生产美术升级验收单](P10-玩家生产美术升级验收单.md)**（2026-12-26）：主理人授权子智能体建模，Lead验收。稻作两阶段、普通鱼两态、原创种植/捕鱼骨骼动画集成，真实UE默认时长实拍与保留限制。

- **[P11 商店分页购买食品／出售农渔获](../02-学习计划/第一阶段/P11-中心商店分页购买食品与出售农渔获.md)**（2026-12-26）：建筑点击、两档六种食品、服务器原子购买/出售、余额不足与幂等实机验收。

- **[P12 原创草被小片区样板验收与调审](P12-原创草被小片区样板验收与调审.md)**（2026-12-26）：子智能体原创12件草/花/苇、UE WPO风动/地表叠色/HISM商店前庭样板；实拍、调参、性能与审美待确认边界。

- **[P13 手办地块家族实机替换切片验收](P13-手办地块家族实机替换切片验收.md)**（2026-12-27）：调研先行→17格可逆切片→主理人要求后扩为全图169格地面v3；含真实UE全图图、全量性能短测、稳定性与grain/LOD边界；农田覆盖未替换。
