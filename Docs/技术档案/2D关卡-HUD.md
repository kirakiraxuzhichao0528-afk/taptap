# 2D 关卡：HUD（技术档案）

| 项目 | 内容 |
|---|---|
| 状态 | **已完成** |
| 依据 | [系统设计：HUD](../系统设计/2D关卡-HUD.md)；关卡1 UI 稿、UI 零件拆分图（2026-10-12）；决策 U3、U7～U11 |
| 相关代码 | `ClayHUD.*`（重写）、`ClayUILayout.*`（新增）、`ClayPlayerController.*`（菜单按钮、轮盘与预览美术图）、`ClayGameMode.*`（Mission 数据） |
| 相关文件 | `Tools/prepare_ui.py`（新增）、`Tools/import_art.py`（支持字体）、`Content/Art/UILayout.json`（生成）、`Content/Art/ArtManifest.json`、`Content/Art/UI/*.uasset`、`art/UI切图/` |
| 最后更新 | 2026-10-12 |

## 1. 整体结构

```
UI 稿 PSD ──export_psd.py──▶ art/UI导出/（图层 PNG + layout.json）
                                   │
                          prepare_ui.py（去杂点、裁剪、切格子、切轮盘、算位置）
                                   ▼
          art/UI切图/*.png + Content/Art/UILayout.json + ArtManifest.json 的 UI.* 条目
                                   │
                          import_art.py（导入为 UE 贴图 / 字体）
                                   ▼
          /Game/Art/UI/T_UI_*、FF_IPix  ──▶  AClayHUD 按 UILayout.json 的位置绘制
```

**美术更新 UI 稿后**，按顺序运行三个脚本，不需要改代码：

```bash
python Tools/export_psd.py art/2d关卡ui.zip "art/2d操作 (2).zip" -o art/UI导出
python Tools/prepare_ui.py
UnrealEditor-Cmd.exe taptap.uproject -run=pythonscript -script="<项目>/Tools/import_art.py"
```

## 2. 切图脚本 `Tools/prepare_ui.py`

| 处理 | 说明 |
|---|---|
| 去杂点 | 有些图层里混着远处几乎透明的杂点，导致边界框比实际内容大很多（如轮盘图 1187×310，实际内容约 320×300）。脚本去掉透明度 ≤16、面积 <40 像素的连通块，再按内容裁剪，同时记录裁剪偏移，保证位置不变 |
| 身体碎片格位 | 关卡1 稿里 5 个格子是一整条图，格子之间是浅色底衬，没有透明缝；按 5 等分量出格位，并切出第 1 格作为**蓝色格** |
| 轮盘 | 「普通」「选中」两整张图，各按连通块拆成 4 格；用所有格子的像素拟合弧的圆心，按角度排序成 长条 / 方块 / 三角 / ×，记录每格相对圆心的位置 |
| 轮盘选中态的图标 | 选中态的图标单独在「黏土-选中」图层里，脚本把每个图标并进离它最近的那一格 |
| 布局数据 | 写入 `Content/Art/UILayout.json`（画面像素坐标 [左, 上, 右, 下]），**不要手改**，重新运行脚本即可 |
| 资源清单 | 自动替换 `ArtManifest.json` 里所有 `UI.*` 条目，并登记字体 `UI.Font` |

依赖：`pip install pillow numpy scipy`。

## 3. 字体

- `art/IPix中文像素字体.ttf` 导入为 FontFace 资源 `/Game/Art/UI/FF_IPix`（决策 U3）。
- `AClayHUD::BeginPlay` 在运行时拼一个复合字体：主字体 IPix；缺字时回退到引擎自带的 DroidSansFallback。找不到 IPix 资源时，主字体改用 Roboto，并在日志里提示。
- **坑：字体不能用命令行无界面模式导入**。导入时引擎要刷新界面的字体缓存，没有界面会直接崩溃。`import_art.py` 在命令行模式下会自动跳过字体；需要导入字体时，用完整编辑器运行，导入完自动退出：
  ```bash
  UnrealEditor.exe taptap.uproject -ExecutePythonScript="<项目>/Tools/import_art.py UI.Font --quit"
  ```

## 4. HUD 绘制（`AClayHUD`）

仍然用 `AHUD` 的 Canvas 绘制（决策 U7）。所有位置都是 **1920×1080 画面像素**，由 `Ref(px, py)` 先换算成关卡坐标，再通过相机投影得到屏幕坐标，所以窗口缩放和黑边会自动处理。

| 函数 | 作用 |
|---|---|
| `DrawArt(key, 矩形)` | 在画面矩形里画资源清单里的一张图；没有这张图时返回 false，调用方退回灰盒样式 |
| `DrawNoteBook(矩形, 标题)` | NoteBook 窗口，九宫格拉伸（边距在 `UILayout.json` 的 `noteBook.slice`）；标题为空时显示「NoteBook」标题图 |
| `DrawTopBar` | 菜单按钮（悬停高亮）、按键提示、身体碎片（顶部栏底板见下方说明） |
| `DrawMission` | 任务面板、文字、勾选框 |
| `DrawNotice` | 提示消息、放置状态说明（NoteBook 小窗口，宽度跟随文字） |
| `DrawPauseMenu` / `DrawComplete` | 暂停菜单、通关窗口（NoteBook 样式，决策 U10） |

### 4.1 顶部栏底板的层级

UI 稿里顶部栏底板（`上组框`）属于「游戏机边框」图层组，**被边框压着**，两端和上沿藏在黑色边框下面。HUD 的 Canvas 永远画在场景之上，如果由 HUD 画底板，它会盖住边框（试玩反馈）。

所以底板由 `ABackdrop` 作为场景里的平面图绘制，层级是 `ClayLayer::Frame - 1`（边框正下方）；菜单按钮、按键提示、身体碎片在 UI 稿里位于边框之上，仍由 HUD 绘制。没有美术图时，才由 HUD 画灰盒底板。

### 4.2 身体碎片（决策 U8）

- 格子总数 = 本体 5 格 + 临时粘土 1 格（吸收后才有，决策 P21），多出的一格按格间距向右排，右侧的数字框也跟着右移。
- 蓝色格数 = 还能用的粘土总数（本体剩余 + 临时粘土）。
- 每一格先画**浅色底衬**，再画**蓝色格**（还在身上，图自带浅色边，铺满格位）或**深色格**（已分裂出去，往里缩 4 像素，露出底衬的边）。
- 右侧数字 = 「还能用的总数 / 总上限」，用米白色像素字体画在深色数字框上。

### 4.3 Mission 面板（决策 U11）

内容写在关卡布局 JSON 的 `mission` 里，所以每关可以不同：

```json
"mission": {
	"title": "本关：套圈机！:P",
	"items": [
		{ "line1": "将三枚圆环顺利插进", "line2": "棍子里 {count}", "counter": "rings" },
		{ "line1": "收集水宝宝中的道具", "line2": "{count}", "counter": "stars" }
	],
	"footer": "加油口牙 |^o^)/*~"
}
```

- `{count}` 显示时替换成「(已完成/总数)」；`counter` 目前支持 `rings`（圆环）和 `stars`（奖励），对应 `AClayGameMode::GetMissionProgress`。
- 完成的任务：文字变绿，勾选框里画绿色的勾。
- 文字位置取自 UI 稿里对应文字图层的左上角（`UILayout.json` 的 `missionText`），最多两项任务。
- 面板下方用小字显示角色当前的水中状态（灰盒调试信息，UI 稿里没有）。

### 4.4 菜单按钮

HUD 每帧把按钮的屏幕矩形交给控制器（`SetMenuButtonRect`）。左键点到按钮，效果和按 Esc 一样（`ClickedMenuButton()`）；菜单打开时再点一次就关闭。

## 5. 分裂轮盘与放置预览（世界中的美术图）

### 5.1 轮盘（决策 U9）

`AClaySplitWheel` 在 `UILayout.json` 里有轮盘数据、且切图已导入时进入**美术图模式**：

- 每格有「普通」「选中」两张图，按「相对弧圆心的位置 × `wheelScale`」摆放；弧圆心对准角色中心，所以轮盘出现在角色左上方。
- 选中的格子显示选中图，其余显示普通图。
- `wheelScale` 默认 1.0，可以在布局 JSON 的 `tuning` 里调整。
- 没有美术图时，退回第 1 步程序绘制的轮盘。

### 5.2 放置预览

`AClayPreview::ApplyArt()`：

| 状态 | 用的图 |
|---|---|
| 绿色（有效支点） | `UI.Preview.Green.<形状>` |
| 黄色（无效支点，会下落） | `UI.Preview.Yellow.<形状>` + 下落箭头 `UI.Preview.Arrow` |
| 红色（重叠，不能放） | 黄色图染红（美术没有红色图） |

- 方块按 60×60 显示；长条的图是竖着画的，旋转 90° 后拉伸到碰撞体尺寸 180×24；三角的图尖朝上，旋转 180° 与碰撞体（尖朝下）一致。
- 没有切图时，退回程序绘制的虚影加染色。

## 6. 测试结果（2026-10-12，1920×1080）

| 项目 | 结果 |
|---|---|
| 顶部栏、Mission 面板 | 与 UI 稿对照，位置一致（坐标直接取自 UI 稿） |
| 字体 | 全部 HUD 文字为 IPix 像素字体，中文正常 |
| 身体碎片 | 分裂后格子由蓝变深；吸收额外粘土后显示 6 格，数字为「4/6」「3/6」 |
| Mission 进度 | 圆环 (2/3) → (3/3) 后打勾变绿 |
| 轮盘 / 预览 | 美术图显示正确，选中格为绿色；平台上的方块预览为绿色有效支点图 |
| 暂停菜单 / 通关 / 提示消息 | NoteBook 窗口样式 |
| 自动测试 | 三个圆环都套上，通关 |

自动测试点不到「菜单」按钮，**按钮的点击和悬停高亮需要试玩确认**。

## 7. 已知问题

- 提示消息的文字会压到 NoteBook 窗口右侧的像素装饰花纹上（九宫格中间部分被拉伸了），美术如果提供不带花纹的窗口底图会更干净。
- 暂停菜单的「设置」「返回卧室」仍是占位提示。
- Mission 面板最多显示两项任务（UI 稿只有两组文字位置）。
