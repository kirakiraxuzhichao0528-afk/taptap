# RoomHoldReset（UE 5.7）

现有长按开始、Tick 填充、松开清零及 MainHUD 提示展开/收起逻辑保留。
本次增加物品的「台词 → 累积漫画 → 动态选项」流程及漫画导入工具。

## 先重新启动编辑器

新增了 Editor 模块及反射类型，需要在关闭 UE 后安装 Binaries，再打开 jiyi.uproject。
不要在旧插件仍加载时使用 Live Coding 更新这次改动。

## WBP_ItemFocus

无需更换父类。根控件使用 Overlay，以下名称保持一致：

- Panel_Dialogue，其中包含 TXT_Dialogue（TextBlock）。对话逐字打出（每秒 25 字，常量 TypewriterCharsPerSecond）：未打完时点击直接显示整句，整句显示后再点才进入下一句；第一句等界面马赛克入场结束后才开始打字；打字过程中隐藏 IMG_AdvanceHint。
- Panel_Comic，其中包含 Overlay_ComicLayers（Overlay），铺满漫画区域。
- IMG_Bubble1、IMG_Bubble2、IMG_Bubble3，放在漫画图层容器上方。
- Panel_Choices，其中包含 VB_Choices（VerticalBox）。
- IMG_ChoiceBG_Stretch（Overlay 插槽）、IMG_ChoiceBG_Bottom（VerticalBox 插槽）。
- IMG_AdvanceHint，放在根覆层最上方。
- IMG_AdvanceInstruction，可选的操作说明图片，与 IMG_AdvanceHint 同级；仅对话和漫画阶段显示，不拦截点击。淡入约 1.07 秒 → 完全显示停留 2 秒 → 淡出约 1.07 秒，循环播放（淡入淡出速度为最初的 1.5 倍）。
- ChoiceButtonClass：User Widget Class Reference，默认 WBP_ChoiceButton。
- BTN_CloseWindows（可选，Button）：对话、漫画、选项任意阶段点击，效果与选择「返回房间」完全相同（广播 OnOptionSelected(None, true)）。运行时会被移到点击推进层之上，保留原插槽设置。
- IMG_ComicBG（可选）：漫画背景，放在根覆层、IMG_Background 旁边。最后一句对话后点第一下只显示它并隐藏 IMG_Background，之后每点一下出现一层漫画；最后一层漫画出现后再点一下才进入选项，此时漫画页（IMG_ComicBG 与所有图层、气泡动画）保持显示，Panel_Choices 叠在其上；没有漫画直接进入选项时显示 IMG_Background（可选）。Panel_Choices 每次出现都以马赛克入场（运行时包一层 RoomRuntimeChoicesRetainer，保留原插槽设置，动画结束后关闭保留渲染）。回溯漫画同样先出背景。没有该控件时保持旧行为（直接出第一层）。物品台词目前整体跳过（RoomItemDialogue.cpp 的 bSkipItemDialogueLines = true，台词数据仍保留在物品上）：首次交互打开界面后直接播放回忆转场再进入漫画（此时不播放界面自身的马赛克入场，整个 WBP_ItemFocus 在转场中保持透明，房间全白时与漫画背景一起淡入），再次交互直接显示选项。进入漫画时（不含回溯）先播放回忆转场：对话框、Next 箭头、操作提示收起，房间画面用 /Game/Art/Level0/M_Transition/M_Memory（VFX-010，取自分支 TQ/VFX-010小屋进入回忆转场材质）做 1 秒径向模糊并泛白，随后 IMG_ComicBG 从白光中淡入 1.5 秒，期间点击无效；参数常量 Memory*、ComicBGFadeTime 在 RoomItemDialogue.cpp 顶部。材质中 Blur Power = 径向模糊强度，Radius = 整体泛白（0.5 约为全白），Distortion Power 目前在材质里未连接。回溯漫画时 IMG_ComicBG 出现时同样播放马赛克入场（使用其在设计器中设置的贴图，结束后恢复原画刷）。IMG_AdvanceHint（Next 箭头）只在对话阶段显示，漫画阶段隐藏。可选的 IMG_AdvanceHint_2 只在漫画阶段显示（同样上下轻晃），进入选项后隐藏。

漫画每一层出现时播放马赛克入场：方块随机拼出，同时由粗变细（48→22→11→5→2→清晰），0.7 秒。效果在 tools/comic_mosaic_preview.html 里调定，参数是 RoomItemDialogue.cpp 顶部的 Mosaic* 常量。依赖 UI 材质 /Game/UI/Room/Comic/M_ComicMosaic，由 Tools →「生成漫画马赛克材质」生成；材质缺失时退回为直接显示。

每次打开 WBP_ItemFocus，整个界面（背景、边框、文字、按钮、气泡等全部组件）同样以马赛克入场：显示前 C++ 在运行时把根 Overlay 包进一个 Retainer Box（RoomRuntimeEntranceRetainer）并套用 M_ComicMosaic（初始块 24，比漫画层的 48 更细，常量 EntranceBlock），0.7 秒后关闭保留渲染，之后与未包裹时一致。入场与 MainHUD 滑出同时开始。无需修改 WBP；根控件仍须是 Overlay。只对 Show Item Dialogue 新建的控件生效，已经显示过的控件实例不会重播。

WBP_ChoiceButton 中必须包含 BTN_Choice（Button）和 TXT_Label（TextBlock）。
字体、文字颜色、按钮底图在 WBP_ChoiceButton 里设计，运行时会保留这些样式。
建议在该控件内用 SizeBox 固定按钮所需高度，让列表宽度由 VB_Choices 决定。

勾选需要由逻辑控制的控件的 Is Variable。漫画开始前无需放 Image 样例。
VB_Choices 中的预览按钮可以保留；打开界面时会清空预览，再生成实际选项。

阅读阶段，C++ 会添加一层不绘制图像的输入区域，处理鼠标左键和空格。
无需 BTN_Continue；IMG_AdvanceHint 只是上下轻晃的提示图标。
选项阶段该输入区域折叠，按钮可正常点击。空格按住不连翻页，也不自动选择新出现的选项。

## 对话标点字体

`/Game/UI/Room/Fonts/IPix_HeiPunctuation_Font` 是原 IPix 字体的混合版本。
在 WBP_ItemFocus 的 TXT_Dialogue 上仅将字体系列改为它，保留字号、颜色及其他文本设置。
默认字形仍为原 IPix，100 个中英文标点单独使用 SimHei_Punctuation（黑体）字形。
黑体数据嵌入 FontFace 资源，运行时不依赖 Windows 字体路径；没有修改台词内容或原字体资源。
资源生成工具为 RoomComicImport commandlet 的 -BuildPunctuationFont 分支，不执行漫画重导入。

## 导入漫画

UE 顶部 Tools / 工具 →「导入房间漫画 / Import Room Comics」。

读取本项目 Content/UI/Room/Comic/Comic* 下的数字命名 PNG。
顺序为 1 → 1-1 → 1-2 → 2 → 2-1…；4-10 会排在 4-9 后面。
每张 PNG 应从同一完整透明画布导出，图案本身的尺寸/位置可以不同。
同一组画布尺寸不一致时，会报告错误并保留原来的完整序列。

生成位置：

- /Game/UI/Room/Comic/Imported/Comic0/DA_Comic0
- /Game/UI/Room/Comic/Imported/Comic1/DA_Comic1
- /Game/UI/Room/Comic/Imported/Comic2/DA_Comic2

每个数据资源内有 ComicId、已排好顺序的 Layers、BubbleInterval（保留默认 0.25；运行时按其两倍作为出现间隔，即默认 0.5 秒，无需重新导入旧资源）。
重复点击导入会更新相同名字的贴图和数据资源，不改原 PNG。
漫画贴图通过数据资源的硬引用参与打包；运行时不从电脑的 PNG 文件路径读取。

Comic1 特例：源文件夹同时放 `S-01.png`～`S-10.png`（必须完整十帧且与数字图层同画布）。导入器将 `S-01` 放在 `DA_Comic1.Layers` 最前，之后按数字顺序放 `1、1-1、1-2、2、3、3-1、4` 等；旧 `0.png` 不参与此版本。`S-02`～`S-10` 存在 `LevelEntryFrames`。首次完整漫画播放结束后选择已解锁关卡，会跳过这段序列帧，直接进入原马赛克转场；再次打开物品并选择关卡时，才逐帧播放 `S-02`～`S-10`（每帧 0.12 秒），然后进入马赛克转场。返回房间和回溯漫画按钮本身不会触发这段动画。编辑器菜单“导入房间漫画”可重导；命令行 `-run=RoomComicImport -OnlyComic=Comic1` 只更新这一组。

## BP_InteractableItem 的实例数据

以下字段由 C++ 按名字读取，勾选 Instance Editable 后在地图中每个物品实例配置：

- DialogueLines：Text 数组，首次触发的普通台词（已有则保留）。
- ComicSequence：Room Comic Sequence 对象引用，给玩偶选 DA_Comic0，游戏机选 DA_Comic1 等。
- FirstDialogueOptions：Room Item Dialogue Option 数组，首次结束后的选项。
- RepeatDialogueOptions：同类型数组，再次交互的选项；不填时沿用首次选项。
- HasTriggeredBefore：Bool，可保留，默认 false。到达选项阶段才设 true。
- InteractionId：可选 Name，同地图里的每个物品要唯一；不填则使用 Actor 名称。

每条选项有 Label、LevelName、bReturnToRoom、bReplayComic：

- 关卡选项：填 Label 和 LevelName，例如「进入关卡-套圈机-1」，以及真实地图资源路径。
- 返回选项：勾选 bReturnToRoom。
- 回溯选项：勾选 bReplayComic。

再次打开时，若没有配回溯选项且有漫画，会在顶部自动增加「回溯漫画」。
没有返回选项时自动在末尾增加「返回房间」。
不要同时勾选返回与回溯；空关卡名的关卡选项会被忽略并记录警告。

兼容已有 FirstInteractionLayers（Texture2D 数组）及 InteractionSequence 里的 Image。
有 ComicSequence 时优先使用它。新 Overlay 模式不再读取旧 AnchorPercent/Size。
如果仍使用旧图层数组，另设 Name 变量 ComicId=Comic0/Comic1 才会显示泡泡。

## 显示流程

首次打开：显示第一句台词；每次点击/空格下一句；台词结束切换漫画并显示第一层。
漫画每次点击新增一层，之前层保留。最后一层显示完后，再点一次才进入选项。
再次打开：直接选项。选择「回溯漫画」从第一层重播，结束回到原选项。
Comic0、Comic1 进入漫画后，泡泡按 1 → 2 → 3 自动累积出现，全部显示后停留两个间隔，再全部隐藏一个间隔，然后循环。默认出现时间为 0、0.5、1 秒，2 秒全部隐藏，2.5 秒开始下一轮；其他 Comic 不显示泡泡。回溯从第一轮重新播放。
初次完成记录存在 GameInstance 中，跨地图往返后仍记忆；不包含关闭游戏后的存档。

## 在 BP_RoomViewer 接线

1. FocusOnCamera 开始时，将 HoldingItem 保存到 ActiveDialogueItem。
   E Released 会清空 HoldingItem，因此不能等 Timeline Finished 才取它。
2. 镜头 Timeline Finished → Show Item Dialogue：
   PlayerController=Get Player Controller，WidgetClass=WBP_ItemFocus，Item=ActiveDialogueItem。
3. 输出保存为 FocusUI，再 Get Item Dialogue(FocusUI)。
4. 对返回的 RoomItemDialogue 对象 Bind Event to OnOptionSelected。
   事件参数是 LevelName 和 bReturnToRoom。
5. bReturnToRoom 为 false：LevelName → Open Level by Name。
6. bReturnToRoom 为 true：调用新增的 Return to Room（潜在节点，放在事件图表）。
   Focus UI=FocusUI；Camera=Camera 组件；Saved Rotation=StartRotation；
   Saved FOV=聚焦前保存的 StartFOV；Duration=0.8。
   StartRotation/StartFOV 必须在 FocusOnCamera 开始时、播放镜头 Timeline 之前保存；
   不要接聚焦后的当前值，也不要接物品的 TargetRotation/TargetFOV。
7. Return to Room 的 Completed 执行引脚接：
   Reset Hold On Release（IsHoldingInteract/HoldElapsed 接对应变量引用，HoldingItem 接 ActiveDialogueItem）
   → 将其空返回值存入 HoldingItem → 清空 CurrentInteractable、ActiveDialogueItem、FocusUI
   → Set IsFocusing=false。房间原有 Tick 会重新判断是否应该显示交互提示。

Return to Room 会立即隐藏 FocusUI，保持 UI 输入模式，平滑恢复 Camera 的相对旋转和 FOV，
最后自动 Close Item Dialogue、移除面板并恢复房间输入，再触发 Completed。
整个恢复过程让 IsFocusing 保持 true，避免房间交互提前启动。
不要同时反向播放 TL_FocusCamera：其 Finished 仍连着 Show Item Dialogue，会再次打开界面。
不需要另外接 Close Item Dialogue 或 Set Input Mode。当前聚焦只改变旋转和 FOV，所以返回不移动相机位置。
若 OnOptionSelected 未绑定，关卡/返回选择会记录错误并保留界面。
点击回溯不需要外部事件；由 C++ 内部处理。

Close Item Dialogue 会移除界面，恢复 GameOnly 输入及打开界面前的鼠标可见状态。
如果关卡和窗口尺寸比例改变，建议让整套漫画 UI 统一保持设计画布比例；所有图层会填满 Overlay_ComicLayers。

## 选项背景间距

- 2 个：保留设计器初始间距。
- 3 个：Stretch.Top=50，Bottom 恢复初始间距；Stretch 改为垂直填充，并在排版完成后自动设置下边距，使其下边缘正好贴到 IMG_ChoiceBG_Bottom 的上边界。
- 4 个：Stretch.Top=90，Bottom.Top=70。
- 5 个：Stretch.Top=90，Bottom.Top=90；其余保持 4 个按钮时的设置。
- 大于 5 个：暂保留原来的延伸计算（Stretch.Top=90+40×(数量−4)，Bottom.Top=70+40×(数量−4)），尚未确认美术参数。

每次更新先恢复初始间距，避免 4 → 2 时残留旧值；只改变顶部，保留其余方向。
不改变 VB_Choices 的位置和尺寸。

## 验证

编译与自动化测试在独立 DialogueValidation 工程内完成。
测试覆盖排序、首次/再次/回溯阶段、空格重复输入、图层累积、泡泡循环、提示淡入停留淡出、2/3/4 按钮背景间距，以及镜头返回插值、结束清理和重复调用。
实际 WBP 排版、字体、鼠标点击与镜头连接仍需在 jiyi 编辑器 PIE 中最终验证。

## 六关测试、持久进度和跨地图返回（2026-10-15）

详细接线和关卡开发接口见工程根目录 `README_关卡对接.md`。新增 `RoomLevelProgress` GameInstance 子系统、`DA_RoomLevels` 配置目录、六张 `/Game/RoomTests/LV_Test_*` 地图和共用的原生测试UI。

入口物品新增 Name 变量 `EntranceId` 后，动态选项从目录读取；音乐入口3关全部显示，锁定项禁用。`Enter Room Level` 替代关卡分支直接 Open Level，`Restore Room After Level` 接房间摄像机初始化之后，复用原 `Return to Room` 0.8秒复位动作。

测试进度只增不减；同进度提交可退出；0/50/100按钮只禁用低于已有进度的选项。实际玩法通过 `Report Objective` 分别报告目标0、1，通过 `Finish Level And Return` 结束。进度保存失败会阻止离开测试关卡。进度与解锁持久保存，漫画阅读历史仍沿用会话级历史。

测试UI进入时以马赛克出现，提交后马赛克消失再返回房间（URoomMosaicTransition）。正式关卡的开场画面可用蓝图节点 `Show Widget With Mosaic` / `Hide Widget With Mosaic`（RoomMosaicTransition.h，分类 Room|Mosaic）获得同样效果。

从漫画选择关卡时，最后一帧漫画会保留到新关卡的黑色马赛克遮罩建立后才关闭，避免加载前短暂露出 3D 房间。若关卡目标无效或尚未解锁，则恢复漫画选项供重新选择。

开发者可用命令行 `-run=RoomComicImport -BuildTestLevels` 生成缺失的测试资源；不会覆盖已有目录资产和地图。自动化测试 `RoomInteraction.Progress.UnlockSaveAndNoRegression` 使用独立临时存档槽，不修改玩家存档。


## 房间界面与开场（程序内部说明，从 README_关卡对接.md 移来）

### 入口物品发光

**入口物品发光**：入口已开放、且其中有"已解锁但从未进入"（NEW！）的关卡时，该物品显示暖白色呼吸发光描边；这些关卡都进入过后停止。没有 EntranceId 的物品不发光；物品对话打开期间隐藏。由插件的 `URoomItemGlowSubsystem` 自动处理（切换物品自身、其 **ItemActor** 变量指向的场景模型以及挂在物品下的子 Actor 的 Render CustomDepth；所以每个入口物品的 ItemActor 必须指向它的可见模型，并在运行时生成一个无边界后期处理体积挂上材质），场景里无需摆放任何东西。材质 `/Game/Materials/M_ItemOutline` 由 Tools →「生成物品描边材质」生成，重复执行会按代码重建；可调参数：OutlineWidth（像素，默认3）、SoftEdge（0 硬边 / 1 向外渐隐的软边，默认0；用软边时建议宽度调到6）、BreathPeriod（秒，默认1.6）、MinGlow（呼吸最暗亮度，默认0.1）、GlowIntensity（默认1.5）、GlowColor（默认暖白 #F7F2E9；**A 通道是透明度**，默认1，越小越虚）。描边会透过遮挡物显示。在材质里手动改的参数会在重新生成时被覆盖，定稿后同步进 `RoomItemOutline.cpp`。

### 房间主界面 WBP_MainHUD

`BP_RoomViewer` BeginPlay 中 Set Input Mode Game And UI 之后接 **Show Main HUD**（Player Controller、HUD Class = WBP_MainHUD），之后才是 BGM 的 Delay / Fade In。不要在 WBP_MainHUD 里再接 Initialize Main HUD Tips，也不要在别处再 Create Widget 它。

| 引脚 | 默认 | 说明 |
|---|---|---|
| Settings Panel Class | 空 | 设置页 WBP；空时按钮/ESC 只触发 OnSettingsToggled 并打印警告 |
| Collection Panel Class | 空 | 收集页 WBP；空时按钮/C 只触发 OnCollectionToggled 并打印警告 |
| Screen Fade Duration | 3 | 进入房间时画面从黑淡入的秒数，0 关闭 |
| Tips Delay | 1.5 | 本次游戏**第一次**进入房间时 HUD 入场的等待秒数；之后（从关卡返回等）HUD 立即滑入。入场方式：左上角按钮从屏幕顶部外落下，同时 Tips 从左侧屏幕外滑入 |

WBP_MainHUD 中由 C++ 按名字查找的控件：HorizontalBox_Tips、Button_TipsShow、Button_TipsHide（必需），Button_Settings、Button_Collection（可选）。改名会失效。

行为：

- Tips 收起：Tips 快速滑出屏幕左侧，完全出屏后展开按钮滑入；展开反之。没有淡入淡出。时长在 `MainHUDTips.cpp` 顶部常量。
- ESC 打开/关闭设置页，C 打开/关闭收集页，两页互斥；页面打开时 ESC 先关闭页面。
- MainHUD 与 WBP_ItemFocus 不同时显示：物品对话打开时，Tips（或展开按钮）向左、设置与收集按钮向上快速滑出屏幕（0.08 秒），期间不响应按钮和热键；对话结束直接回房间时按入场方式滑回，保留展开/收起状态，并恢复自由探索输入。从关卡返回时房间重新加载，MainHUD 按进入房间的方式出现。全程不使用淡入淡出。

#### 收集页 WBP_Collection 的马赛克出现与消失

打开收集页时整体马赛克入场（随机方块拼出 + 由粗变细，0.7 秒），关闭时（BTN_CloseWindow 或 ESC）倒放消失后再移除；在收集 / 设置标签之间切换不播放动画；关闭过程中再次打开会从当前进度反向回来。由通用组件 `URoomMosaicTransition`（插件 RoomMosaicTransition.h）实现：控件首次显示前调用 `URoomMosaicTransition::Ensure(Widget)`，之后 `PlayIn()` / `PlayOut(回调)`。其他界面（如独立的设置页）可直接复用。WBP_Collection 无需修改。

#### 收集页内容（URoomCollectionPage）

WBP_Collection、WBP_MainHUD、WBP_ItemFocus 运行时都整体放在固定的 1920×1080 设计画布上（ScaleBox 按比例适配窗口，非 16:9 时留边），所以窗口比例不同也不会错位；请按 1920×1080 设计。素材目录 `/Game/UI/Room/UIAssets/Colletcion/`，所有贴纸和星星都是 1920×1080 完整画布，`Overlay_Stickers`、`Overlay_Stars` 必须铺满整个窗口。

| 分类按钮 | Entrance Id | 贴纸 | 右侧图片 |
|---|---|---|---|
| BTN_CategoryDoll | Doll | Sticks/0 + 遮盖 0-1、0-2 | Tab_Doll |
| BTN_CategoryRing | Ring | Sticks/1 + 遮盖 1-1～1-4 | Tab_Ring |
| BTN_CategoryMusic | Music | Sticks/2 + 遮盖 2-1～2-6 | Tab_Music |
| BTN_CategoryTop | Top | 暂无（显示 TXT_ComingSoon「敬请期待」） | Tab_Top |

- 贴纸遮盖状态按整个分类（该入口下所有关卡）统计：已完成目标数 ÷ 总目标数。
- 遮盖只有三种状态：无进度 → 全部遮盖；有进度但未 100% → 按编号去掉前一半（单数四舍五入）；100% → 全部去掉。右侧收集度显示实际百分比。
- 右侧：图片 Tab_<分类>；`TXT_SelectedName` 显示入口名（Entrances 表的 Display Name）；`VB_LevelProgress` 按该分类的关卡逐行生成 `WBP_CollectLevel`：`TXT_LevelName` = 关卡 Label，`TXT_UnlockValue` = 已解锁 / 未解锁，`TXT_ProgressValue` = 该关实际完成度（如 50%）。设计器里放的预览行会被清空；行模板取第一个预览行的类，没有预览行时用 /Game/UI/Room/WBP_CollectLevel。
- 分类按钮内的图片在 <分类>_Selected / <分类>_UnSelected 之间切换，同时只选中一个。
- 首次打开选中玩偶；本次游戏内记住上次选的分类。每次打开窗口都重新读取进度。
- 星星：Stars/1～7 运行时铺满 Overlay_Stars，各自以不同周期缓慢明暗闪烁。
- 新增分类或贴纸：改 `RoomCollectionPage.cpp` 顶部的 Categories 表；遮盖按 `<n>-1、<n>-2…` 自动读取，个数不限。

#### 新游戏开场（URoomIntroOverlay，RoomIntro.h）

由 Show Main HUD 自动触发，蓝图无需连线。仅在**全新存档**（没有任何关卡进度，且未播过开场）时播放；读档、从关卡返回都会跳过。播完写入存档标记 bRoomIntroPlayed。`jiyi.GM.ResetProgress` 会清空存档，下次进入房间重新播放。

流程：第一帧切到场景中带 `RoomIntro` 标签（加在相机 Actor 或其组件上均可）的相机（CAM_RoomIntro）→ 黑屏淡入（Screen Fade Duration）→ 屏幕区域马赛克出现占位图 → 停留 → 马赛克消失 → 左下角出现「点击任意处或按空格继续」（UIAssets/anywhere，缓慢淡入淡出）→ 点击或空格后镜头缓入缓出过渡到 BP_RoomViewer 的相机（位置、旋转、FOV 一起）→ 到位后等待 → MainHUD 按原规则入场，同时恢复房间操作。

- 屏幕区域按 1920×1080 页面：左 580、上 216、宽 783、高 643；占位图 `/Game/UI/Room/UIAssets/seat` 按自身比例适配，不拉伸。
- 开场期间：BP_RoomViewer 的 IsFocusing 设为 true 并禁用其输入；物品 E 提示隐藏；ESC / C 无效。
- 可调常量在 `RoomIntro.cpp` 顶部：ScreenHold（占位停留，4 秒）、CameraMoveTime（镜头移动，2.5 秒）、HUDDelay（到位后等待，2 秒）、ScreenPosition / ScreenSize、HintPosition。
- 场景里找不到带 RoomIntro 标签的相机时跳过开场，并在 Output Log 警告。
- BGM 的淡入由 BP_RoomViewer 控制，与开场无关；需要从进入房间就开始淡入，请去掉 BeginPlay 中 Fade In 前的 Delay。

### 标题画面 WBP_TitleScreen（URoomTitleScreen，RoomTitleScreen.h）

标题画面显示在房间里电脑屏幕的位置上（1920×1080 页面中 左 580、上 216、宽 783、高 643），不是单独的关卡。`WBP_TitleScreen`（`/Game/UI/Title/`，设计尺寸 783×643）由开场流程 `URoomIntroOverlay`（RoomIntro.cpp）自动加载，无需蓝图接线，Game Default Map 仍是房间地图。

何时出现：每次启动游戏第一次进入房间时（PIE 每次运行都会出现）；从关卡返回房间时不出现。缺少 WBP_TitleScreen 时退回旧的占位图开场（只在全新存档时播放）。

流程：镜头在 CAM_RoomIntro，房间从黑屏淡入时电脑屏幕保持黑色 → 制作者 LOGO（WBP_TitleScreen 里的 `LOGO1`、`LOGO2`）淡入 0.8 秒 → 停 1.8 秒 → 淡出 0.8 秒 → 黑屏 2 秒（BootDelay）→ **CRT 开机**：开机页占位图 `/Game/UI/Room/UIAssets/MainMenu/开机页占位图`（后期换视频；按原比例放在屏幕里）以亮线展开出现（0.15 + 0.2 秒）→ 停 2 秒（BootHold，换视频时改为视频时长）→ **CRT 关机**（压成亮线再缩没）→ 黑 0.5 秒 → 菜单入场：`Img_SubtitleBG` 出现 → `Txt_Yesterday` 逐字打出（每字 0.11 秒），光标「|」跟在最新字母后 → 光标闪烁 0.6 秒 → `Img_Once` 马赛克出现 → `Txt_More` 逐字打出 → 停 2 秒 → 其余全部内容马赛克出现（运行时把 Ovl_Root 下除标语、LOGO 以外的控件装进一个整体）。整个开场不能跳过：菜单完全出现之前，鼠标点击、悬停和按键全部无效。缺少占位图时 LOGO 后直接进入菜单入场。
- 新游戏：清空存档 → **CRT 关机**（不播马赛克；屏幕光晕同时熄灭）→ 黑屏 0.4 秒淡去 → 镜头缓动到房间 → MainHUD 入场。
- 继续游戏：不清存档，其余同上。还没开始过游戏（没看过开场、没有任何进度）时按钮仍显示，但文字变暗，不能选中也不能点击。
- 设置：触发 OnSettings 事件（设置页暂未制作）。退出游戏：CRT 关机后退出。
- 菜单：鼠标悬停或 W/S、↑/↓ 切换，点击或 Enter/空格 确认。选中项显示 WBP_Button 里的 `Img_Selected`，文字用设计器颜色（深色）；未选中隐藏 Img_Selected，文字米白。按钮文字由代码设为「新游戏 / 继续游戏 / 设置 / 退出游戏」。

动效（控件名写在 RoomTitleScreen.cpp 顶部，缺失的跳过）：
- `Img_TV1Flicker/2/3`：三个窗口本身不动，只有这层图片偶尔闪烁一下（每 4~9 秒随机一次，约 0.2 秒，老电视感）。
- `Img_Platform1/2/3`：左右来回移动；`Img_Character` 跟着 Platform1，`Img_PlatformStar` 跟着 Platform3。
- `Ovl_BGStars`：为空时自动放入收集页的 7 张星星图层（/Game/UI/Room/UIAssets/Colletcion/Stars/1~7，其中 Stars/6 会压在「退出游戏」上，已排除，常量 SkippedStarTextures；1920×1080 画布，等比缩放铺满屏幕、两侧裁掉，不拉伸）；设计器里自己放了子控件则用自己的。这些星星和 `Img_PlatformStar` 一起无限缓慢闪烁（每颗周期 2.6~4.7 秒，常量 StarPeriod / StarPeriodStep）。
- `Img_TitleYi`：霓虹灯，每 4 秒快速闪 3 下。
- `Grid_Flicker` 的每个格子：各自随机熄灭一瞬。
参数（幅度、周期、开场各段时长）都是 RoomTitleScreen.cpp 顶部的常量。

屏幕玻璃效果：标题画面上叠一层 UI 材质 `/Game/UI/Title/M_ScreenGlass`（命令行 `-run=RoomComicImport -BuildScreenGlass` 生成），让它像亮着的 CRT 屏幕而不是贴上去的图：圆角暗角 + 边缘内阴影、淡扫描线、左上角玻璃反光、屏幕光向外溢到显示器边框上（暖色光晕，范围为屏幕四周 80 像素）。屏幕全黑阶段不发光，其余内容出现时 0.7 秒亮起。强度在材质实例参数里调：EdgeStrength/EdgeWidth（边缘阴影）、VignetteStrength/VignettePower（暗角）、ScanStrength/ScanPeriod（扫描线）、ReflectStrength（反光）、GlowStrength/GlowRadius/GlowColor（光晕）、Radius（圆角）。改默认值请改 RoomScreenGlass.cpp 后重新生成。

### 待办：设置页（与收集页合并）

设置页不单独做 WBP，而是放进收集窗口 `WBP_Collection` 的「设置」标签里：窗口顶部已有 `BTN_TabCollection` / `BTN_TabSettings` 两个标签，切换逻辑在 `UMainHUDTipsController::SelectCollectionTab`（MainHUDTips.cpp，0 = 都不选，1 = 收集，2 = 设置）。目前设置标签只显示 `IMG_TabSettingsBG`，内容为空。因此 Show Main HUD 的 Settings Panel Class 引脚保持为空即可，ESC 和 HUD 的设置按钮之后都改为打开收集窗口并切到设置标签。

需要完成的三件事：

1. **设置内容**：把关卡内现有的系统设置（音量等）搬进设置标签。建议在 WBP_Collection 里把设置内容放进一个容器 `Overlay_Settings`，程序在切到设置标签时显示它、切走时隐藏（需在 SelectCollectionTab 中加上这个名字）。
2. **「返回主页面」按钮**：在设置标签里加按钮 `BTN_BackToTitle`。点击后：收集窗口马赛克关闭 → MainHUD 滑出 → 镜头从房间缓动回 CAM_RoomIntro → 电脑屏幕上重新显示开机页（WBP_TitleScreen），房间操作锁定，与启动游戏时一致。进度是自动存档的，不需要另外保存。需要程序支持：开场流程 URoomIntroOverlay 增加「从房间返回标题」的入口（镜头反向移动 + 重新显示开机页）。
   - **交给关卡设计师决定**：在关卡里打开设置时是否也显示这个按钮。如果显示，应先结束关卡回到房间（Finish Level And Return），再回到开机页。
   - 已确定：返回开机页时**不重播**开场动画（打字、ONCE 等），直接显示完整画面。
3. **开机页的「设置」按钮接上设置页**：目前开机页的设置按钮只触发 `OnSettings` 事件。需要改为打开同一个收集窗口并直接切到设置标签，关闭后回到开机页继续选择。已确定：从开机页打开时**隐藏收集标签**（BTN_TabCollection），只显示设置标签。

## 房间侧关卡接线（已完成，迁移或排查时参考；从 README_关卡对接.md 移来）

- `BP_InteractableItem` 有实例可编辑的 Name 变量 `EntranceId`（Doll / Ring / Music / Top）；设置后选择按钮自动从 DA_RoomLevels 生成，未设置的旧物品仍用 FirstDialogueOptions/RepeatDialogueOptions。入口开放判断：CanInteract 里把原 Result 与 **Is Item Entrance Open**（Item 接 Self）做 AND；C++ 在长按开始和打开对话时另有兜底。
- `BP_RoomViewer` 的 `OnItemOptionSelected → Branch(Return to Room)`：True 分支保持原 Return to Room；False 分支用 **Enter Room Level**（Target = Room Level Progress 子系统，Level Name = 事件的 Level Name，Focus UI = 已保存的 FocusUI，Camera = Camera 组件，Saved Rotation = StartRotation，Saved FOV = StartFOV）。返回 false 表示没跳转（未解锁、地图未配置、镜头输入无效），选择面板会恢复可点击。不要在它后面再 Open Level。
- `BP_RoomViewer` BeginPlay 初始化摄像机之后调用 **Restore Room After Level**（Camera 接自己的 Camera 组件）：从关卡返回时恢复离开前的聚焦角度/FOV，再播放原 Return to Room 的 0.8 秒复位；期间 IsFocusing = true，结束后恢复自由探索输入。第一次正常进入房间时它什么也不做。原因：Open Level 会销毁旧房间和 Camera，这里保存数值、在新房间实例上复用动画。
- 未解锁关卡按钮灰色但可点，点击在 WBP_ItemFocus 显示「请先完成前置关卡！」3 秒（`Panel_LockedHint` 或 `TXT_LockedHint`）；打开面板时该入口没有任何已解锁关卡则显示 5 秒。时长在 RoomItemDialogue.cpp 顶部。
- 首次对话和漫画每个存档只自动播一次：看完后写入存档 SeenInteractions（键为 地图:物品），重启游戏也不会重播；该入口下已有进入过或有进度的关卡（包括 GM 命令设置的）也视为看过。之后再次交互直接显示选项，保留「回溯漫画」。新游戏清空存档后重新播放。


## 电脑与结局（URoomEndingOverlay / URoomEndingWindow，RoomEnding.h）

- 电脑：BP_InteractableItem_Computer 的 EntranceId 填 `Ending`，随时可交互，不发光描边。（所有物品的提示卡 WBP_InteractPrompt 的 TXT_Action 由程序换成该物品的 Interaction Text，蓝图本身没有同步。）房间可自由操作时（视角未聚焦），URoomItemGlowSubsystem 在每帧 actor tick 之后强制显示它的 InteractionPrompt（BP_RoomViewer 每帧会隐藏未对准的提示）；它的 Min/Max Pitch、Yaw、Max Interact FOV 全为 0 时自动放开到任意视角，因此任何时候都能长按 E 进入菜单（对准其它旧物时按点积选更接近画面中心的那个）。长按 E 完成时由 Tick Hold Interaction 直接接管（不走 BP_RoomViewer 的 TL_FocusCamera，物品的 Focus/Pitch/Yaw 参数不使用），镜头移到 CAM_RoomIntro、CRT 开机，屏幕上直接显示完整的开机菜单（不播开场）：新游戏（清存档后回房间）/ 继续游戏（回房间）/ 设置（暂无）/ 退出游戏；看过结局后多一个 `Btn_Ending`「进入结局」（需在 WBP_TitleScreen 的 VB_Menu 里加一个 WBP_Button，命名 Btn_Ending；平时隐藏），点击直接切到 WBP_Ending（内容立即完整出现）。离开时镜头直接回到房间相机。
- 结局：所有关卡 100% 且未播过 → 从关卡回卧室、镜头复位后自动开始：镜头移到电脑 → CRT 开机 → WBP_Ending（窗口框马赛克 → 两行打字 → 按钮）。窗口第一次出现时写入 bEndingPlayed。
- WBP_Ending 按钮：再待一会儿 → CRT 关机、镜头回房间；回到现在 → CRT 慢速关机 → 镜头回房间默认视角（有 `RoomEnding` 标签相机时用它）→ WBP_Credits（标题同开机菜单入场 → 文字逐字打出（左侧文字从上到下逐条；制作人员先左列、后右列，每列所有行同时打），→→→ 依次点亮循环 → 按钮出现）→ 点击退出游戏。
- 时长常量在 RoomEnding.cpp / RoomTitleScreen.cpp 顶部。测试：`jiyi.GM.CompleteAll` 后完成任意关卡，或 `jiyi.GM.PlayEnding`。

## 开机动画序列帧

开机画面播放 `/Game/UI/Room/UIAssets/MainMenu/Boot/Boot_00…Boot_15`（16 帧，均匀分布在 BootHold = 2 秒内，CRT 开机时显示第一帧，关机时停在最后一帧）。更换素材：把 PNG 放进一个文件夹（按文件名排序），关闭编辑器后运行 `-run=RoomComicImport -ImportBootFrames=<文件夹>`，会覆盖导入并设好 Nearest / NoMipmaps / UI 组；帧数可变。没有序列帧时回退到单张占位图。

## 音效（URoomSoundSubsystem，RoomSound.h）

资源在 `/Game/Audio/Room/`（关闭编辑器后 `-run=RoomComicImport -ImportRoomSounds=<文件夹>` 导入，文件名即资源名，AMB_ 开头的自动循环）。对应关系和音量在 RoomSound.cpp 顶部（总音量 MasterVolume = 0.7）：
- AMB_Room 小屋环境音：进入房间（Show Main HUD）开始循环，音量 0.35。
- SFX_Boot 片头（XP 开机）：开机序列帧开始时。SFX_MenuZoom 主界面缩放转场：镜头在电脑与房间之间移动时（开机菜单进房间、电脑菜单进出、结局进出）。
- SFX_InteractTransition 交互转场：进入漫画前的白色回忆转场开始时（没有漫画、不播白色转场时不响）。SFX_DialogueOpen 对话框出现：物品对话、结局窗口出现。
- SFX_Discover 发现可交互物品：对准一个新物品（电脑除外），音量 0.5。SFX_CameraMove 在按住左键且视角实际移动时持续播放，SFX_CameraZoom 在滚轮引起 FOV 变化时持续播放；两者相对音量均为 0.9。每次操作至少播放 0.9 秒；持续操作时，在最后一次镜头变化约 0.5 秒后截断。音频比操作短时会循环接续。SFX_CameraEdge 在拖到极限仍推不动时保持一次性播放。
- UI_Hover / UI_Click / UI_Confirm：按钮悬停（及开机菜单键盘切换）/ 普通按钮 / 确认类按钮（菜单选项、关卡选项、结局按钮、名单退出）。UI_PauseOpen / UI_PauseClose：收集窗口开关。UI_CircleExpand / UI_CircleShrink：进入关卡 / 回到卧室。UI_TaskDone：测试关卡提交完成度。

## 画面比例锁（URoomAspectLockSubsystem，RoomAspectLock.h）

游戏运行时把当前视角相机锁定为 16:9（1920×1080），窗口比例不同时显示黑边，与固定 1920×1080 画布上的 UI 对齐；已自行锁定比例的相机（2D 关卡）不改动。
