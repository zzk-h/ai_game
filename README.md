# AI 小镇 · AI Town

**“如果一袋麦刚好换得起午饭，农民会听信陌生人说的高价，放弃眼前的交易吗？”**

一个用 **Unreal Engine 5.9 / C++** 探索 NPC 自主交易与信任的个人项目，也是主理人的 **UE 游戏服务端学习与求职简历项目**。计划先搭一座 2.5D 暖色手办小镇，让玩家与 NPC 都能使用同一套基础行为；玩家的一句话，可能改变两个 NPC 之间的交易。

> 当前是 **静态美术场景阶段**：地图与素材已成型，玩家玩法、运行时 NPC AI、UE Dedicated Server 与联网逻辑尚未实现。项目进度与事实边界见 [AI 开工必读](docs/00-AI开工必读.md)。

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

- **UE 工程**：[AITown.uproject](AITown.uproject)，UE 5.9 C++；`AITownEditor` Development 构建通过。当前源码仅有模块入口，尚无玩法/服务端实现。
- **当前默认关卡**：`/Game/AITown/Maps/L_ToyTown_Residential_v3`。R7、169 格静态玩具小镇：中心 1.45× 唯一商店、20 户住宅（A/B各10）、13 格真正的 `hex_road_*` 路砖、西南 24 格连片月牙湖＋1 格树岛、北坡 22 格连续麦田、北侧林带与东南草甸、原位 4 处纯装饰；共 470 个 Actor。实景与验收见 [场景验收单 · 居住区 v3](docs/04-设计与验收/场景验收单-居住区-v3.md)。
- **历史对照**：`L_ToyTown_Residential_v2`（R4/61格）与 `L_ToyTown_MarketDay`（19格美术评审）保留在原工程中，详见 [设计与验收索引](docs/04-设计与验收/README.md)。
- **美术方向**：[方向B · 玩具手办小镇（归档）](docs/04-设计与验收/方向B-玩具手办小镇.md) · [风格对照](Art/美术方向/风格对比.html) · [KayKit CC0素材校验](Art/KayKit/README.md)。

## 当前阶段与下一步

- [x] UE5 C++ 工程与素材可用。
- [x] 三版美术场景迭代，当前 v3 已保存并设为默认地图；实机/规划差异已记录。
- [ ] 可玩的玩家交互与 NPC 交易闭环（尚未实现）。
- [~] [M0 第一切片 ADR 与 S0 规格](docs/02-学习计划/M0/README.md) 曾评审通过；主理人随后调整第一阶段方向，原多玩家交易切片暂停执行。
- [ ] 第一阶段重新聚焦：UE5 Dedicated Server（headless 权威）＋客户端观察；服务端自主创建/销毁 NPC 并控制客户端对应副本生成/销毁，逐步补齐 NPC 全局管理、主循环、时间映射。当前 [NPC 基类设计 v0.1](docs/02-学习计划/第一阶段/NPC基类设计-v0.1.md) 待评审；服务端代码未开始。

公开开发日记从 [开篇](docs/03-开发日志/00-开篇/口播与发布稿.md) 与 [开发日记](docs/03-开发日志/开发日记.md) 看起；当前 [第00期录制画面](docs/03-开发日志/00-开篇/录制画面.html) 仍是定案前的体素原型预览，尚无实机运行成片。

## 素材与授权

- [KayKit Adventurers 与 Medieval Hexagon](Art/KayKit/README.md)：CC0 1.0，已校验并导入相关素材；第三方原始 README/LICENSE 随素材保留在 `Art/KayKit/`。
- [首批体素模型](Art/BlockImagine/01_Start/)：早期静态 GLB，仅作封存旧原型，不再用于可见成片；许可见 [BlockImagine LICENSE](Art/BlockImagine/LICENSE.txt)（仅适用于对应素材）。
