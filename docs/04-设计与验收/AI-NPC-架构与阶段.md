# AI NPC 自主决策架构 · NPC-S7 至 S10

设计已确认。本文描述目标架构，各阶段实测分别记录。起点为 [S6](NPC-S6.md) 的本地权威玩法。[S7 Mock 验收](NPC-S7.md) 与 [S8 计划和即时决策](NPC-S8.md) 已通过隔离专服测试。[S9 DeepSeek](NPC-S9.md) 已用真实 Flash 验证同一 Agent 的计划与即时答复，[S10](NPC-S10.md) 增加逐人查看计划、记忆、即时决策与反馈的 GM 面板。

## 两个核心模块

每个权威世界由 FTownServerRuntime 管理一套 Agent 管理器和共享调度器。居民注册成功后，按 SpawnKey 绑定独立 C++ Agent。角色仍由现有 NPC 管理器管理。Agent 不另建 Actor、网络副本或独立线程。普通居民使用同一个派生类，按配置区分人格、模型和偏好。特殊角色可重载策略和模型选择。职业只影响玩法加成。

**记忆**决定模型可依据的事实。**决策**组织上下文、安排请求、验证计划、管理当前和候选队列、串行下发行为并处理反馈。目标随多步计划返回。通用层只理解行为名称、参数描述和结果，不引用小镇玩法类。派生类提供能力目录、感知、业务前置条件、执行与中断方式。模型和 Agent 均无权写资产。

| 记忆 | 来源及更新 | 边界 |
|---|---|---|
| 规则 | 派生类从服务端配置与玩法说明构造只读规则 | 包括行动前提与代价，不给出隐藏底价 |
| 环境 | 决策前及关键事件后刷新可观察事实 | 游戏时间、餐次、自身身份与属性、生命体力、物资、增益、自己田网的归属及成熟时间、附近可见角色、公开价格、自身有效报价 |
| 人设 | 稳定生成键匹配独立配置 | 性格、偏好、长期倾向与策略选择分开 |
| 历史 | 按游戏时间追加实际经历，首版每人最多 32 条，内存保存 | 区分亲历、观察与传闻。预期收入不能记成已到账，玩家转述不能当成权威报价 |

## 类图与依赖方向

下图包含后续阶段。Core 和 Model 不依赖 Town，Mock 的场景选择逻辑放在小镇侧。共享请求只携带值快照，行为回调在游戏线程处理。

```mermaid
classDiagram
    FTownServerRuntime *-- FTownAgentManager
    FTownAgentManager *-- "0..*" FTownNpcAgent
    FTownAgentManager *-- FAgentScheduler
    FAgentBase <|-- FTownNpcAgent
    FAgentBase *-- FAgentMemory
    FAgentBase *-- "0..2" FAgentPlan
    FAgentBase --> FAgentScheduler
    FAgentScheduler --> IAgentModelProvider
    IAgentModelProvider <|.. FMockProvider
    IAgentModelProvider <|.. FDeepSeekProvider
    FDeepSeekProvider *-- FMockProvider
    FDeepSeekProvider --> IDeepSeekTransport
    IDeepSeekTransport <|.. FDeepSeekHttp
    FTownNpcAgent --> FTownNpcAction
    FTownNpcAction --> FTownTrade
    FTownNpcAction --> FTownSurvival
    FTownTrade --> FTownCommitter
    FTownSurvival --> FTownCommitter
    class FAgentBase {
        SelectModel()
        RequestDecision()
        Tick()
        OnActionFinished()
        Stop()
    }
    class FAgentMemory {
        Rules
        Environment
        Persona
        History
    }
    class FTownNpcAgent {
        CollectEnvironment()
        GetActionDefinitions()
        NeedsImmediateDecision()
        GetImmediateDefinitions()
        ValidateAction()
        ExecuteAction()
        CancelAction()
    }
    class IAgentModelProvider {
        <<interface>>
        Request()
        Cancel()
    }
```

## 一次决策如何落地

1. 请求包含四类记忆、可用行为及参数、当前目标与剩余步骤、触发原因、最近反馈和输出格式。能力目录保留可通过前序步骤满足条件的行为。例如只有 3 金时仍可规划先卖麦再买面包。
2. 模型返回目标、摘要和最多 8 个有序步骤。先整体验证 JSON、长度、字段、枚举、参数和可见目标。杜绝执行 GM 文本、SQL、任意函数、指定资产变化或战斗胜负。逐步执行时再查当前资源、餐次、距离、状态与权限。
3. 当前步骤被接取后等待带实例和任务序号的最终结果。保持现有写入保护及查证逻辑。移动到达、订单提交和资产确认是三个时点。已提交的写入或已开战的战斗必须等待结算。
4. 在游戏线程消费回执，一次只推进一项。成功后记录真实结果，失败按类型等待、重试、重规划或停止。请求代次、角色实例与任务序号过滤过期结果。自己上步造成的存档版本变化不整体作废计划。
5. 读档可能复用原 Instance，发起读档即使旧代次失效。GM 接管、死亡、销毁和世界停止同样处理，取消可中断的自有任务，绝不接手别人的任务。

### 行动失败后的自主重规划

服务端逐步判定行动。执行前校验拒绝、未接取、最终回执未完成时，撤销旧队列和预规划，释放自有交互。下一次计划请求附上失败计划的目标、摘要和完整步骤、按顺序完成的动作及即时交互、失败步骤及参数、失败阶段与原因。请求提交时重新采集环境。已废弃的步骤仅供观察，不进入待执行队列。AI 可选择新计划或空计划。成功放弃报价、计划执行完但目标未达成都不构成行动失败。

单次模式在同一上下文最多追加两次行动失败重规划，自动模式连续失败三次冷却 15 秒。停止、接管、上下文过期和模型响应错误与行动失败分开处理。接入付费模型后，追加规划与新计划产生的即时交互均可能产生费用。

```mermaid
sequenceDiagram
    participant A as Agent
    participant S as 共享调度器
    participant M as 模型
    participant W as 权威玩法
    participant DB as 存档
    A->>S: 记忆、行为目录、运行状态
    S->>M: 异步请求
    M-->>S: 完整计划
    S-->>A: 校验请求归属
    loop 当前队列
        A->>W: 复核并提交一步
        W-->>A: 接单序号
        W->>DB: 按版本提交变动
        DB-->>W: 写入或查证完成
        W-->>A: 实例、序号、终态
        A->>A: 更新历史、推进或重新决策
    end
```

## 计划与即时决策

同一个 Agent 共享四类记忆、模型、并发限额和权威回执。计划模式给出有序步骤。即时模式只回答当前交互的一轮，使用独立动作白名单与单动作 JSON。派生类在行动回执后声明是否需要即时回答。基类冻结当前计划，取消过期预规划，优先调度即时请求。每轮只执行一个答复，新的交互状态可继续下一轮。结束后复核原计划剩余步骤，只有失效时才丢弃队列。单次模式的一份计划可包含多轮即时响应。

S8 在卖方询价后应用即时模式，还价、接受、放弃都需绑定真实报价。买方仍按 S5 规则回应。未来对话也可在安全执行点进入即时模式，届时再定义对话动作及内容约束。即时请求异步执行，不能抢占已经提交的事务。

## 决策时机

执行状态与推理状态独立。优先稳定执行当前计划，每人最多一个有效请求和一个在途行为。候选只在当前队列结束并通过现实条件复核后接替。

- 初始化、空队列或明确唤醒时请求。无事可做时等待事件或冷却，避免每帧请求。
- 剩余耗时接近历史推理耗时加余量时提前请求，估时不足时按剩余步数判断。上下文标明尚未完成的行动。交易、战斗等依赖未知结果时推迟预规划。
- 模型可用步骤字段 `reconsiderAfter` 设置决策节点，等真实结果后再决策。突发事件由派生类分级，必要时废弃候选或在安全点中断当前计划。
- 感知中的成熟、餐次用游戏分钟。模型延时、限流、超时用实际运行时间。暂停日历不能阻塞网络或存档。

## 开发阶段与验收顺序

[S9](NPC-S9.md) 把模型切换和来源标记纳入调度。Agent 提交动作目录的值副本作为本次校验依据，HTTP 回调只持有有界响应缓存。收到回复后再次使用当前动作目录和实时业务条件校验。报价锁定时只提供接受和放弃，不能再次还价。只有专服的 HTTP 实现读取密钥。默认本地 Mock，GM 可以给单个空闲居民切换模型。

[S10](NPC-S10.md) 的调试数据流如下。查询不会生成计划，也不会插入模型上下文。

```mermaid
flowchart LR
    Scheduler[FAgentScheduler] -->|槽位耗时| Core[FAgentBase]
    Core -->|计划与有界调用记录| NPC[FTownNpcAgent]
    World[服务端当前感知] --> NPC
    NPC -->|BuildView| Manager[FTownAgentManager]
    Manager -->|每 250 毫秒检查订阅| PC[ATownPlayerController]
    PC -->|仅拥有者复制 FTownAgentView| F2[STownPlayUI]
    F2 -->|选择单个居民或取消| PC
```

| 阶段 | 交付 | 验收 |
|---|---|---|
| S7 基础闭环 | 通用记忆与队列、每居民独立实例、共享调度、Mock、配置、结构化结果、基础 GM | 五人独立启停，一次 Mock 生成卖麦、买面包、进食，核对日志和隔离库，验证过期结果与手动接管 |
| S8 动态计划 | 生产等待、收获、即时议价、战斗中断、主动节点、突发事件与预规划策略 | 空背包谋生，报价被抢后改道，验收候选失效和有限重试 |
| S9 模型接入 | DeepSeek 异步 HTTP、并发预算、超时、限流、熔断与降级 | 分开记录 Mock、故障注入与真实模型表现。密钥只在专服进程读取 |
| S10 可视化与综合验证 | 延续 F2 奶油色、深绿、金边风格，授权连接查看所选居民的目标、感知、步骤、反馈和指标 | 单个 1280×720 客户端实机、并发竞争、截图与脱敏日志，记录实际耗时和调用量 |

所有写入式测试只用隔离服和测试时钟。默认关闭自主决策及主动抢劫，生存结算保持独立。后续长期记忆、人物关系与大规模压测另行验收。
