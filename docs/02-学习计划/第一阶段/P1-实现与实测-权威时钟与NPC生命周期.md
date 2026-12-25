# P1 实现与实测记录 · 权威时钟、客户端时间映射与 NPC 生成销毁

> **历史基线说明**：本页记录的是提交 `5cf9ed3` 的 P1 首版实测（当时 H01 也是静止占位居民，08:30 销毁）。随后 P2 把 H01 改为有档案的农民“阿禾”，新增出工移动、AtHome/HeadingToWork/Working 状态与复制动画，H01 离场改为09:00；当前行为与证据以 [P2 实现与实测记录](P2-实现与实测-H01农民出工.md) 为准。本页其余时钟/管理器/复制结论仍是 P1 基线证据。

> 日期：2026-12-25　·　引擎：UE 5.9.0　·　验证环境：本机回环 `127.0.0.1:7777`，`UnrealEditor.exe … -server` 与 `-game` 双进程。
> 结论：**设计方案中的 P1-A～P1-D 首版已实现，并用真实服务器/客户端日志与截图验证。** 未构建独立 `AITownServer.exe`，未做持久化、NPC 移动/行为/交互；详见第 6 节边界。

## 1. 这版实际落了什么

| 文件 | 作用 |
| --- | --- |
| [`TownSimClock.h`](../../../Source/AITown/TownSimClock.h) | 纯 C++ 固定步时钟：20Hz、每步 +3 游戏秒、起始 Day1 08:00、整数 `ServerTick/TotalGameSeconds`、纳秒积累、卡顿截断与 overrun 计数 |
| [`TownWorldRuntime.h`](../../../Source/AITown/TownWorldRuntime.h) / `.cpp` | 服务器专属 UObject：由 GameMode Tick 喂入单调真实时间，按“时钟→NPC日程→发布快照/日志”逐步执行；不复制给客户端 |
| [`TownGameState.h`](../../../Source/AITown/TownGameState.h) / `.cpp` | 复制 `FTownClockSnapshot`；客户端在 RepNotify 时记录本地单调锚点，`GetEstimatedGameSeconds()` 做最多 0.5s 的显示外推；服务器权威写 |
| [`TownNpcBase.h`](../../../Source/AITown/TownNpcBase.h) / `.cpp` | `ANpcBase : ACharacter` 抽象权威基类：复制身份/外观状态、服务器生命周期方法、客户端只读绑定；无业务 Tick、无客户端生成/销毁 RPC |
| [`TownNpcPlaceholder.h`](../../../Source/AITown/TownNpcPlaceholder.h) / `.cpp` | 薄占位子类：复用已导入的 KayKit Rogue 普通/披风两种角色与待机动画 |
| [`TownNpcDefinition.h`](../../../Source/AITown/TownNpcDefinition.h)、[`TownNpcManager.h`](../../../Source/AITown/TownNpcManager.h) / `.cpp` | 服务器全局 `UNpcManager`：20 条定义与名册、演示日程扫描、唯一生成/销毁入口、日志 |
| [`TownGameModeBase.cpp`](../../../Source/AITown/TownGameModeBase.cpp) 等 | GameMode 改为 `ATownGameState`、在 `StartPlay` 启动 Runtime、`Tick` 推进真实时间并转发、`EndPlay` 收尾 |
| [`TownPlayUI.cpp`](../../../Source/AITown/TownPlayUI.cpp) | 移除客户端 `480 + floor(GetServerWorldTimeSeconds())` 预览公式，改为读取 `ATownGameState` 的权威快照/本地平滑外推 |
| [`Tests/TownEntryTest.h`](../../../Source/AITown/Tests/TownEntryTest.h) | 新增仅开发构建的 `-TownP1Observe` 自动观察器：本机测试注册/登录、每秒记录时钟与副本数、指定时刻截图、60s 退出 |

构建命令（在项目根执行；本机输出 `Result: Succeeded`，最终构建无 C++ 编译警告）：

```text
"<UE_5.9>/Engine/Build/BatchFiles/Build.bat" AITownEditor Win64 Development -Project="<项目目录>/AITown.uproject" -WaitMutex -NoHotReloadFromIDE -FromMsBuild
```

> 工程仍是 **Editor 目标 + `-server` 模式**验证；没有新增或宣称独立 Server Target。实现中 `UNpcManager` 在 Runtime 的 `Start()` 创建并强引用，主体逻辑可脱离渲染运行。

## 2. 运行方式与默认规则

- 服务器在 `StartPlay` 创建 Runtime，初始 `tick=0, TotalGameSeconds=28800`（Day1 08:00:00）。第一次 GameMode Tick 只建立单调时间基线；之后每累计满 50ms 执行一个固定步。
- 每步先 `ServerTick++`，`TotalGameSeconds = 28800 + ServerTick × 3`；随后 `UNpcManager::TickSchedule` 扫描 H01–H20，最后写 `ATownGameState::ClockSnapshot`；每 100 tick 写一条 Heartbeat。
- NPC 日程（仅本版演示节律，编译期默认）：`H01` 在第1个 tick 生成；此后约每20 tick（1现实秒）生成下一个，`H20` 在 tick380/GameSeconds29940（08:19:00）生成。`H01` 在 tick600/GameSeconds30600（08:30:00）销毁，`H20` 在 tick980/GameSeconds31740（08:49:00）销毁。第一版每个服务器世界只跑一波，不自动次日重生。
- 生成用 `SpawnActorDeferred` → `AuthorityInitializeFromDefinition` → `FinishSpawning` → `AuthorityMarkActive`；销毁由 Manager 调 `AuthorityBeginTeardown` 后 `Destroy()`。客户端通过 Generic Replication 自动生成/销毁本地副本，UI/日志只读。
- 客户端收到 `ClockSnapshot` 后以本地 `FPlatformTime::Seconds()` 为锚点；每秒显示值 = 快照 `TotalGameSeconds` + `elapsed × (SimulationHz × GameSecondsPerTick)`，`elapsed` 限制 0～0.5s；不向服务器提交本地估计、不用于 NPC 判断。HUD 显示 `第 N 天 HH:MM`。

## 3. 主验证 C：零客户端波次 + 一个完整观察端

原始日志仅留本地 `Saved/Logs/`（不进 Git），公开记录用下表脱敏摘要。服务器日志 `P1-Server-C-20261225-2128.log`，客户端 `P1-Client-C1-20261225-2128.log`。服务器 `ClockEpoch=4837086835815`，客户端锚点日志中的 epoch 相同。

### 3.1 零客户端时主循环自主运行与 NPC 生命周期

服务器从无客户端开始，观察端稍后才连接；服务器结果：

- 整个运行共记录 **20 次 `SPAWNED`、20 次 `DESTROYED`**；生成 ID 与销毁 ID 各是 H01–H20 的 20 个唯一值，无重复，无 `SPAWN_FAILED / DESTROY_SKIPPED / IgnoredTeardown`。
- 首个/末个生成：`tick=1, gameSeconds=28803, id=H01`；`tick=380, gameSeconds=29940, id=H20`。第一个/末个销毁：`tick=600, gameSeconds=30600, id=H01`；`tick=980, gameSeconds=31740, id=H20`。
- Heartbeat 实际抽取：tick1 active=1；tick100 active=6；tick200 active=11；tick300 active=16；之后最多20；tick2400/2500 active=0。100 tick 相邻 Heartbeat 日志壁钟差约4.946～5.013秒（含毫秒级日志采样，不是性能基准）。最终 `hitchFrames=0, overrunFrames=0`，没有 `CLOCK_HITCH/OVERRUN` 告警。
- 首个运行 A 曾暴露：`StartPlay` 到首帧的启动耗时被首 tick 当作 debt，产生一次 `CLOCK_HITCH rawNs≈652.9ms`。修正为“首帧只建立基线”后，正式 B/C/D 运行均为0次丢时告警。这是一次真实发现并修复的问题，不是测出来的性能优化。

### 3.2 服务端生成/销毁 → 客户端对应副本

观察端在服务器 `tick=249 / gameSeconds=29547（08:12:27）` 得到首个时钟锚点；当时 H01–H13 已存在，**同一帧初始复制绑定13个**：`H01…H13`。之后新生成的 `H14,H15,H16,H17,H18,H19,H20` 逐个绑定，日志时间相对服务器相应 `SPAWNED` 行约晚2～5ms（本机回环日志毫秒精度，仅描述本次）。

- 客户端最终 `BOUND=20` 个唯一 ID，`UNBOUND=20` 个唯一 ID；全部 `UNBOUND reason=EEndPlayReason::Destroyed`。
- 服务器每次 `DESTROYED` 到客户端相应 `UNBOUND` 的日志时间差本次约0～4ms；没有因为服务器 `Destroy()` 后客户端自行发 RPC 改业务状态。
- 客户端每秒采样 `views`：在登录后的首个样本为17，随后18、19、20；从约 `sample14` 开始随销毁逐秒递减，最终0。完整列表保存在原始客户端日志 `[TownTest][P1Clock]` 行。

### 3.3 客户端时间关联证据

客户端 `-TownP1Observe` 从进入后记录53个每秒样本（原始行带 `[TownTest][P1Clock]`）：

| 观测 | 本次结果 |
| --- | --- |
| 锚点/初始快照 | `epoch=4837086835815, tick=249, gameSeconds=29547`；`28800+249×3=29547` 一致 |
| 样本示例 | `sample0 snapshotTick=330 estimatedTick=330 snapshotGameSeconds=29790 estimatedGameSeconds=29792.100 views=17`；`sample52 snapshotTick=1371 estimatedTick=1371 snapshotGameSeconds=32913 estimatedGameSeconds=32915.741 views=0` |
| 外推是否有界/单调 | 53个样本 `estimatedTick` 从不倒退；`estimatedTick - snapshotTick` 仅0～1；`estimatedGameSeconds - snapshotGameSeconds` 为0.044～5.949游戏秒（小于本地0.5s×60=30游戏秒上限；实际每秒采样离最近快照较近） |
| 画面上时间 | [P1-NPC-Active-0819.png](../../../Art/TownShots/P1-NPC-Active-0819.png) HUD `第1天 08:19`、[P1-NPC-Departing-0841.png](../../../Art/TownShots/P1-NPC-Departing-0841.png) HUD `08:41`、[P1-NPC-Cleared-0904.png](../../../Art/TownShots/P1-NPC-Cleared-0904.png) HUD `09:04`；与同期日志推进方向一致 |

截图说明：镜头是跟随玩家的固定2.5D视角，只能框到小镇一部分，所以“日志中 alive=20”不等于截图能看全20人；截图用来看 HUD、部分居民在世界中出现/消失与场景。观察端玩家角色仍为已有 S2 玩家 Pawn；NPC 只是服务端权威生成/销毁的静态占位居民。

## 4. 验证 D：晚加入只收当前存活 + 同世界重新加入时间不重置

服务器 `P1-Server-D-20261225-2130.log`，`ClockEpoch=4838634476340`。D1/D2 是先后两次独立客户端进程，连接同一个未重启的服务器世界。

### 4.1 D1 · 晚加入，服务器已销毁 H01

- D1 日志 `P1-Client-D1-LateJoin-20261225-2130.log`；首个锚点 `tick=615, gameSeconds=30645`，按整数公式为 **Day1 08:30:45**。服务器日志中 H01 已经于 tick600 被销毁。
- D1 同一帧初始复制只绑定 **19个**：`H02…H20`；`H01` 从未在本客户端出现。`BOUND=19, UNBOUND=19`，随后这19个也都在销毁时解除；最后 `views=0`。
- D1 的53个时钟样本里 `estimatedTick` 单调不倒退，`estimatedTick-snapshotTick` 为0～1；说明其显示/外推是重新锚定在服务器**当前**快照上，而不是从08:00开始或补播已销毁NPC。

### 4.2 D2 · 同一服务器重连，无 NPC 复活、时间取当前值

- D1 自动退出后，服务器日志有 `Logout`；D2（`P1-Client-D2-Rejoin-20261225-2130.log`）自动用同一本机测试账号登录成功，服务器出现新的 `PostLogin` 与 `Enter pc=TownPlayerController_1 pawn=TownPlayerPawn_1`。账号/玩家对象属于既有 S2 内存测试系统，不是本版新增正式账号或持久化功能。
- D2 首个锚点 `epoch=4838634476340（与D1相同）, tick=2509, gameSeconds=36327` → **Day1 10:05:27**；相对D1锚点 tick +1894、游戏秒 +5682，`5682=1894×3`。`BOUND=0`、`UNBOUND=0`，其16个被读取的时钟样本 `views` 全部为0。客户端显示的是同一个运行中的服务器时间，不因重连回退。
- 证据口径：D2 在前16秒采样后由操作者手动停止，没有等它的60秒自动退出；这里只用于读取锚点/登录/零NPC证据，不宣称 D2 的完整60秒运行。

## 5. 其他验证与文件位置

- 首次服务器-only运行 `P1-Server-A-20261225-2119.log`：也已记录20次生成与20次销毁、结束时 activeNpc0，用于确认主循环没有用户连接也能完成整波。这是修正启动 hitch 前的版本。
- 首次带观察端运行 B 的日志在本地 `Saved/Logs/P1-Server-B-20261225-2124.log`、`P1-Client-B-20261225-2124.log`：同样20次生成/销毁和20次 BOUND/UNBOUND，仅作补充证据，正式引用取 C/D。
- 本次三张新截图原文件在本地 `Saved/Screenshots/WindowsEditor/`；为文档保留的副本已存到 `Art/TownShots/P1-NPC-*.png`（可随仓库交付，原始日志与旧截图仍在忽略目录）。
- 所有路径/启动命令中的本机用户名、机器标识、原始握手/账号标识不写进公开文档；日志摘录只保留 `[Town]`业务字段与相对时间。

复现骨架（每次用新的日志名，限定回环地址，不对外网开放原型）：

```text
UnrealEditor.exe "<项目目录>\AITown.uproject" /Game/AITown/Maps/L_ToyTown_Residential_v3 -server -port=7777 -MULTIHOME=127.0.0.1 -unattended -nosplash -NoSound -NoMessaging -NoLiveCoding -NoSteam -log=P1-Server-C-<run>.log
UnrealEditor.exe "<项目目录>\AITown.uproject" 127.0.0.1:7777?Name=P1Observer -game -windowed -ResX=1280 -ResY=720 -nosplash -NoSound -NoMessaging -NoLiveCoding -NoSteam -log=P1-Client-C1-<run>.log -TownP1Observe
```

`-TownP1Observe` 仅本机测试：自动以虚构昵称/固定四位测试码注册或登录、每秒写样本、约60秒自动退出；不是产品功能入口。

## 6. 尚未验证／本版明确未做

- **独立 Server 构建/打包未做**：本次仅 Editor 的 `-server` 模式；没有 `AITownServer.exe`、Linux 或容器部署证据。
- **NPC 只是静止外观**：ACharacter 的移动被禁用、无 AIController、无寻路/日程行为/交互/交易；20人外观复用已有 Farmer/Traveler KayKit 角色，不是最终美术阵容。位置为住宅门前占位，未做长时间防卡/遮挡验收。
- **日程参数仍是源码默认**：20Hz、比例、起始时间与演示波次在本版是代码常量；没有游戏内调速/暂停 UI，也未实现次日自动重生。Integer clock 支持任意后续tick推算跨日，但本次真实运行只到Day1约10:05（D2）；没有等待24分钟实测跨日显示。
- **网络条件**：仅本机回环，无注入延迟/丢包/抖动/断线超时；客户端外推不做RTT补偿，正常连接下允许小幅滞后，显示估计不参与权威。没有性能/并发压测，不写“已承载N人”结论。
- **持久化/恢复**：无存档；服务器重启 `ClockEpoch` 与新世界时间按初始08:00重新开始，属预期而非恢复。已有账号注册仍仅内存在进程内，不是正式账号系统。
- **旧预览数据未改**：玩家背包、`FTownVitals`（Coins=120等）仍是布局预览，不是经济系统；旧 M0 多玩家交易切片仍暂停。LLM未接入。
- 未做专门的“不规则帧/hitch注入单元测试”；本次证据来自真实本机进程日志与代码路径，自动化的异常Delta测试可在下一步补，不把边界写成已压测。

## 7. 当前状态一句话

**已验证**：Editor `-server` 零客户端固定步主循环能自主生成/销毁20个NPC；客户端时间改用服务端快照并平滑外推；在线观察端收到对应复制副本的生成/销毁；晚加入只得到当前存活集合，同世界重新加入时间按服务器当前值重锚。**还不是**独立打包服务器、完整NPC AI/玩法或生产级持久化系统。
