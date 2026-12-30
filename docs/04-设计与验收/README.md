# 设计与验收目录

本目录放“美术方向定案、居住区规划/定稿、UE 场景验收”的说明文档。**可执行数据、生成脚本和图片资源仍在原技术目录**，避免文档归档破坏生成链路。

## 服务端

- [NPC-S1 常驻居民与统一存档](NPC-S1.md) · 配置、迁移、GM 与验收。
- [NPC-S2 移动与寻路](NPC-S2.md) · 方案 A、GM 和验收。
- [NPC-S5 物资交易](NPC-S5.md) · 居民收购意愿、议价、成交。
- [NPC-S6 抢劫与战斗](NPC-S6.md) · 多场并行、角色追击和战斗结算。
- [AI NPC 自主决策架构](AI-NPC-架构与阶段.md) · 记忆、决策、类图与 S7–S10。
- [NPC-S7 通用 Agent 与 Mock](NPC-S7.md) · 多步规划与权威执行验收。
- [NPC-S8 动态计划](NPC-S8.md) · 生产等待、议价与抢单重规划。
- [NPC-S9 DeepSeek](NPC-S9.md) · 专服配置、计划与即时答复联调。
- [NPC-S10 居民决策调试](NPC-S10.md) · F2 可视化、GM 指令与联调验证。
- [NPC-S11 玩家与居民自由对话](NPC-S11.md) · S11.1 小满多轮对话与启动方式，后续记忆和计划调整设计。
- [NPC 记忆系统总览](NPC-记忆系统总览.md) · 五类记录、版本更新、可信度、行动边界和实施顺序。
- [S11.2 小满的记忆与判断](NPC-S11.2-记忆系统.md) · S11.2b 主动记忆、近期旧话检索、回环复测及后续判断设计。
- [AI NPC 决策系统交接](AI-NPC-交接.md) · 已确认方向、代码入口与首轮验收计划。
- [NPC-S4 饮食与生存](NPC-S4.md) · 单居民开关、购买与进食。
- [NPC-S3 种植与捕鱼](NPC-S3.md) · 生产行为、GM 与验收。
- [服务端重构验收 S1–S5](服务端重构验收-S1-S5.md) · 角色数据归属、调度顺序、双端与 MySQL 验证。
- [服务端架构与类图（重构前）](服务端架构与类图.md) · 原类关系与成交时序。
- [服务端重构方案 v0.2](服务端重构方案-v0.2.md) · 已采纳，角色直接持有数据、GameMode 拆分与异步存档。
- [服务端重构方案 v0.1](服务端重构方案-v0.1.md) · 历史对照，独立角色记录方案。

## 交互设计

- [商人阿福与抢劫](阿福与抢劫.md)
- [阿福议价与商店采购](阿福议价.md)

- [横向角色栏与小镇地图](横向角色栏与小镇地图.md) · 金币、头像与导航。

- [三餐与饥饿 v1](三餐与饥饿-v1.md) · 进食、漏餐、背包交互和 GM 验收。

- [小镇商店交易 v1](商店交易-v1.md) · 门口提示、购买与出售、图标及价格配置样例。

## 当前版本（生效）

2026-12-28 默认地图改为 [连续地形 v4 午后版](连续地形-v4.md)，保留原版和只替换材质的对照图。下列 v3 资料记录继承的建筑布局和旧版地块，保留用于比较。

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
