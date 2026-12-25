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

- **当前默认与已保存关卡**：`/Game/AITown/Maps/L_ToyTown_Residential_v3`，配置见 [DefaultEngine.ini](Config/DefaultEngine.ini)。
- 地图底层是半径7、169格静态美术场景；运行时已叠加S1/S2测试登录/玩家Pawn/寻路/CharacterMovement移动。P1固定20Hz主循环/权威时钟/20 NPC生命周期。P2/P3 H01农民“阿禾”外部档案、复制状态`AtHome/HeadingToWork/Working/HeadingHome/Blocked`、固定步移动组件（加速160/制动180/转向270°/s/卡住超时）、出工返家寻路、09:30销毁。P4/P5客户端H01暖赭材质+草帽、接触阴影、显示速度驱动Walk/Idle、全部NPC Z=29贴地、按权威时间调整既有日/天空光色板与云影呼吸（P4/P5纯表现）。**P6服务端最新**：H02“阿麦”（Messenger/Traveler占位）早班08:03出工→tick185到EastCrossing(200,0)→08:23:30返程→tick644到家→tick800销毁，是第二个权威移动NPC；名册顺序H01优先，Manager每固定步检测接近，H02曾从32cm/s按180减速度三帧刹停让H01通过、静止41tick等其离开130cm恢复半径后沿原路线回家，最近中心距49.4cm>两胶囊半径和24cm。H03–H20仍静止；只验证两移动者斜角交叉局部规则，不是通用人群避让/窄路迎面会车求解；无职业玩法/交易/持久化。
- [Source/AITown](Source/AITown) 已有 `TownSimClock.h`、`TownWorldRuntime`、`TownGameState`、`TownNpcBase`/`TownNpcPlaceholder`、`TownNpcMovement`、`TownNpcCatalog`、`TownNpcManager` 等；NPC定义来自 [NpcProfiles.json](Content/AITown/Data/NpcProfiles.json)。已用 `UnrealEditor.exe … -server` + `-game` 验证 S1/S2、P1~P6；**尚无独立 `AITownServer.exe`/Server Target 构建**，无正式持久化/压测/生产账号。H01/H02移动是服务器固定步运动学，不是CharacterMovement/NavMesh AI/RVO，也不是客户端上报；P6只实现固定优先级的两移动者交叉让行，不是通用动态避障。
- 历史关卡 `L_ToyTown_Residential_v2`、`L_ToyTown_MarketDay` 保留作对照，**不要覆盖或删除**。
- 当前目标：把“玩家一句话能否改变两个 NPC 的交易”做成可验证的玩法，同时产出 **UE 服务端开发** 的学习证据与简历素材。任何方案先问：它是否服务于这个目标？
- 当前工作基线：P2–P5已commit+push到`b487e0e`（P1/P2/P3记录是相应历史基线）。**P6见[P6第二移动居民/相遇让行记录](docs/02-学习计划/第一阶段/P6-第二个移动居民与服务器相遇让行.md)**，也已作为`b487e0e`之后的后续提交推送到`origin/main`：H01时间线未变（tick360出工、567到岗、1207到家、1800销毁）；H02出工185到岗、470返程、474让行、518恢复、644到家、800销毁，最终20生20灭bad0。让行只位于服务器管理/固定步运动组件，无客户端权威；仅验证H01/H02交叉场景，窄路真正迎面/倒车侧移、3+移动者、超时降级、性能压测未做。H03–H20仍静止；未落地的正式职业玩法/交易/跨日/新角色正式美术/独立打包/持久化不要写成已完成；下一步先与主理人定范围。

## 红线与工作习惯

- **区分设想、设计和已验证实机**。不要把“计划做”“草图能看”写成“已经实现”。没有实际运行验证，不写“可运行/PIE通过/压测达标”。
- **不编造数据**。并发、tick、延迟、帧率、恢复时间等只能写真实测量结果并注明条件。
- **先文档后改动**：影响方向或阶段的决定，更新对应文档；不要只留在聊天里。
- **文档归位**：项目介绍放 `docs/01-项目介绍/`，学习计划放 `docs/02-学习计划/`，日志/周记放 `docs/03-开发日志/`，设计/验收放 `docs/04-设计与验收/`；新文档要登记到 [docs/README.md](docs/README.md)。根目录只保留 README、AGENTS 和工程文件。
- **设计资产保留原位**：`Design/TownPlan/` 的 JSON/PNG/生成脚本、`Art/TownShots/` 的截图、`Art/KayKit/` 的第三方素材保持原路径；文档改动后修复相对链接。
- **UE 修改需明确授权**：只有任务需要时才操作 Unreal；改当前关卡前确认当前世界路径。`Tools/Unreal/toytown_residential_v3.py` 会清空当前关卡并重建，运行前必须确认当前是 v3 目标关卡，且不要误保存覆盖其他地图。
- **服务端方向**：首选 UE Dedicated Server 权威玩法切片；不要擅自改成纯单机内核或通用账号/网关微服务。LLM 只做非权威的增强，不能掌握金币/库存/成交等权威状态，密钥不得进客户端。
- **隐私**：不把凭证、.env、私有路径、个人简历或外部会话原文带进仓库、截图或成片。
