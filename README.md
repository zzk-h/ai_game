# AI 小镇 · AI Town

**“如果一袋麦刚好换得起午饭，农民会听信陌生人说的高价，放弃眼前的交易吗？”**

用 **Unreal Engine 5.9、C++ 与 MySQL** 开发的多人小镇。五名居民各自维护记忆和行动计划。玩家通过 RPC 提交操作，NPC 通过 Agent 选择动作，双方共用专服的移动、生产、交易和战斗规则。

## 从一笔交易看服务端

小满只有 3 金和一份小麦，面包要 5 金。一次真实 DeepSeek Flash 联调中，模型给出「询价、买面包、进食」三步计划。老周报价 6 金后，专服暂停队列，模型即时决定接受。专服复核报价并提交双方资产变更，小满再用卖麦所得买完午餐，余额为 4 金。

| 关注点 | 代码与验证 |
| --- | --- |
| 自主决策 | [Agent 基类](Source/AITown/Server/AI/Core/AgentBase.cpp) · [小镇动作适配](Source/AITown/Server/AI/Town/TownNpcAgent.cpp) · [架构与类图](docs/04-设计与验收/AI-NPC-架构与阶段.md) |
| 并发与一致性 | [权威交易](docs/04-设计与验收/NPC-S5.md) · [异步持久化](Source/AITown/Server/Persistence) · [抢单失败后重规划](docs/04-设计与验收/NPC-S8.md) |
| 模型与调试 | [DeepSeek 接入与实测](docs/04-设计与验收/NPC-S9.md) · [F2 面板与决策日志](docs/04-设计与验收/NPC-S10.md) |
| 小满自由对话 | [S11.1 启动与验收](docs/04-设计与验收/NPC-S11.md) · 专服加 `-TownDialogue` 本地模拟，或加 `-TownDialogueFlash` 启用付费模型。再加 `-TownDialogueMemory` 开启 [S11.2b 旧话检索与主动记忆](docs/04-设计与验收/NPC-S11.2-记忆系统.md)。靠近小满点「对话」 |

居民自主决策默认关闭。S9 的这笔交易在 [S10 客户端验收](docs/04-设计与验收/NPC-S10.md) 中再次成交。带决策日志的版本通过隔离专服 15 项回归。单客户端已核对五名居民的切换、记忆与回执，可对照[真实 Flash 调用记录](Art/TownShots/S10_Flash_Calls.png)查看计划和即时答复。

## 文档入口

**新 AI / 新会话请先读 [AGENTS.md](AGENTS.md)。** 完整文档地图见 [docs/README.md](docs/README.md)。

| 分类 | 入口 | 用途 |
| --- | --- | --- |
| AI 开工 | [AGENTS.md](AGENTS.md) · [AI 开工必读](docs/00-AI开工必读.md) | 自动入口、当前事实、工具边界、协作红线 |
| 项目介绍 | [项目介绍](docs/01-项目介绍/README.md) | 核心命题、玩家体验、为什么做、范围与当前进度 |
| 学习计划 | [UE 服务端学习计划](docs/02-学习计划/README.md) · [C++/UE 阅读01](docs/02-学习计划/AITown-Reading.html) | 以 UE Dedicated Server 为目标的里程碑与验收证据；基础热身读本 |
| 开发日志 | [开发日记](docs/03-开发日志/开发日记.md) · [周记模板](docs/03-开发日志/周记模板.md) · [第00期口播稿](docs/03-开发日志/00-开篇/口播与发布稿.md) | 选题、每周过程、口播/视频素材与已发布记录 |
| 设计与验收 | [设计与验收索引](docs/04-设计与验收/README.md) | 美术方向、布局规划定稿与历史、UE 实景验收单 |

## 当前可看成果

- [AITown.uproject](AITown.uproject) 使用 UE 5.9，已通过 AITownEditor Development 构建。通过编辑器程序的 `-server` 模式运行独立专服。
- 默认场景为 `Sunlit_L_ToyTown_Meadow_v4`。玩法验收显式加载 `Crops_Breeze_Paved_Avenue_L_ToyTown_Meadow_v4`，见 [居民存档与启动说明](docs/04-设计与验收/NPC-S1.md)。
- [居住区 v3](docs/04-设计与验收/场景验收单-居住区-v3.md) 保留为静态美术对照。
- **历史对照**：`L_ToyTown_Residential_v2`（R4/61格）与 `L_ToyTown_MarketDay`（19格美术评审）保留在原工程中，详见 [设计与验收索引](docs/04-设计与验收/README.md)。
- **美术方向**：[方向B · 玩具手办小镇（归档）](docs/04-设计与验收/方向B-玩具手办小镇.md) · [风格对照](Art/美术方向/风格对比.html) · [KayKit CC0素材校验](Art/KayKit/README.md)。

## 当前阶段与下一步

- [x] 五名常驻 NPC 与玩家共用角色模型、权威玩法和存档。
- [x] 多步计划、即时议价、抢单重规划和专服真实模型联调。
- [x] 完成 F2 决策面板客户端验收，核对真实 Flash 与本地回环的执行记录。
- [ ] 验证玩家对话如何改变交易。

公开开发日记从 [开篇](docs/03-开发日志/00-开篇/口播与发布稿.md) 与 [开发日记](docs/03-开发日志/开发日记.md) 看起；当前 [第00期录制画面](docs/03-开发日志/00-开篇/录制画面.html) 仍是定案前的体素原型预览，尚无实机运行成片。

## 素材与授权

- [KayKit Adventurers 与 Medieval Hexagon](Art/KayKit/README.md)：CC0 1.0，已校验并导入相关素材；第三方原始 README/LICENSE 随素材保留在 `Art/KayKit/`。
- [首批体素模型](Art/BlockImagine/01_Start/)：早期静态 GLB，仅作封存旧原型，不再用于可见成片；许可见 [BlockImagine LICENSE](Art/BlockImagine/LICENSE.txt)（仅适用于对应素材）。
