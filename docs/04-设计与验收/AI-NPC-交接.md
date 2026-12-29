# AI NPC 决策系统交接

2026-12-29 · [S10 调试面板和决策日志](NPC-S10.md) 已编译。开发专服加 `-TownGM`，使用本机登录后的 F2 → AI 决策。加 `-TownAgentTrace` 可选记载环境、模型摘要与回执。面板版隔离专服回归 15/15，增加日志后的最终版本通过编译。下一步在内存充足时补做单客户端 30 FPS 上限的界面、真实 DeepSeek 联调与新增日志复验。

2026-12-29 · [已确认架构与阶段](AI-NPC-架构与阶段.md) 已落地至 [S9 DeepSeek 计划和即时答复](NPC-S9.md)。五名居民独立绑定，默认关闭，按需切换。模块 9905 隔离专服本地回归 15/15，真实 Flash 专项 1/1。真实模型生成一份三步计划并在询价后接受 6 金报价，原计划继续完成午餐，读库恢复成功。两轮还价只在回环与 Mock 场景验证。S10 可视化及自由对话尚未验收。以下为 S6 时的交接背景。

以下保留 S6 时的设计背景。现阶段代码以 [Agent 架构与阶段](AI-NPC-架构与阶段.md) 及对应验收记录为准。

## 已确定的技术方向

- UE5 C++ 专服内部运行通用 Agent。每个 NPC 有独立实例、人格、目标、记忆、计划和执行状态。普通 NPC 通过配置区分，保留派生类重载模型选择与决策策略的能力。职业只提供玩法加成，不限制能做什么。
- 首个模型为 DeepSeek。用户会在本机配置个人 Key 后联调。模型远程推理，决策调度、行为控制、校验、资产结算都在专服。不另起 Python Agent 服务。
- LLM 一次给出多步计划。执行期间允许根据环境变化、其他角色行为、资源竞争和失败反馈调整或重新规划。不能把每一步写成固定剧情，也不要让模型逐帧控制移动。
- 让 NPC 和玩家共享基础行为，目标是产生真正的 NPC 对 NPC、NPC 对玩家交互。保留 GM 可控测试入口与当前美术风格。

## 当前实现和入口

先读根目录 AGENTS.md 及其中的必读文档。部分早期文档介绍静态 v3，实际代码和关卡已经演进，参考下列源码、最近的开发日记与 [S1](NPC-S1.md)、[S2](NPC-S2.md)、[S3](NPC-S3.md)、[S4](NPC-S4.md)、[S5](NPC-S5.md)、[S6](NPC-S6.md)。本地未提交代码包括大量拆分后的新增目录，不能只读 Git HEAD，勿清理或回滚工作树。

以下路径相对 Source/AITown。

| 入口 | 当前职责和接入建议 |
|---|---|
| Server/Core/TownServer.h、TownServer.cpp | FTownServerRuntime 按权威世界持有模块，Init、Start、Tick、Stop。可增加同生命周期的 Agent 模块。Tick 只推进调度和收取结果。 |
| Server/Manager/TownNpcManager.cpp、TownCharacterManager.cpp | 5 名居民通过生成键管理。小满为 resident_002，阿福 001，阿海 003，老周 004，阿七 005。使用稳定键查找，区分角色 Id、存活实例 Instance、存档 Version。不同库的数字 ID 不一致。 |
| Shared/Character/TownCharacter.h | 玩家和 NPC 共用 ATownCharacter。属性读 Stats、GetEffectivePower、GetEffectiveSkill，快照只用于观察和事务，不能让模型直接改角色。 |
| Server/Gameplay/Action/TownNpcAction.cpp、TownNpcFood.cpp、TownNpcTrade.cpp | FTownNpcAction 已提供 Request、BuyFood、Eat、Sell、Inquire、Pursue、Cancel、Active。复用自动寻路、行为打断、事务回调。当前 End 主要留文本，建议补充带任务序号、实例、成功标志和错误类型的完成事件，不能靠中文提示判断成功。 |
| Server/Gameplay/Movement、Production、Survival | 农田和鱼网已有所有者、成熟时间与收获校验。三餐和饥饿结算可单 NPC 开关，默认关闭。决策开关与生存结算相互独立。 |
| Server/Gameplay/Trade/TownTradeSession.cpp | 询价后要读对应会话的真实报价，Respond 还价、确认、放弃需绑定最新 Token。最多两轮还价，过期、资金变化、竞争成交会让报价失效。阿福按采购单报价，其他居民需有个人需求。 |
| Server/Gameplay/Combat/TownCombat.cpp | S6 支持 NPC 主动追击、抢劫和多场战斗。自动攻击建议先设独立可控开关，隔离库验证。开战后不可取消，战斗结束再评估。 |
| Server/Persistence/TownCommitter.cpp、TownWriteFence.cpp | 已有异步 MySQL、角色写入保护和提交结果查证。任务已接取与资产提交成功是两个时点。未确认时不可重复下单。 |
| Server/GM、Client/UI/TownGMPanel.inl、Shared/Network/TownPlayerController.h | 沿用 F2 居民面板。已有 WatchedNpc 和所属连接可见的 GM 视图。当前六个子页分两行，新增入口需检查 1280 × 720 下的布局。 |
| Tests/Integration | 参考 TownFoodTest、TownTradeTest、TownBattleTest、TownEntryTest，沿用隔离专服、客户端脚本和实机截图。 |

## 建议第一轮实现顺序

以下是建议，具体类名、命令名和默认值尚未定稿。

1. 建立通用 C++ Agent、单 NPC 上下文、可替换的模型接口和共享请求调度器。默认关闭自动决策，先只启用小满。按 NPC 生成键配置模型、人格和目标。短期记忆先用有限的事件列表，记录决策摘要、动作、对象、结果，不要求模型输出隐藏推理。长期记忆持久化作为后续独立验收项。
2. 生成受限感知快照，包含游戏时间、餐次、饥饿、体力、金币、背包、自有生产进度、可见对象、已知价格与最近事件。不要把全服私有数据、其他角色底价、账号信息或源码提交给外部模型。
3. 约定结构化 JSON 计划，含目标和有序步骤。允许行动、物品、数量、目标、等待条件等字段，验证白名单、长度、参数边界和可见性。模型不得直接执行 GM 文本、SQL、任意函数或指定胜负、成交价及资产变化。
4. 执行器串行下发单步，行动开始前重新校验。等待成熟按游戏时间或事件唤醒。正常行动成功后继续原计划，环境失效时打断可取消任务并重规划。自己上一步造成的版本变化不应让整条计划无条件失效。GM 手动接管、死亡、重载、销毁和世界停止时撤销未完成请求或丢弃旧结果。
5. 加入异步 HTTP、超时、有限重试、并发及调用预算、无效输出降级。每个 NPC 同一时间最多一个有效规划请求，回调回游戏线程核对世界弱引用、角色实例与请求代次。区分本地测试提供器、降级策略和真实 DeepSeek。禁止在游戏线程阻塞等待。当前 AITown.Build.cs 已有 Json，尚需检查 HTTP 模块依赖。
6. 建议增加单 NPC 的启停、单次规划、查看感知与计划、重新规划、停止、查看最近执行结果。沿用奶油色、深绿、金边 UI。清楚展示当前提供器、降级原因、目标、当前步骤、剩余计划、耗时和失败反馈。默认不改变验收服现有居民资产。

## 模型和验收

- 参考 [DeepSeek 首次调用](https://api-docs.deepseek.com/zh-cn/) 和 [JSON 输出](https://api-docs.deepseek.com/zh-cn/guides/json_mode)。本次查阅时可用模型名为 deepseek-flash。用可配置的模型名，非流式调用 POST https://api.deepseek.com/chat/completions。开启 JSON 输出并在提示中给格式样例，处理空结果、截断和非法字段。
- [S9 专服密钥配置](NPC-S9.md#本机配置) 只使用专服私有文件。密钥不得进入客户端、日志、启动参数或受版本控制的配置。
- 正常路径示例：小满餐次尚未进食，只有 3 金和 1 份小麦，出售后购买并吃掉普通面包。验收真实余额、背包和餐次，不直接发放行动奖励。再测从空背包种植、等待成熟、收获、交易、买饭。
- 动态路径示例：计划向阿福卖麦，询价后阿福资金耗尽或报价失效。把失败原因和新状态反馈，观察是否重新选择商店。再测两个 NPC 竞争同一买家的余额，以及不同 NPC 间记忆、计划和回调隔离。
- 模拟延迟、超时、错误 JSON、重复回调、执行中手动接管、NPC 重载、死亡和旧请求返回。必须确认不会重复扣钱或越权行动。先用隔离环境测试，再用真实模型验证，分开报告结果。记录实测耗时、调用数、重规划次数和失败原因，写回开发日记，不虚构效果。

本机进程、备份和启动参数见未纳入版本控制的 Saved/Agent1/HANDOFF-LOCAL.md。
