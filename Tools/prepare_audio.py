"""准备音效 / 音乐：音效师的 24 位 wav 转成 16 位（UE 导入最稳），按 key 命名，写音效清单。

用法（在项目根目录）：
    python Tools/prepare_audio.py

素材：art/聚光灯音乐音效part1/（由 art/聚光灯音乐音效part1 @lostisles.rar 解压，10-19）
输出：
    art/音效导入/<key>.wav              转好的 16 位 wav（文件名 = key，点换成下划线）
    Content/Greybox/SoundManifest.json    音效清单：key → 源文件、UE 资源、是否循环、音量（生成文件，请勿手改，改本脚本的 SOUNDS）

之后运行 Tools/import_audio.py 导入（UnrealEditor-Cmd.exe ... -run=pythonscript -script=".../Tools/import_audio.py"）。
游戏里用 ClayAudio::Play(this, "Clay.Recall") 之类的 key 播放（Source/taptap/Greybox/ClayAudio.*）。
3D 卧室的音效和「小屋」音乐由组员的房间插件管（决策 A1、F20）；这里只登记 10-19 补的「非首次交互转场」（Room.*，导入到房间插件约定的路径）。
依赖：pip install numpy
"""
import collections
import json
import os
import wave

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "art", "聚光灯音乐音效part1")
OUT = os.path.join(ROOT, "art", "音效导入")
MANIFEST = os.path.join(ROOT, "Content", "Greybox", "SoundManifest.json")

# key, 源文件（相对 SRC）, 循环, 音量（乘在设置的音量上）, 说明
SOUNDS = [
    # ---- 通用界面 ----
    ("UI.Hover", "三 通用ui音效/按钮悬停.wav", False, 1.0, "鼠标移到按钮 / 轮盘格子上"),
    ("UI.Click", "三 通用ui音效/按钮点击.wav", False, 1.0, "点按钮（翻页、切换）"),
    ("UI.Confirm", "三 通用ui音效/按钮点击 确认操作.wav", False, 1.0, "确认操作（暂停菜单选项、确认窗口）"),
    ("UI.PauseOpen", "三 通用ui音效/暂停界面打开.wav", False, 0.8, "打开暂停菜单"),
    ("UI.PauseClose", "三 通用ui音效/暂停界面关闭.wav", False, 0.8, "关闭暂停菜单"),
    ("UI.IrisClose", "三 通用ui音效/转场 圆圈缩小.wav", False, 0.8, "通关时圆圈缩小"),
    ("UI.IrisOpen", "三 通用ui音效/转场 进入关卡 圆圈扩大.wav", False, 0.8, "进关时圆圈扩大"),
    ("UI.Objective", "三 通用ui音效/任务完成.wav", False, 1.0, "Mission 里一项打勾"),
    # ---- 角色 ----
    ("Player.Fail", "五 角色通用动作音效/失败.wav", False, 0.9, "掉到地上 / 碰到尖刺"),
    ("Player.Footsteps", "五 角色通用动作音效/脚步.wav", True, 0.7, "在地面上走（循环）"),
    ("Player.Land", "五 角色通用动作音效/落地.wav", False, 0.8, "从空中落地"),
    ("Player.Splash", "五 角色通用动作音效/落水.wav", False, 0.8, "掉进水里（套圈关02）"),
    ("Player.Jump", "五 角色通用动作音效/起跳.wav", False, 0.8, "起跳"),
    ("Player.Respawn", "五 角色通用动作音效/重生.wav", False, 0.9, "回到起点 / 检查点"),
    # ---- 粘土 ----
    ("Clay.EnterSplit", "六 粘土系统/进入分裂模式.wav", False, 0.8, "按 Shift 进入分裂"),
    ("Clay.Preview", "六 粘土系统/分裂形状预览出现.wav", False, 0.8, "放置预览出现"),
    ("Clay.SwitchShape", "六 粘土系统/切换分裂形状.wav", False, 0.7, "轮盘 / 右键换形状"),
    ("Clay.CancelSplit", "六 粘土系统/取消分裂.wav", False, 0.7, "取消分裂"),
    ("Clay.CantSplit", "六 粘土系统/无法分裂.wav", False, 0.8, "身体只剩 1 块，分不出来"),
    ("Clay.CantPlace", "六 粘土系统/无法放置.wav", False, 0.8, "这里放不下"),
    ("Clay.MakeBlock", "六 粘土系统/方块生成.wav", False, 0.8, "放下方块"),
    ("Clay.MakeBar", "六 粘土系统/长条生成.wav", False, 0.8, "放下长条"),
    ("Clay.MakeTriangle", "六 粘土系统/三角形声成.wav", False, 0.8, "放下三角形"),
    ("Clay.Land", "六 粘土系统/粘土落地.wav", False, 0.6, "粘土落到地上 / 平台上"),
    ("Clay.Recall", "六 粘土系统/粘土飞回 回收成功.wav", False, 0.8, "粘土飞回身上"),
    ("Clay.BodyWhole", "六 粘土系统/身体恢复完整.wav", False, 0.8, "5 块全部收回"),
    # ---- 套圈关（关卡1、套圈关02 / 03）----
    ("Ring.Score", "七 套圈关卡音效/圆环套中目标.wav", False, 1.0, "圆环套中珊瑚桩"),
    ("Ring.AllDone", "七 套圈关卡音效/全部圆环完成.wav", False, 1.0, "全部圆环套中"),
    ("Ring.Bump", "七 套圈关卡音效/圆环轻微碰撞.wav", False, 0.7, "圆环撞到东西"),
    ("Ring.ButtonDown", "七 套圈关卡音效/按钮按下+水流启动.wav", False, 1.0, "按钮按下、水流启动"),
    ("Ring.ButtonUp", "七 套圈关卡音效/按钮弹起.wav", False, 1.0, "按钮弹起"),
    ("Ring.FlowLoop", "七 套圈关卡音效/水流持续.wav", True, 0.6, "水流开着（循环）"),
    ("Ring.Collect", "七 套圈关卡音效/收集物获得.wav", False, 1.0, "套圈关拿到收集物"),
    ("Ring.BubblePop", "七 套圈关卡音效/水宝宝破裂.wav", False, 1.0, "水宝宝破了"),
    ("Ring.Seesaw", "七 套圈关卡音效/跷跷板.wav", False, 0.9, "跷跷板翻过去"),
    # ---- 录音机 / 音乐关 ----
    ("Music.Start", "八 录音机关卡音效/录音机启动.wav", False, 0.9, "播放器开始放歌"),
    ("Music.Stop", "八 录音机关卡音效/录音机停止.wav", False, 0.9, "电线切断，伤感情歌停了"),
    ("Music.Hiss", "八 录音机关卡音效/录音机底噪.wav", True, 0.5, "播放器放歌时的底噪（循环）"),
    ("Music.Tape", "八 录音机关卡音效/磁带转动.wav", True, 0.6, "播放器放歌时的磁带转动（循环）"),
    ("Music.KeyUp", "八 录音机关卡音效/播放键弹起.wav", False, 1.0, "黄色播放键（开关）弹起"),
    ("Music.Collect", "八 录音机关卡音效/收集物获得.wav", False, 1.0, "音乐关拿到收集物"),
    ("Music.AllDone", "八 录音机关卡音效/全部目标完成.wav", False, 1.0, "音乐关目标全部完成"),
    # ---- 陀螺关（有文件的换掉程序合成，决策 A2）----
    ("Top.Dash", "十 陀螺关卡音效/冲刺.wav", False, 0.9, "冲刺"),
    ("Top.HitSmall", "十 陀螺关卡音效/碰撞（比自己小）.wav", False, 0.9, "撞到比自己小的"),
    ("Top.HitEqual", "十 陀螺关卡音效/碰撞（和自己一样）.wav", False, 0.8, "撞到差不多大的"),
    ("Top.HitBig", "十 陀螺关卡音效/碰撞（比自己大）.wav", False, 0.9, "被比自己大的撞"),
    ("Top.Edge", "十 陀螺关卡音效/碰到边缘.wav", False, 0.8, "撞到陀螺盘边缘"),
    ("Top.Obstacle", "十 陀螺关卡音效/碰到场地上的障碍物.wav", False, 0.8, "撞到场地上的障碍物"),
    ("Top.EnemySkill", "十 陀螺关卡音效/敌方释放技能（红色小球）.wav", False, 1.0, "敌人放技能（红色小球）"),
    ("Top.Death", "十 陀螺关卡音效/死亡.wav", False, 1.0, "玩家陀螺倒下"),
    ("Top.CardPopup", "十 陀螺关卡音效/选择技能弹出.wav", False, 0.9, "升级弹出三选一"),
    ("Top.CardHover", "十 陀螺关卡音效/选择技能鼠标悬停.wav", False, 0.8, "鼠标移到卡片上"),
    ("Top.CardPick", "十 陀螺关卡音效/选择技能.wav", False, 0.9, "选中配件"),
    # ---- 背景音乐 ----
    ("BGM.Ring", "音乐/套圈.wav", True, 0.55, "关卡1、套圈关02 / 03"),
    ("BGM.Tutorial", "音乐/床引导关.wav", True, 0.55, "引导关"),
    ("BGM.Top", "音乐/陀螺.wav", True, 0.55, "陀螺关（10-19 补的）"),
    ("BGM.Room", "音乐/小屋.wav", True, 0.6, "音乐关里和摇滚乐对立的抒情歌（妈妈的伤感情歌、一直在放的收音机），复用小屋主题曲（决策 A9）"),
    # ---- 3D 房间（组员的插件 RoomSound 按资源名加载，不走 ClayAudio）----
    ("Room.Keyboard", "四 3d卧室音效/键盘.wav", True, 1.0, "结局窗口、制作人员名单打字时的键盘声（循环），10-19 补的"),
    ("Room.InteractTransitionQuick", "四 3d卧室音效/交互转场（无白色转场动画）.wav", False, 1.0, "非首次交互（不放漫画、没有白色转场）时的交互转场，10-19 补的"),
]


def to16(src, dst):
    """24 位（或 16 位）PCM wav → 16 位，声道和采样率不变。"""
    with wave.open(src) as w:
        ch, rate, width, n = w.getnchannels(), w.getframerate(), w.getsampwidth(), w.getnframes()
        raw = w.readframes(n)
    if width == 3:
        b = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3).astype(np.int32)
        s = b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16)
        s = np.where(s >= 1 << 23, s - (1 << 24), s)
        pcm = np.clip(np.round(s / 256.0), -32768, 32767).astype("<i2")
    elif width == 2:
        pcm = np.frombuffer(raw, dtype="<i2")
    else:
        raise SystemExit(f"不支持的位深 {width * 8}：{src}")
    with wave.open(dst, "wb") as o:
        o.setnchannels(ch)
        o.setsampwidth(2)
        o.setframerate(rate)
        o.writeframes(pcm.tobytes())
    return ch, rate, n / float(rate)


def main():
    os.makedirs(OUT, exist_ok=True)
    entries = []
    for key, rel, loop, volume, note in SOUNDS:
        src = os.path.join(SRC, rel)
        if not os.path.isfile(src):
            raise SystemExit(f"找不到 {rel}")
        name = key.replace(".", "_")
        ch, rate, dur = to16(src, os.path.join(OUT, name + ".wav"))
        folder = "Music" if key.startswith("BGM.") else "Sfx"
        asset = f"/Game/Audio/{folder}/S_{name}"
        if key.startswith("Room."):
            asset = "/Game/Audio/Room/SFX_" + key.split(".", 1)[1]   # 房间插件约定的资源名
        entries.append(collections.OrderedDict(key=key, source=f"art/音效导入/{name}.wav", asset=asset,
                                               loop=loop, volume=volume, note=note))
        print(f"  {key:<18} {ch}ch {rate}Hz {dur:6.2f}s{'  循环' if loop else ''}")
    os.makedirs(os.path.dirname(MANIFEST), exist_ok=True)
    with open(MANIFEST, "w", encoding="utf-8", newline="\r\n") as f:
        json.dump({"_comment": "由 Tools/prepare_audio.py 生成，请勿手改。volume 乘在系统设置的音量上。", "sounds": entries}, f, ensure_ascii=False, indent="\t")
        f.write("\n")
    print(f"{len(entries)} 个 → art/音效导入；清单 → Content/Greybox/SoundManifest.json")


if __name__ == "__main__":
    main()
