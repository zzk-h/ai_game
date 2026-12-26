# AGENTS.md · AI 开工入口

本仓库是 **AI 小镇（AI Town）**：一个 UE 5.9 / C++ 个人项目，也是主理人的 **UE 游戏服务端学习与求职简历项目**。主理人已有约五年 MMO 服务端经验，现在重点学习的是 **UE Dedicated Server 与 UE 网络/权威玩法开发**，不是通用 CRUD 后端，也不是单纯做一张好看的地图。

## 开工前必须按顺序阅读

1. [AI 开工必读](docs/00-AI开工必读.md)：当前事实、文档分类、工具边界、常见误判。
2. [项目介绍](docs/01-项目介绍/README.md)：游戏命题、玩家体验、为什么做、当前不做什么。
3. [学习计划](docs/02-学习计划/README.md)：以 UE 服务端能力为目标的里程碑、验收证据与进度。
4. [开发日记](docs/03-开发日志/开发日记.md)：已经做过什么、哪些只是设想、下一期方向。
5. 按本次任务再读对应文档：
   - 场景、素材、美术或验收：先读 [设计与验收索引](docs/04-设计与验收/README.md)，当前实现以 [居住区 v3 场景验收](docs/04-设计与验收/场景验收单-居住区-v3.md) 为准。
   - 服务端、玩法或学习方向：以 [UE 服务端学习路线](docs/02-学习计划/README.md) 为准。

## 当前必须知道的事实

- **P12草被样板待调审（2026-12-26）**：后续追加客户端开发调试台`-TownArtStudio`/F8（`TownMeadowStudio.*`，实时参数/退让/加擦笔刷/导出与还原，仅前庭会话内），自动API自测通过但真实鼠标手感未验；详见P12验收单§8。
- **P12草被样板待调审（2026-12-26）**：主理人批准先小样板再全图。`grass-artist`原创12件草/花/苇raw+Blender源；`grass-engineer`实装客户端`ATownMeadowLayer` HISM、UE WPO材质、地表tint、tuning JSON/CVars。仅中央商店前庭样板默认medium772实例/155142tri，OFF/ON真实截图与性能；未全图铺。服务器规则未动。见[P12验收与调审](docs/04-设计与验收/P12-原创草被小片区样板验收与调审.md)。
- **P11最新商店交易（2026-12-26）**：P9生产/P10美术保留；`UTownEconomy`增至8物品，六种食品购买动作；TownPlayUI分页（购买普通/高级食品、出售仅水稻/普通鱼），TownPlayerController真实商店网格屏幕点击+近店E/F。规则/测试/限制见[P11记录](docs/02-学习计划/第一阶段/P11-中心商店分页购买食品与出售农渔获.md)，证据Art/TownShots/P11，聚焦交易验收使用缩短生产tick20/20/200非默认时长。
- **P10美术表现已升级并实机验收（2026-12-26）**：玩法仍以P9记录为准，服务器规则未改。子智能体交付原创水稻Paddy未熟/成熟真模型、普通鱼冷青蓝/暖橙金两态模型、真骨骼3s种植点种与持竿上举/前甩/提竿动画；客户端实装`Content/AITown/Art/Created`约120 uasset，`TownEconomyVisuals/TownPlayerPawn`仅表现，两个stock骨架只追加compatible skeletons。默认镜头鱼竿较小/未熟鱼首用shader编译瞬态等限制见[P10验收单](docs/04-设计与验收/P10-玩家生产美术升级验收单.md)，实拍`Art/TownShots/P10`。
- **当前默认与已保存关卡**：`/Game/AITown/Maps/L_ToyTown_Residential_v3`；地图169格静态美术+运行时登录/角色/寻路/CharacterMovement与固定20Hz服务器权威。S1/S2、P1固定步主循环与时钟、P1~P6 NPC生命周期/H01农民日程/H02第二移动者与权威交叉让行均保留并实测；证据原在P6。**P9为最新玩家玩法并取代P7**：无种子直接种水稻；种植/捕鱼各持续3现实秒，服务器状态与Pawn复制驱动种植/捕鱼不同工作动画；完成后生成本人所有的未熟水稻/浮鱼，120现实秒可配置成熟后仅本人即时收取；水稻6、普通鱼5、初始120，背包只2项；NPC本轮未改，无NPC生产消费。详见[P9](docs/02-学习计划/第一阶段/P9-水稻与普通鱼时序生产闭环.md)。
- [Source/AITown](Source/AITown) 已含 `TownSimClock.h`、`TownWorldRuntime`、`TownGameState`、`TownNpcBase`/`TownNpcPlaceholder`/`TownNpcMovement`/`TownNpcCatalog`、`TownEconomy`/`TownEconomyVisuals`、`TownPlayerPawn`（复制WorkState与工作姿态）、`TownPlayUI`（无种子HUD/商店）及`Tests/TownProductionTest.h`（仅`-TownProductionPlay`本地验收）；NPC档案来自`Content/AITown/Data/NpcProfiles.json`。P9仅在单进程内存，3/3/120秒默认可由服务器`-TownPlantingTicks/-TownFishingTicks/-TownProductWaitTicks`覆盖；尚无独立Server Target/持久化/正式压测；H03–H20与NPC经济未动。
- 历史关卡 `L_ToyTown_Residential_v2`、`L_ToyTown_MarketDay` 保留作对照，**不要覆盖或删除**。
- 当前目标：把“玩家一句话能否改变两个 NPC 的交易”做成可验证的玩法，同时产出 **UE 服务端开发** 的学习证据与简历素材。任何方案先问：它是否服务于这个目标？
- 当前工作基线：P2–P5=`b487e0e`、P6=`30725a5`、P7=`5ad8f11`均已推送；**P9为最新玩家生产闭环**，取代P7的小麦/胡萝卜/随机咬钩/七格背包。P6让行证据仍有效；P9未改H01/H02日程。P9默认时长整轮实测,仅单客户端，边界见记录。金币/背包为真实状态，技能/力/红心仍预览。

## 红线与工作习惯

- **先调研市面做法、经主理人确认再开工（2026-12-26主理人明确要求，适用于lead与所有子智能体）**：任何新的美术、建模、角色/头发、地块、工具、PCG、系统或玩法任务，动手制作前必须先调研市面上/行业的成熟处理方法，提交来源链接、方案对比、适用性/风险、建议和拟定范围，等主理人明确选择/确认后才能执行；禁止先做再补调研，也不得以“边做边查”为由跳过确认。只读查看需求/现有项目与查资料不受限；正在授权范围内收尾的任务可完成，但不得自行扩展新方向。
- **区分设想、设计和已验证实机**。不要把“计划做”“草图能看”写成“已经实现”。没有实际运行验证，不写“可运行/PIE通过/压测达标”。
- **不编造数据**。并发、tick、延迟、帧率、恢复时间等只能写真实测量结果并注明条件。
- **先文档后改动**：影响方向或阶段的决定，更新对应文档；不要只留在聊天里。
- **文档归位**：项目介绍放 `docs/01-项目介绍/`，学习计划放 `docs/02-学习计划/`，日志/周记放 `docs/03-开发日志/`，设计/验收放 `docs/04-设计与验收/`；新文档要登记到 [docs/README.md](docs/README.md)。根目录只保留 README、AGENTS 和工程文件。
- **设计资产保留原位**：`Design/TownPlan/` 的 JSON/PNG/生成脚本、`Art/TownShots/` 的截图、`Art/KayKit/` 的第三方素材保持原路径；文档改动后修复相对链接。
- **UE 修改需明确授权**：只有任务需要时才操作 Unreal；改当前关卡前确认当前世界路径。`Tools/Unreal/toytown_residential_v3.py` 会清空当前关卡并重建，运行前必须确认当前是 v3 目标关卡，且不要误保存覆盖其他地图。
- **服务端方向**：首选 UE Dedicated Server 权威玩法切片；不要擅自改成纯单机内核或通用账号/网关微服务。LLM 只做非权威的增强，不能掌握金币/库存/成交等权威状态，密钥不得进客户端。
- **隐私**：不把凭证、.env、私有路径、个人简历或外部会话原文带进仓库、截图或成片。
