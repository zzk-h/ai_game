# ANPCBase · NPC 基类设计 v0.1（评审草案）

> 日期：2026-12-25　·　状态：**草案已按主理人确认的总体方案落为首版**。实现采用抽象 `ANpcBase : ACharacter` + `ANpcPlaceholderVillager`（复用已有KayKit Rogue外观）、`FName NpcId` H01–H20、复制身份结构等；真实构建/日志/截图及未实现边界见 [P1 实现与实测记录](P1-实现与实测-权威时钟与NPC生命周期.md)。本文保留设计推演，不再表示“尚未实现”。
> 适用范围：UE5.9 Dedicated Server 权威的第一阶段。前半部分给评审结论，末尾给实现时可对应的 C++ 轮廓（示意，不是当前仓库代码）。

## 1. 设计目标

`ANPCBase` 是 AI 小镇中所有“有世界实体”的 NPC 的公共基类，第一版必须回答四件事：

1. **我是谁**：稳定的 NPC 身份、角色/外观索引、所属住宅槽位。
2. **我在客户端怎么被看见**：服务端权威 Actor 及其复制属性使观察客户端自动生成/销毁对应 Actor 副本；客户端根据复制身份绑定外观。
3. **我何时开始/结束**：服务器创建后初始化；服务器销毁后客户端收到销毁并清理表现。
4. **我不负责什么**：不自行 Tick 决策、不自行决定何时生成/销毁、不做交易/记忆/全局调度；这些属于 `UNPCManager` 和后续领域系统。

**核心原则：Manager 是“导演”，NPC Base 是“带权威身份的演员”。** 演员不自己写剧本，更不听客户端指挥。

## 2. 推荐选型：`ANPCBase : public ACharacter`

推荐声明为抽象 C++ Actor（概念）：

```cpp
UCLASS(Abstract, BlueprintType)
class AITOWN_API ANPCBase : public ACharacter
{
    GENERATED_BODY()
    // ...
};
```

| 选型 | 采用 | 理由 | 代价/控制 |
| --- | --- | --- | --- |
| **继承 `ACharacter`（推荐）** | ✅ | 以后 NPC 要站立、移动、动画、寻路/交互时，天然需要 Capsule、CharacterMovement、SkeletalMesh、Root Motion；现在打好基类，后续不必换父类重做 | 比纯数据 Actor 重一点，但第一阶段仅20个且不启用 AI/移动，成本可接受 |
| `AActor`＋后期再加组件 | 备选 | 最轻、纯展示/数据也可 | 以后从走到动画/导航往往要再造 Character 结构，继承层次返工 |
| `APawn`＋自写移动 | 不推荐 | 可控但重造 CharacterMovement 网络预测 | 分散服务端学习重点 |

配套约定：

- `AIControllerClass = nullptr`、`AutoPossessAI = Disabled`；第一阶段**不给每个 NPC 独立 AIController 或自走逻辑**。
- 第一阶段不靠 `PrimaryActorTick` 推业务状态；全局规则由 `UNPCManager` 的固定主循环调度。后续若移动/动画需要组件 Tick，只用于表现/移动，不把宏观决策藏进 NPC Tick。
- 第一阶段无碰撞阻挡/伤害/交互；需要时以配置或后续组件加。

> 如果主理人更希望 NPC 只是“全局表里的数据显示”，也可选 `AActor`；但既然以后是手办居民，推荐现在就按 `ACharacter` 定型。

## 3. 职责边界

| 层 | 负责 | 不负责 |
| --- | --- | --- |
| **`UNPCManager`（服务器全局）** | 20 个 NPC 名册、定义索引、何时 Spawn、何时 Destroy、活动句柄表、固定主循环调度、生命周期日志 | 不把外观/动画绑定细节写进 Manager；不为每个 NPC 各写一套全局逻辑 |
| **`ANPCBase`（本设计）** | 可复制权威身份、客户端视觉绑定、创建/销毁对应的 Actor 生命周期、通用校验/日志钩子 | 不决定自己出生/死亡；不读客户端输入；不含饥饿/金币/信任/交易；不做全局寻路/日程 |
| **具体子类（如 `ANPCPlaceholderVillager`）** | 提供一种可被初始化的表现；覆盖外观/动画钩子 | 不改变生成/销毁权威；核心规则尽量复用基类 |
| **观察客户端** | 收到复制 Actor 后创建本地副本、依 `VisualKey` 显示头像/模型；收到销毁后清理 UI/音效 | 不授权生成/销毁、不修改复制的身份/状态字段、不持有隐藏权威数据 |

> 第一阶段只有“逻辑存在→Actor 在场”一个概念：Manager 生成权威 Actor = 逻辑 NPC 激活；Manager 销毁 = 不在场。停止视觉但保留逻辑的“休眠/停用池”不在当前范围，若以后引入“隐藏但不销毁”必须区分 `NPC存在状态` 与 `是否可见`，不要用 Destroy 冒充休眠。

## 4. 数据模型：不可变定义 vs 运行期实例

不要把所有数据塞进基类或直接复制整张配置表。区分三层：

### 4.1 `FNPCDefinition` · 不可变配置（服务器权威来源，客户端可只读解析）

可作为 `UDataAsset`/`UDataTable` 行或首版服务器加载的 JSON；建议以后用 DataTable/DataAsset 管理，使新增角色不用改代码。

| 字段 | 类型 | 示例 | 说明 |
| --- | --- | --- | --- |
| `NpcId` | `FName` | `H01` … `H20` | **稳定唯一键**；日志、事件、存档和后续引用都用它，不用易变的 Actor 显示名 |
| `DisplayName` | `FText`/`FString` | 可选 | 第一阶段可先呈现 ID；不强制把所有姓名放进基类复制 |
| `ArchetypeId` | `FName` | `Villager.Placeholder` / `Farmer` | 逻辑角色类型；以后决定表现/行为/可做工作 |
| `VisualKey` | `FName` | `Placeholder_A` / `KayKit.Rogue` | 客户端外观绑定键；表现与逻辑解耦 |
| `HomeSlot` | `int32` 或 `FName` | `1..20` / `H01` | 对应住宅；建筑平面是美术背景，第一阶段仅逻辑字段 |
| `SpawnTransform` | `FTransform` | 由 Manager/日程生成 | 初始位置；静态阶段每 NPC 固定一个合理点，后续改由主循环/日程给 |
| `DefaultActorClass` | `TSoftClassPtr<ANPCBase>` | `ANPCPlaceholderVillager` | **服务器生成哪个 C++ 子类**；不复制给客户端，客户端由 replicated class 自动建相同类 |
| `VisualScale` / `CapsuleRadius` 等 | 可选 | | 与外观/碰撞相关，后续需要时再加；不把20个特例写死在基类 |

**复制原则**：不把 `FNPCDefinition*` 裸指针/整张表通过 RPC 发给客户端；只复制稳定的 `NpcId/ArchetypeId/VisualKey/HomeSlot` 等轻量身份字段。客户端若做本地化/贴图，通过本地 `UNPCDataRegistry` 用 ID/Key 查不可变定义。

### 4.2 `FNPCReplicatedState` · 公开给客户端的只读运行态（基类内置，第一阶段最小）

可先用 RepNotify 的聚合结构或独立复制属性（实现时按 UE 复制清晰度选；推荐小型 `USTRUCT`）：

| 字段 | 类型 | 第一阶段用途 | 后续 |
| --- | --- | --- | --- |
| `NpcId` | `FName` | 客户端唯一标识/查定义/名册显示 | 始终稳定 |
| `ArchetypeId` | `FName` | 逻辑类型/后续表现分支 | 始终 |
| `VisualKey` | `FName` | 客户端按 Key 绑定占位/后续模型 | 可随外观变更更新 |
| `HomeSlot` | `int32` | 名册/住宅对应；只读 | 始终 |
| `StateRevision` | `uint32` | 仅服务端递增，客户端用于日志/避免重复应用 | 后续每次公开状态变更提交 |

第一阶段**不放入**：真实金币、库存、饥饿、信任、隐藏真相、AI 决策依据、任意客户端可写字段。以后若加活动状态（如某日程状态），优先由扩展枚举/组件或 GameState 全局快照表达；不要把所有领域数据无限塞进基类。

### 4.3 服务器私有运行态（基类内，不复制）

| 字段 | 类型 | 用途 |
| --- | --- | --- |
| `Definition` | `TObjectPtr<const UNPCDefinition>` 或已解析 `FNPCDefinition` | 服务器初始化/校验/后续逻辑读取；不可变 |
| `Lifecycle` | `EAuthorityLifecycle`：`Uninitialized / Active / PendingDestroy` | 单写者状态机，防重复初始化/销毁 |
| `SpawnReason` / `SpawnedAtServerTick` | enum/int64 | 服务器日志/调试；可后续用于恢复/审计 |
| `LastObservedRevision` | uint32 | 服务器只增/客户端去重（客户端可用私有） |

**权威数据只有一个写者**：服务器 `UNPCManager` 在生成后调用 `AuthorityInitialize...` 设置基类复制身份；客户端只读。若以后把某状态放 Manager 全局表，则 Actor 上的复制字段只是投影，不能在服务器 Actor 与 Manager 各存一份可写真相。

## 5. 生命周期契约（最重要）

### 5.1 服务端创建（Manager → 权威 Actor → 自动复制到客户端）

1. `UNPCManager` 在服务器主循环中作出决定（例如到配置的生成时刻/tick）。
2. Manager 解析定义：找到 `DefaultActorClass`、计算/取出该 NPC 的 `FTransform`。
3. **必须用延迟生成** `World->SpawnActorDeferred<ANPCBase>(...)`，先调用 `AuthorityInitializeFromDefinition(Definition, SpawnContext)` 填好复制身份/初始 `VisualKey`，再 `FinishSpawning`（或 `UGameplayStatics::FinishSpawningActor`）。这样初始复制包就带正确身份，客户端不会先看到一个默认空 NPC 再跳变。
4. 初始生成参数建议：`SpawnCollisionHandlingOverride = AlwaysSpawn`（第一阶段位置由权威给出，不因占位碰撞失败）；`bReplicates=true`、`bNetLoadOnClient=true`、`bAlwaysRelevant=true`（仅20个且需所有观察端可见，后续大世界再谈相关性）。
5. Manager 登记活动表并写日志：`NPC_SPAWN_REQUESTED` → `NPC_SPAWNED`（NpcId、ActorName、Class、位置、serverTick、reason）。
6. UE 网络层把新复制 Actor 同步给已连接及后加入客户端；服务器不需要在客户端手动 `SpawnActor`。

### 5.2 客户端生成副本

1. 客户端收到 Actor 通道/初始复制属性，自动创建相同 C++ 类的客户端 Actor 副本（bReplicate）。
2. 客户端**不能假设 `BeginPlay()` 时所有复制字段已到齐**。基类用 `ReplicatedUsing=OnRep_NpcState`（或等价）在身份有效后调用 `RefreshClientPresentation()`；`BeginPlay` 也可以幂等触发一次待就绪检查。
3. `RefreshClientPresentation()` 只做表现：按 `VisualKey` 绑定模型/占位网格、位置、名牌/UI；若身份无效则保持空占位，绝不猜测或自己分配 NPC。
4. 客户端日志（仅客户端进程）：`[NPC][View] Bound id=H01 actor=... visual=...`。服务端可另记 `NPC_VIEW_INITIALIZED`（若需要跨客户端证据）。

### 5.3 服务端销毁 → 客户端销毁副本

1. 仅 `UNPCManager` 在服务器 tick/配置规则决定销毁；**基类不链式自毁**。
2. Manager 先在活动登记中标记/移除（防止同一 tick 再次被调度），写 `NPC_DESTROY_REQUESTED`；调用基类 `AuthorityBeginTeardown()` 做服务器断言/日志（不复制半销毁状态，除非以后需要渐隐）。
3. Manager 对权威 Actor 调用 `Destroy()`（或 `LifecycleTags` 等由实现选择）；UE 网络层自动向客户端复制销毁。
4. 客户端副本 `EndPlay(Destroyed)`；基类清理绑定（卸载表现、移除世界标记、通知 UI/音效清理）。若因关卡卸载/断线重连等其它 `EndPlayReason`，同样幂等清理但不修改任何服务器数据。客户端不得因清理动作反向发 RPC 让服务器删 NPC。
5. 服务端 `EndPlay` 记录 `NPC_DESTROYED`（包含 NpcId、原因、tick）。销毁完成后 Manager 可在未来规则下用同一 `NpcId` 重新生成新 Actor（新实例/新 NetGUID）；旧实例已完全销毁，不复用 UObject 指针。

### 5.4 晚加入/重连观察者

- 已连接客户端不会收到此前已销毁 NPC 的历史 Actor；当前仍活动的 NPC 会通过 UE 初始复制出现在晚加入者的世界中。
- 客户端 UI 的“当前在场名单”应由当前复制的 Actor/权威快照重建，而不是依赖本地曾经收到过的 Spawn/Despawn RPC 历史。
- 断线不会导致 NPC 销毁：NPC 生命周期由服务器世界状态决定，与观察客户端连接无关。

## 6. 成员与接口草案

> 以下只定义职责/签名方向，具体类型（FText/FString、FName/Tag、组件拆分）可在实现时微调。基类不暴露任何可由客户端调用的 Spawn/Destroy/改状态 RPC。

### 6.1 公开只读

| 接口 | 端 | 作用 |
| --- | --- | --- |
| `FName GetNpcId() const` | 双端 | 稳定身份 |
| `const FNPCReplicatedState& GetReplicatedState() const` | 双端 | 只读公开运行态（客户端表现/UI读） |
| `bool IsAuthoritativelyActive() const` | 服务器 | 仅在 Active 时可被调度/销毁 |
| `FString GetDebugString() const` | 双端 | 日志用 ID/类/状态摘要，不含隐私 |

### 6.2 服务器专用（普通 C++ 方法，不是 RPC）

| 接口 | 约定 |
| --- | --- |
| `void AuthorityInitializeFromDefinition(const FNPCDefinition& InDef, const FTransform& SpawnTM)` | 只能在服务器、生成完成前由 Manager 调用一次；检查 `HasAuthority()`、未初始化、定义有效；写复制身份；不在这里生成其他 Actor |
| `void AuthorityMarkActive()` | FinishSpawning 后由 Manager 调用；状态 `Uninitialized→Active`，服务器日志 |
| `void AuthorityBeginTeardown(ENPCDestroyReason Reason)` | Manager 调用的销毁前钩子；状态→`PendingDestroy`，取消可能的后续日程/计时，不自行 Destroy |

### 6.3 生命周期/复制回调

| 回调 | 端 | 说明 |
| --- | --- | --- |
| `virtual void BeginPlay() override` | 双端 | 服务器仅做组件自身安全初始化；客户端尝试调用幂等 `RefreshClientPresentation`（若身份尚未就绪则等待 RepNotify） |
| `virtual void EndPlay(const EEndPlayReason::Type Reason) override` | 双端 | 客户端解绑表现/清理；服务器日志/状态清理；调用 Super |
| `virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override` | 双端 | 注册复制身份/公开状态的最小集合 |
| `virtual void OnRep_ReplicatedState()`（宏生成或自定义） | 客户端 | 仅表现刷新/日志；不修改权威字段 |
| `virtual void RefreshClientPresentation()` | 客户端 | 幂等的“按当前复制身份绑定外观”；基类可空实现/默认占位绑定，子类可覆盖 |
| `virtual void OnAuthorityActivated()` / `OnAuthorityTeardown()` | 服务器 | 给子类的扩展钩子；基类默认记录；不放业务规则 |

> 后续若有蓝图子类，可把这些虚函数包成 `BlueprintNativeEvent`/`BlueprintImplementableEvent`；第一阶段纯 C++ 可先用 `virtual`。不要使用 `Server`/`Client`/`NetMulticast` UFUNCTION 这些函数（它们不是 RPC）。

## 7. 一个最小 `ANPCBase` 伪代码轮廓（仅示意）

```cpp
// 非当前仓库源码；仅表达生命周期与单写者约束。
UCLASS(Abstract)
class ANPCBase : public ACharacter
{
    GENERATED_BODY()
public:
    ANPCBase();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

    FName GetNpcId() const { return State.NpcId; }
    const FNPCReplicatedState& GetState() const { return State; }

    // Authority only; NOT RPCs. Called by UNPCManager.
    void AuthorityInitializeFromDefinition(const FNPCDefinition& Def, const FTransform& TM);
    void AuthorityMarkActive();
    void AuthorityBeginTeardown(ENPCDestroyReason Reason);

protected:
    virtual void OnRep_ReplicatedState();
    virtual void RefreshClientPresentation(); // idempotent, read-only
    virtual void OnAuthorityActivated() {}
    virtual void OnAuthorityTeardown(ENPCDestroyReason Reason) {}

    UPROPERTY(ReplicatedUsing = OnRep_ReplicatedState)
    FNPCReplicatedState State;

private:
    EAuthorityLifecycle Lifecycle = EAuthorityLifecycle::Uninitialized;
    // Definition / SpawnedAtTick / SpawnReason are server-only.
};
```

首版实际落在 `Source/AITown/TownNpcBase.h/.cpp`、`TownNpcDefinition.h`、`TownNpcManager.h/.cpp`、`TownNpcPlaceholder.h/.cpp`（当前模块为扁平目录）。没有单独建立 `NPCDataRegistry`/独立 `NPC` 子目录；20条定义由 Manager 初始化。首版继续用 Editor `-server` 验证，独立 Server Target 未在本次实现范围内。

## 8. 网络与安全清单

- `bReplicates = true`；`bAlwaysRelevant = true`（仅当前小规模观察需求）；`SetReplicateMovement(false)` 保持静态或等以后移动阶段再开。ACharacter 自带组件由引擎创建；确保复制通道在服务器 `FinishSpawning` 前已满足条件。
- 类必须编译到服务器和客户端目标中；仅服务器用的 Manager/数据表不要放在客户端可调用的公开 RPC 里。客户端只读定义用于表现。
- `ANPCBase` 第一阶段**没有任何客户端可调用 RPC**。以后若需要交互，应在专门组件/PlayerController RPC 上写服务器校验，不由客户端直接向 NPC Actor 下令 Spawn/Destroy/改金币。
- 客户端 `OnRep_*`/`RefreshClientPresentation` 只读本地复制状态，不能 `Set` 权威字段/触发服务器动作；若 Blueprint 暴露，避免做成可被 UMG 直接 set 的公开可写状态。
- 视觉资源/Actor 类选择由服务器 `DefaultActorClass`/`VisualKey` 决定；客户端不从请求字符串或网络任意类路径动态加载。
- 复制身份字段不包含密钥、隐藏真相或大配置表；服务器日志可记隐藏数据，客户端日志/UI 只读公开部分。

## 9. 日志与验证（为后续实现做准备）

建议统一前缀 `[AITown][NPC]`（具体 logger/category 实现时定），至少：

- 服务器：`NPC_SPAWN_REQUESTED`（id/tick/reason）、`NPC_SPAWNED`（actor name/class/location）、`NPC_DESTROY_REQUESTED`、`NPC_DESTROYED`（reason）、非法重复初始化/销毁的警告。
- 客户端：`NPC_VIEW_BOUND`（NpcId、VisualKey、ActorName、client frame/time）、`NPC_VIEW_UNBOUND`（NpcId、EndPlayReason）。
- 验收时可做：服务器在 tick T 创建 `H01` → 所有已连接客户端出现本地副本并正确显示 `Placeholder_A`；稍后服务器在 tick T2 销毁 → 所有客户端副本消失；晚加入客户端只见当前仍存活的 NPC；关闭客户端不影响服务器名册或生命周期继续。

## 10. 明确不做 / 避免的坑

- ❌ 把 `UNPCManager` 的生成/销毁循环写进 `ANPCBase::Tick` 或让 NPC 自己 `Destroy()`。
- ❌ 客户端在 BeginPlay 里自行 `SpawnActor` NPC 或根据本地计时决定销毁；也❌收到 Spawn RPC 就相信自己拥有权威。
- ❌ 用普通 `SpawnActor` 先默认初始化、随后才设置 ID 导致客户端先出现无名/错误外观的瞬时副本（优先 `SpawnActorDeferred`）。
- ❌ 假设客户端 `BeginPlay` 已拿到复制字段；必须按 RepNotify/幂等刷新处理初复制与晚到。
- ❌ 在复制结构里放 `UNPCDefinition*`、`AActor*` 跨端指针或整张配置表；跨端只传稳定 ID/Key。
- ❌ 把交易/金币/饥饿/信任/LLM 都塞进 `ANPCBase` 成为上帝类；它们属于后续独立系统/组件。
- ❌ 把“销毁 Actor”当作“暂时不可见”；若以后要对象池/隐藏，另设计可见性与逻辑状态，不混同当前 Destroy 语义。

## 11. 首版实现采用的取舍（原评审问题已定）

1. **继承 `ACharacter`**：已实现为抽象 `ANpcBase : public ACharacter`；静止占位，移动禁用，无独立 AIController。
2. **抽象基类＋薄占位子类**：已实现 `ANpcPlaceholderVillager`，直接复用已导入的 KayKit Rogue `TownFarmer/TownTraveler` 两套骨骼网格与待机动画（不是灰色占位块）；基类不绑定任何美术资源。
3. **`FTownNpcReplicatedState` 最小字段**：实际复制 `NpcId/ArchetypeId/VisualKey/HomeSlot/StateRevision`；没有公开 Idle/Working 等活动状态，生命周期仍由 Actor 存在/销毁表达。
4. **职责划分**：已由 `UNpcManager` 单写生成/销毁，`ANpcBase` 无业务 Tick/无客户端 RPC；`ATownGameState` 只负责时钟快照。真实证据与限制见 [P1 实现与实测记录](P1-实现与实测-权威时钟与NPC生命周期.md)。
