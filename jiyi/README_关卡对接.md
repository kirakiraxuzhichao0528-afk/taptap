# 关卡对接说明

适用工程：jiyi.uproject，UE 5.7，RoomHoldReset 插件。本文只写房间与关卡之间的对接；房间界面、开场、特效等程序内部说明见 `Plugins/RoomHoldReset/README.md`。

**谁看哪里**
- 关卡制作人：「最短接入流程」→「正式关卡负责人」→「交付时需要提供」，以及「需要你决定的事」。
- 房间 / 入口负责人：「数据资产 DA_RoomLevels」。
- 测试：「GM 测试命令」「验收顺序」。

## 最短接入流程（关卡制作人）

1. 和房间负责人约定：**Level Id**（拼写定下后不改）、**目标数量**、每个目标是什么、地图路径。
2. 地图用玩法自己的 GameMode / 控制器 / 角色 / UI，不要用测试关卡的 RoomTestLevelGameMode。
3. 每完成一个目标：`Get Game Instance Subsystem → Room Level Progress → Report Objective(Level Id, 目标序号)`，序号从 0 开始。
4. 关卡结束（成功或失败都一样）：`Finish Level And Return`。不要自己 Open Level 回房间。
5. 交付后由房间负责人在 DA_RoomLevels 里把该关的 Map 换成你的地图，然后按「验收顺序」走一遍。

进入关卡不需要你接任何东西：房间那边点关卡按钮后会自动打开你的地图。

## 对接速查

完成数据不需要手动传给房间：关卡里调用下面的节点即自动存档，房间读同一个存档。

| 时机 | 节点（Room Level Progress 子系统） | 参数 |
|---|---|---|
| 完成第 N 个目标 | Report Objective | Level Id、Objective Index = N-1（从 0 开始，小于 Objective Count） |
| 关卡结束（成功或失败） | Finish Level And Return | — |

进度按完成目标数 ÷ Objective Count 计算，顺序不限，重复报告同一目标不累计。

**选择关卡面板上的所有名字都在 `/Game/RoomTests/DA_RoomLevels` 里填写**，不要在 WBP 里写死，也不使用地图名：

- 面板顶部的系列名（如「音乐关」）：**Entrances** 表的 Display Name。
- 每个关卡按钮上的关卡名（如「音乐关卡1」）：**Levels** 表的 Label。
- 右侧进度（NEW！/ 33% / 100%！/ 未解锁）：自动计算，无需填写。

## 数据资产 DA_RoomLevels（房间 / 入口负责人填写）

打开 `/Game/RoomTests/DA_RoomLevels` 手动填写并保存。缺了会导致面板标题为空、关卡不显示或进度计算错误；收集页也直接读取这些数据。

**Levels**（每关一行：一行 = 一个 Label = 一个 Level Id = 一张地图）：

| 字段 | 含义 | 能否随时改 |
|---|---|---|
| Level Id | 存档 ID，双方约定，关卡侧报告进度时填它 | **定下后不要改**，否则旧进度对不上 |
| Entrance Id | 挂在哪个物品入口下，与物品实例的 EntranceId 一致 | 可以 |
| Label | 按钮上显示的关卡名 | 可以 |
| Map | 点击后打开的地图；正式关卡交付后替换 | 可以，进度跟 Level Id 走 |
| Initially Unlocked | 开局即解锁 | 可以 |
| Prerequisites | 前置 Level Id；所有前置的进度都**大于 0%** 即解锁；仅在未勾选 Initially Unlocked 时生效 | 可以 |
| Objective Count | 该关目标数量，默认 2，范围 1–30；进度 = 完成数 ÷ 目标数（1/3 显示 33%） | 上线前定好 |

**Entrances**：每个入口一行，Entrance Id + Display Name（系列名，显示在选项面板顶部）。

**DefaultRoom**：直接运行测试地图时的返回位置，当前为 `/Game/Untitled`。从房间进入时以实际来源地图为准。

注意：
- 所有地图和 Level Id 必须唯一，前置关系不要形成循环。不要移动 DA_RoomLevels（代码按固定路径加载）。
- Objective Count 必须与关卡负责人确认：Report Objective 的 Objective Index 只能是 0 到「数量 − 1」，超出会被拒绝。之后改小，超出新数量的已完成目标不再计入；改大，原本 100% 的关卡会降为部分完成。
- 入口开放：一个入口只要有任意一关已解锁就算开放；未开放的入口物品不可交互。有 NEW（已解锁但从未进入）关卡的入口物品会发光描边。

## 测试关卡（现在提供的内容）

八张空地图共用一个纯 UI 测试界面（马赛克出现），没有角色和玩法。每张只有三个按钮：未通关（0%）、完成50%目标、完成100%目标；点击后先保存，再返回房间。低于已有完成度的按钮禁用。

| Level Id | Entrance Id | 测试地图（/Game/RoomTests） | 解锁条件 |
|---|---|---|---|
| Tutorial | Doll | LV_Test_Tutorial | 初始开放 |
| Ring01 | Ring | LV_Test_Ring01 | Tutorial 有进度 |
| Ring02 | Ring | LV_Test_Ring02 | Ring01 有进度 |
| Ring03 | Ring | LV_Test_Ring03 | Ring02 有进度 |
| Music01 | Music | LV_Test_Music01 | Ring01 有进度 |
| Music02 | Music | LV_Test_Music02 | Music01 有进度 |
| Music03 | Music | LV_Test_Music03 | Music02 有进度 |
| Top01 | Top | LV_Test_Top01 | Music01 有进度 |

“有进度”指完成度大于 0%。音乐1只需套圈1有进度即开放，不需要套圈三关全部完成。增加新关卡只需在 DA_RoomLevels 加一行，同一入口的多关共用一个 Entrance Id，不需要在场景里多摆交互物；收集页会自动把新关卡算进该分类（分类总目标数变多，同样的完成数对应的百分比会下降）。每关目前 2 个目标。

测试地图使用 RoomTestLevelGameMode。**正式地图应使用玩法自己的 GameMode、控制器、角色和 UI**，不要沿用测试 GameMode。

## 正式关卡负责人：报告目标和结束关卡

1. 完成第 N 个目标：`Report Objective(LevelId, ObjectiveIndex = N-1)`。
2. 关卡结束（成功或失败）：`Finish Level And Return`。

- 节点返回 bool；报告返回 false 时应提示保存失败，不要假装已保存。
- 报告成功即持久保存并影响解锁，不必等返回房间。失败且没有新目标时只调用 Finish Level And Return，已有的高进度不会回退。
- 音效：进入关卡时房间侧播放「转场 进入关卡 圆圈扩大」（跨地图继续播放），回到卧室时播放「转场 圆圈缩小」；关卡里不需要再播这两个。
- `Finish Level And Return` 使用进入时记录的房间路径，恢复输入并打开房间，房间会播放镜头复位动画。不要另外 Open Level 回房间。
- 可读取的查询节点：`Get Completion`（0–100）、`Is Level Unlocked`、`Has Entered Level`、`Get Catalog`。测试专用 `Set Test Completion` 不要用在正式玩法里。

### 关卡开场画面：可用马赛克效果

进入关卡后最先出现的 UI（开场漫画、标题图、说明页等）可以用房间漫画同款的马赛克效果出现和消失（0.7 秒）：

- 出现：`Create Widget` → `Show Widget With Mosaic(Widget, ZOrder)`，代替 `Add To Viewport`。必须传刚创建、还没显示过的控件。
- 消失：`Hide Widget With Mosaic(Widget, OnHidden, bRemove = true)`，播放结束后移除控件并调用 OnHidden（可在其中开始玩法，或调用 `Finish Level And Return`）。
- 节点在 Room|Mosaic 分类下。多张漫画可依次对每张调用。

如果之后制作进出关卡的转场动画：房间侧播放结束后再调用 Enter Room Level；关卡结束转场播放结束后再调用 Finish Level And Return。

## 需要你决定的事（关卡设计师）

- **关卡里的设置页要不要有「返回主页面」按钮？** 房间的设置页（收集窗口的「设置」标签，制作中）会有这个按钮，用来回到开机标题画面。如果关卡里也要，点击后应先 `Finish Level And Return` 回到房间，再回开机页，请告诉房间负责人。
- 关卡内现有的系统设置（音量等）之后会统一搬到房间的设置页，关卡里不需要再单独做一套。

## 游戏启动流程（与关卡相关的部分）

- 启动游戏直接进入房间地图（Game Default Map 是房间，不是单独的标题关卡），电脑屏幕上显示开机标题画面；选择新游戏 / 继续游戏后进入房间。
- 从关卡返回房间时**不会**再显示开机画面，直接回到房间并播放镜头复位。
- 「新游戏」会清空存档（所有关卡进度）。
- **结局**：只有 DA_RoomLevels 里**所有关卡都达到 100%** 才会触发（从最后一关返回卧室时自动播放）。所以每关的 Objective Count 和 Report Objective 必须准确，少报一个目标结局就不会出现。

## 尚未完成（待办）

| 事项 | 负责 | 说明 |
|---|---|---|
| 设置页内容 | 房间 UI | 把关卡里的系统设置（音量等）搬进收集窗口的「设置」标签（建议容器名 `Overlay_Settings`），之后程序接显示切换 |
| 「返回主页面」按钮 | 房间 UI + 程序 | 设置标签里加 `BTN_BackToTitle`；点击后回到开机标题画面，直接显示完整菜单（不重播开场） |
| 关卡里是否显示「返回主页面」 | **关卡设计师决定** | 见上一节 |
| 开机页「设置」按钮 | 程序 | 打开同一个设置页，只显示设置标签、隐藏收集标签，关闭后回到开机页 |
| 陀螺关收集贴纸 | 美术 | 目前没有贴纸，显示「敬请期待」（控件需命名为 `TXT_ComingSoon`）；贴纸做好后放到 `Sticks/3` 并告诉程序 |
| 正式关卡地图 | 关卡制作人 | 交付后替换 DA_RoomLevels 各关的 Map，保持 Level Id 不变 |
| 回忆转场材质 M_Memory 的 Distortion Power | 特效（elmanamana） | 参数在材质里尚未连接 |
| BGM 进入房间就开始淡入 | 房间蓝图 | 去掉 BP_RoomViewer BeginPlay 里 Fade In 前的 Delay |

## GM 测试命令

运行游戏（PIE）时按 `~` 打开控制台输入；Shipping 包自动去掉。

| 命令 | 效果 |
|---|---|
| `jiyi.GM.ResetProgress` | 清空全部进度（完成度和"已进入"记录） |
| `jiyi.GM.StartFromRing` | 清空后，把套圈的所有前置系列（玩偶）全部关卡设为 100% |
| `jiyi.GM.StartFromMusic` | 清空后，把音乐的所有前置系列（玩偶、套圈）全部关卡设为 100% |
| `jiyi.GM.StartFromTop` | 清空后，把陀螺的所有前置系列（玩偶、套圈、音乐）全部关卡设为 100% |
| `jiyi.GM.StartFrom <EntranceId>` | 通用写法，例如 `jiyi.GM.StartFrom Music` |
| `jiyi.GM.CompleteAll` | 清空后把所有关卡设为 100%；再完成任意一关回到卧室即触发结局 |

前置系列按 DA_RoomLevels 的 Prerequisites 自动推算，新增关卡后无需改命令。执行后重新打开物品的选项面板即可看到新状态。

另有 `room.ItemOutline 0 / 1`：关闭 / 开启入口物品的发光描边（只影响本次运行；默认开启，配置在 Config/DefaultEngine.ini 的 [ConsoleVariables]）。对比性能时可用 `stat unit`。

## 存档和重新测试

- 存档槽：RoomLevelProgress_v1；编辑器路径一般为 `Saved/SaveGames/RoomLevelProgress_v1.sav`。跨关卡和重启都保留。
- 从头测试：`jiyi.GM.ResetProgress`，或开机画面选「新游戏」。
- 直接 PIE 运行锁定的测试关卡时按钮会禁用；完整链路请从房间的入口物品进入。

## 验收顺序

1. 初始玩偶引导关可进，其余关卡显示未解锁。
2. 引导关选择 0%：返回房间，套圈仍锁定。
3. 引导关选择 50%：返回房间，套圈开放；再进引导关 0% 禁用。
4. 引导关选择 100%：再进引导关 0% 和 50% 禁用。
5. 套圈有进度：开放音乐1，音乐2/3 仍为灰色，点击提示「请先完成前置关卡！」。
6. 音乐1有进度：音乐2与陀螺开放，音乐3仍锁定。
7. 音乐2有进度：音乐3开放。
8. 停止 PIE 再播放，进度仍在；从关卡返回时镜头平滑复位、鼠标输入恢复、可以再次长按 E。
9. 正式打包要包含房间和所有目标地图；替换正式地图后也要加入打包地图列表。

## 交付正式关卡时需要提供

地图资产路径、对应 Level Id、每个目标的判定（数量与 Objective Count 一致）、玩法 GameMode / 输入初始化方式，以及依赖的插件 / 资源目录。入口负责人替换 Map 引用；保持 Level Id 不变，测试进度与正式关卡共享同一存档。
