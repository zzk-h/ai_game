# NPC-S7 · 通用 Agent 和 Mock 验收

**2026-12-29 已通过本机独立专服 Mock 验收，11 项自动化测试全部成功。** 设计依据见 [AI NPC 架构与阶段](AI-NPC-架构与阶段.md)。未调用外部模型。

## 通过条件

- 服务端创建五个独立实例，默认关闭，配置按生成键匹配。Mock 延迟返回结构化计划，不请求外部服务。
- 小满在有效餐次未进食，初始 3 金、1 麦、0 面包。一次规划后自主寻路并逐步执行。按当前商店价格，预期卖麦后 8 金，买面包后 3 金，进食后 0 麦、0 面包、3 金且本餐已完成。独立读库确认。
- 交易写入未确认前不能开始下一步。越界参数、重复或过期结果不能触发资产变化。停止、读档、手动接管后不得恢复旧队列。
- 使用端口 17893、独立库、测试时钟与专用开关 `-TownAgentQA`。不运行旧交易或抢劫脚本。低并发构建，专服与客户端分步启动，客户端上限 30 FPS。

## 代码导读

- [通用基类](../../Source/AITown/Server/AI/Core/AgentBase.cpp) 管理请求、当前和候选计划及执行游标。[计划协议](../../Source/AITown/Server/AI/Core/AgentPlan.cpp) 使用派生类的参数定义先校验完整响应，再发布可执行计划。四类记忆和当前执行上下文都进同一个 JSON 请求。
- [共享调度器](../../Source/AITown/Server/AI/Core/AgentScheduler.cpp) 默认两个并发槽，每个实例只持有一个世界内唯一请求号。撤销会清理排队、在途、已返回的请求。调度器只交付一次结果。关服先解绑和撤销，再停移动和销毁居民。
- [Mock 提供器](../../Source/AITown/Server/AI/Model/MockProvider.h) 用轮询模拟 250 毫秒延迟，无网络、无阻塞等待。它只传递值快照，不访问角色。[小镇测试策略](../../Source/AITown/Server/AI/Town/TownAgentManager.cpp) 读取快照中的餐次、物资、背包和实际价格。已经进食、夜间或无力购买时返回空步骤并等待，有面包则直接吃，有钱则先买，缺钱则计算需要卖出的数量。Mock/Meal 优先卖麦，Mock/FishFirst 优先卖鱼。Mock 不理解自然语言人格。
- [小镇派生类](../../Source/AITown/Server/AI/Town/TownNpcAgent.cpp) 提供规则、感知、行为目录与参数。S7 开放商店散卖小麦或鱼、购买普通面包、进食。按当前餐次标识复核意图，不因上一笔自行提交的版本递增就作废下一步。单次执行只发一份计划。自动模式在最后一步进食时允许预规划，空计划进入冷却。
- [行为模块](../../Source/AITown/Server/Gameplay/Action/TownNpcAction.h) 广播结构化终态。按角色、实例、任务序号匹配后只登记回执，下一次调度时才推进。查证中的写入继续由现有存档模块持有，不重复发单。

## 配置和操作

[TownAgents.json](../../Config/TownAgents.json) 通过 SpawnKey 匹配五个居民。默认全部关闭。自主决策独立于漏餐扣罚。启用或单次执行会影响当前库的资产，先在隔离服操作。

已授权 GM 在 F2 选居民后输入下列命令。`@` 由面板替换为当前居民的数字 ID。调试信息沿用现有本人回复通道。新可视化子页归 S10。

| 指令 | 行为 |
|---|---|
| `npc ai @ info` | 查看模型、模式、在途任务、累计请求数与最近反馈 |
| `npc ai @ sense`、`npc ai @ memory` | 获取当前感知摘要、最近三条实际经历 |
| `npc ai @ preview`、`npc ai @ plan` | 只规划，稍后查看目标与剩余动作。预览不执行 |
| `npc ai @ once` | 执行一次多步计划 |
| `npc ai @ on`、`npc ai @ off` | 持续决策、停止并撤销可取消的自有行为 |
| `npc ai @ cancel`、`npc ai @ replan` | 停止或重新规划。已经提交的事务仍会完成 |

## 复验

使用 Development Editor 的独立 `-server` 进程。先确认测试 MySQL 服务就绪，启动参数如下。接入真实模型前不需要密钥。

```text
UnrealEditor.exe "<项目>/AITown.uproject" /Game/AITown/Maps/Crops_Breeze_Paved_Avenue_L_ToyTown_Meadow_v4?game=/Script/AITown.TownGameModeBase -server -nullrhi -NoSplash -NoSound -NoMessaging -NoLiveCoding -NoSteam -corelimit=2 -unattended -TownGM -TownMarketTestDB -TownTestClock -TownAgentQA -port=17893 -MULTIHOME=127.0.0.1 -ModelContextProtocolPort=18036 -ExecCmds="t.MaxFPS 30,Automation RunTests AITown.Integration.AgentMeal+AITown.Server" -TestExit="Automation Test Queue Empty" -log=S7QAServer.log
```

[通用自动化测试](../../Source/AITown/Tests/Server/TownAgentTest.cpp) 用与小镇无关的 Send 行为验证协议、调度和双队列。[专服集成测试](../../Source/AITown/Tests/Integration/TownAgentIntegrationTest.cpp) 暂停测试日历，保存小满的测试初始状态，演练读档、预览隔离、途中接管，再下发单次决策。测试从隔离库独立读取结果并在正常结束时恢复小满原有角色属性与位置。版本号随写入递增。不要在日常存档上运行。

## 2026-12-29 · 低内存独立验证

第一次以单任务构建 AITownEditor，完成前 8 个编译项时系统可用物理内存降至 788 MiB，监测程序中止了本次构建，原模块映射保持 9623。没有在内存不足时启动专服或客户端。

用本机临时 C++ 程序链接 UE Core 和 Json，编译通用 Agent 源码、原 Mock 策略及派生类的行为目录，调用原商店、背包、餐次规则。用内存角色和本地回执代替世界、寻路和 MySQL。首次试跑因为临时角色未填有效职业和力技而被商店拒绝。补齐合法初始属性后，一次请求完成三次执行，记录三条经历。

| 回执 | 金币 | 小麦 | 普通面包 | 已进食餐次 ID |
|---|---:|---:|---:|---:|
| 出售 | 8 | 0 | 0 | 0 |
| 购买 | 3 | 0 | 1 | 0 |
| 进食 | 3 | 0 | 0 | 2 |

在同一程序内运行三组通用测试函数，30 条断言通过。独立程序校验了错误序号和重复回执被拒绝。以上结果不计作 UE Automation 或 MySQL 验收。

## 2026-12-29 · 专服实测

UE 5.9，Development Editor 模块 9703。增量构建限制为一个并行动作，41 项构建动作全部完成。本地日志 `Saved/Agent1/S7-build-152115.log`。独立进程 `-server -nullrhi`，本机 17893，数据库 `aitown_s1_qa`，测试时钟从第 1 天 23:30 开始，23:35 暂停。专服设置 30 FPS 上限，未启动客户端。

复验依据为本机 `Saved/Logs/S7QAServer-152455.log`。同一轮还有读档作废、预览、手动取消和死亡钩子用的请求。下表只统计最终成功的第 4 号请求。

| 日志行 | 观察 |
|---|---|
| 1906 | Mock/Meal 生成完整 3 步计划。从排队至收取用时 302.8 ms，含模拟延迟及帧调度，不能用于估计真实模型延迟 |
| 1908、1911 | 小满从住宅附近出发，经 5 个路点抵达商店，0 次重试 |
| 1914 | 卖出 1 麦，余额 3 → 8，版本 83 |
| 1918 | 购买 1 面包，余额 8 → 3，版本 84 |
| 1922 | 吃掉面包，晚餐完成，背包为空，版本 85 |
| 1924、1926 | 独立 MySQL 回读确认 `requests=1 walk=1 receipts=3 history=3 dbCoins=3 bag=0 fed=3 revisionDelta=3`。恢复测试角色后再次读库确认 `restored=1`，版本号继续递增 |
| 1927–2007 | AgentMeal、Agent.Plan、Agent.Queue、Agent.Scheduler 和 7 项原有服务端测试全部成功，测试进程返回 0 |

五个 Agent 初始均关闭。读档作废在途请求，另一居民仅预览，手动接管中止首次卖麦移动。死亡场景直接调用死亡处理钩子，未模拟完整的连续漏餐死亡。通用队列测试还覆盖了候选切换、模型指定的重新决策节点及重复反馈。S8 再验证完整生产循环、环境变化和议价竞争。

低内存监测按进程树约每 0.4 秒采样工作集。成功构建和专服运行分开进行，进程树工作集采样峰值分别为 866 和 1445 MiB，系统可用物理内存采样最低值分别为 1659 和 1163 MiB。工作集可能重复计算共享页。沿用 S6 的材质加载与 Windows CPU 统计告警，未修改素材，未测客户端画面或实际帧率。验收结束后 7793 时钟与原文件逐字节一致，17893 测试时钟也已恢复。
