# 团队协作说明

「聚光灯」UE 5.7 项目的协作约定。第一次参与请从头读一遍，之后遇到问题查「常见问题」。

仓库地址：https://github.com/kirakiraxuzhichao0528-afk/taptap

---

## 1. 环境准备（只需一次）

| 需要安装 | 谁需要 | 说明 |
|---|---|---|
| [Git](https://git-scm.com/) | 所有人 | 安装时一路默认即可 |
| Git LFS | 所有人 | Git for Windows 已自带，装完后执行一次 `git lfs install` |
| Unreal Engine **5.7** | 所有人 | 版本必须一致，否则打不开 |
| Visual Studio 2022 | 只有写 C++ 的人 | 打开仓库里的 `.vsconfig` 可自动勾选需要的组件 |

> ⚠️ 一定要先执行 `git lfs install` 再克隆。否则拿到的 `.dll`、`.uasset` 只是几百字节的占位文件，项目会打不开。

## 2. 获取项目

```bash
git lfs install
git clone https://github.com/kirakiraxuzhichao0528-afk/taptap.git
```

克隆完成后双击 `taptap.uproject` 打开。

- 仓库里已经提交了编译好的编辑器 dll（`Binaries/Win64`），**没装 Visual Studio 也能直接打开**。
- 如果打开时提示「模块缺失或版本不同，是否重新编译」：
  - 写 C++ 的人：点「是」。
  - 其他人：说明 dll 不是最新的，在群里提醒写代码的同学提交最新的 dll，然后重新 `git pull`。

## 3. 日常流程

```bash
# 1. 开工前：先关掉 UE 编辑器，再拉取最新内容
git pull

# 2. 打开 UE 干活……

# 3. 收工：查看改了什么 → 添加 → 提交 → 推送
git status
git add .
git commit -m "关卡1：调整水泵B位置"
git push
```

**几条规矩：**

1. **拉取前先关闭 UE 编辑器。** 编辑器开着会占用 dll 和资源文件，拉取时可能失败或文件错乱。
2. **勤提交、勤推送。** 一个小功能做完就提交，别攒好几天一起推。
3. **推送前先 `git pull`。** 别人已经推过新内容时，直接推送会被拒绝。
4. 不确定的时候先 `git status` 看一眼，别盲目执行命令。

## 4. 分支与审核

- 较大的改动（新机制、改 C++ 代码、重做关卡）请在**自己的分支**上做：

  ```bash
  git switch -c 你的名字/做的事        # 例如 kira/level2-seesaw
  # ……提交……
  git push -u origin 你的名字/做的事
  ```

  推送后在 GitHub 页面点 **Compare & pull request** 发起合并请求（PR），由仓库负责人审核后合并进 `main`。
- 小的数值调整、修错字可以直接提交到 `main`。
- 合并完成后切回 `main` 并更新：`git switch main && git pull`。

## 5. 二进制资源要先加锁（重要）

`.uasset` 和 `.umap`（蓝图、材质、贴图、地图等）是二进制文件，**两个人同时改同一个文件时无法合并，一定会丢掉其中一个人的修改**。所以：

```bash
# 改之前先锁住（别人就推送不了这个文件）
git lfs lock Content/Maps/L_Room.umap

# 看现在谁锁了哪些文件
git lfs locks

# 改完、提交并推送之后解锁
git lfs unlock Content/Maps/L_Room.umap
```

- 想改的文件已经被别人锁了，就先去问对方，**不要强行解锁**。
- 下班前记得解锁自己锁过的文件。

## 6. 写 C++ 的同学额外注意

改完 C++ 并编译后，**必须把新的 dll 一起提交**，不然没装 VS 的队友用的还是旧版本：

1. 关掉 UE 编辑器。
2. 在 VS 里用 `Development Editor | Win64` 编译（或运行引擎的 `Build.bat`）。
3. 提交以下文件：
   - `Binaries/Win64/UnrealEditor-taptap.dll`
   - `Binaries/Win64/UnrealEditor.modules`
   - `Binaries/Win64/taptapEditor.target`

`.pdb` 调试符号太大，已在 `.gitignore` 里排除，不用管。

## 7. 2D 关卡灰盒速查

**整个游戏循环（10-17 起）**：启动游戏直接进 3D 房间（开机标题页 → 房间 → 点物品选关 → 关卡 → 回房间），房间是组员做的插件 `Plugins/RoomHoldReset`（说明在插件的 `README.md`）。关卡和房间的对接见 Docs/技术档案/游戏循环-3D房间对接.md。下面的 `-GreyboxLevel=N` 照旧是**直接进某一关**（不经过房间，「返回」回到关卡开头）；想测「打通 → 回房间」：`UnrealEditor.exe taptap.uproject /Game/Levels/LV_Ring02 -game -GreyboxShot=1 -GreyboxTest -RoomReturnTest`。

| 内容 | 位置 / 操作 |
|---|---|
| 灰盒代码 | `Source/taptap/Greybox/` |
| 关卡1 布局与调参 | `Content/Greybox/Level1_Layout.json`（文本文件，可以正常合并） |
| 引导关布局与调参 | `Content/Greybox/Level0_Layout.json`；启动参数加 `-GreyboxLevel=0` 进入引导关（床铺），旁白、教学步骤的文字也在这个文件里 |
| 关卡2 布局与调参 | `Content/Greybox/Level2_Layout.json`；启动参数加 `-GreyboxLevel=2` 进入关卡2 |
| 音乐关02 / 03 布局与调参 | `Content/Greybox/Level4_Layout.json`、`Level5_Layout.json`，由 `Tools/prepare_music_layout.py` 生成（物件放大 1.3 倍、空隙不变，决策 T26；改布局请改脚本再重新生成）；启动参数加 `-GreyboxLevel=4` / `5`（掉到地面回起点；机关代码在 `Source/taptap/Greybox/MusicActors.*`） |
| 套圈关02 布局与调参 | `Content/Greybox/Level6_Layout.json`（初稿由 `Tools/prepare_ring02_layout.py` 按草图生成，重新生成会覆盖手改）；启动参数加 `-GreyboxLevel=6`，或在关卡1 按 **F2**（机关代码在 `Source/taptap/Greybox/Level6Actors.*`）；自动测试加 `-GreyboxShot=1 -GreyboxTest` |
| 套圈关03 布局与调参 | `Content/Greybox/Level7_Layout.json`（初稿由 `Tools/prepare_ring03_layout.py` 按草图生成，玻璃管的管壁也是它算的）；启动参数加 `-GreyboxLevel=7`（机关代码在 `Source/taptap/Greybox/Level7Actors.*`）；加 `-GreyboxShot=1` 按关卡走一圈截图，再加 `-GreyboxTest` 是真走通关的自动测试 |
| 套圈关03 玻璃管弯头 | 原图 `art/套圈关03切图/TubeCorner.png` 改了以后跑 `py -3 -I Tools/prepare_tube_corners.py` 重新生成阴影翻转的三张（`art/套圈关03切图/生成/`），再用 `Tools/import_art.py R3.TubeCornerRevHV R3.TubeCornerRevV R3.TubeCornerRevH` 导入（决策 T23） |
| 陀螺关布局与调参 | `Content/Greybox/Level3_Layout.json`（圆形陀螺盘，物件用极坐标 `at`）；启动参数加 `-GreyboxLevel=3` 进入陀螺关，或在音乐关03 按 **F2**（代码在 `Source/taptap/Top/`）；物理实验加 `-GreyboxShot=1 -GreyboxTest -TopPhysics`（坡度 / 倾斜 / 对撞 / 擦边，G-8 起还有冰面、山包、漩涡、齿条、搅拌臂、跳台、钢珠和配件标签的对比） |
| 陀螺关操作 | WASD 移动、空格 冲刺、Shift 稳住、Esc 暂停菜单（和 2D 关卡同一套）、H 重看教学、R 重来；第一次进关会弹操作教学（看过的记录在 `Saved/Config/<平台>/GameUserSettings.ini` 的 `[TopLevel] TutorialSeen`，删掉这一行会重新弹） |
| 剧情漫画更新后 | `py -3 -I Tools/prepare_story.py`，再 `import_art.py`（key 以 `Story.` 开头）；漫画格的位置、台词在布局 JSON 的 `"story"` 里，进关气泡在 `"intro"` 里 |
| 关卡物件美术更新后 | 引导关：`prepare_level0.py`，关卡1：`prepare_level.py`，关卡2：`prepare_level2.py`，然后 `import_art.py` |
| 海底背景 / 外壳装饰 / 海胆更新后 | `py -3 -I Tools/prepare_sea_backdrop.py`，再 `import_art.py`（key 以 `Sea.`、`Frame.` 开头和 `L1.Urchin`）；每层的位置、摆动、视差在 `Content/Art/Backdrop_Sea.json`，外壳装饰位置在 `Content/Art/FrameDecor_Sea.json`（重跑脚本会覆盖手改） |
| 音乐关素材更新后 | `py -3 -I Tools/prepare_level2.py`，再 `import_art.py`（key 以 `L2.` 开头）；窗户 / 五线谱 / 地板 / 手环的位置由 `py -3 -I Tools/prepare_music_backdrop.py` 生成 `Content/Art/Backdrop_Music01.json`（音乐关01）、`Backdrop_Music.json`（02 / 03）；地面高度 `GROUND` 在这个脚本和 `prepare_music_layout.py` 里要一致；摇滚滤镜由布局根节点 `rockFilter` 打开 |
| 音效 / 音乐更新后 | 解压到 `art/聚光灯音乐音效part1/`，在 `Tools/prepare_audio.py` 的 `SOUNDS` 表里登记（key、文件、循环、音量），`py -3 -I Tools/prepare_audio.py`，再 `UnrealEditor-Cmd.exe taptap.uproject -run=pythonscript -script="<项目>/Tools/import_audio.py"`；代码里 `ClayAudio::Play(this, TEXT("key"))` |
| 粘土变形动画更新后 | `prepare_morph.py` → `import_art.py`，详见 Docs/技术档案/2D关卡-粘土变形动画.md |
| 改完 JSON 立即生效 | 游戏里按 **F5** |
| 切换关卡（调试：引导关 → 关卡1 → 关卡2 → 音乐关02 → 音乐关03 → 陀螺关 → 引导关） | 游戏里按 **F2**（进出陀螺关会重新加载场景，闪一下） |
| 显示 / 隐藏物件名称 | **F1** |
| 导出程序绘制的素材 PNG | **F9** → `Saved/GreyboxArt/` |
| 美术图导入成 UE 资源 | 在 `Content/Art/ArtManifest.json` 登记，然后运行 `Tools/import_art.py` |
| UI 稿更新后 | `export_psd.py` → `prepare_ui.py` → `import_art.py`，详见 Docs/技术档案/2D关卡-HUD.md |
| 暂停 / 完成 / 关卡2 UI 稿更新后 | `export_psd.py` → `prepare_ui.py` → `import_art.py`，详见 Docs/技术档案/2D关卡-界面改版.md |
| 主角动画更新后 | `prepare_anim.py` → `import_art.py`；帧率、跳跃分段在 `Content/Art/AnimConfig.json` |

游戏内操作：A/D 移动、空格 跳 / 蹬水、**E** 交互（开门）、**Shift** 进入 / 退出分裂（出现轮盘）、**右键** 切换形态、**左键拖动** 放置（滚轮旋转）、左键点粘土 回收、R 显示范围、**Esc** 暂停菜单。

开发文档（系统规划、技术档案、决策记录）的总入口是 [Docs/00_索引.md](Docs/00_索引.md)。

## 8. 提交说明怎么写

用中文一句话写清楚「改了哪里、做了什么」，前面带上模块名：

```
关卡1：圆环1 改成从鱼背滑到木棍1
灰盒：修复回收后粘土不下落
美术：添加水泵 Spine 动画
```

## 9. 常见问题

**`git push` 被拒绝（rejected / fetch first）**
有人比你先推送了。先 `git pull` 再 `git push`。

**`git pull` 提示冲突（CONFLICT）**
- 文本文件（`.cpp`、`.json` 等）：打开文件，找到 `<<<<<<<` 和 `>>>>>>>` 之间的内容，手动保留正确的部分，然后 `git add` 并 `git commit`。
- `.uasset` / `.umap`：没法合并。先和对方商量保留谁的版本：
  - 保留自己的：`git checkout --ours 文件路径`
  - 保留对方的：`git checkout --theirs 文件路径`

  然后 `git add` 并 `git commit`。以后记得先加锁。

**打开项目报错，或 dll / 资源只有几百字节**
没有装好 Git LFS。执行：

```bash
git lfs install
git lfs pull
```

**不小心改坏了，想放弃本地修改**

```bash
git restore 文件路径      # 放弃某个文件的改动
```

**LFS 空间**
GitHub 免费账号的 LFS 额度是 1GB 存储 + 每月 1GB 流量。大的源文件（psd、视频等）先别往仓库里放，需要的话在群里商量。
