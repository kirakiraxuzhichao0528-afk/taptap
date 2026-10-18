"""生成音乐关的背景装饰配置（决策 R25 / R26）：窗户、波浪五线谱、地板（横条 + 地板）、尖刺手环。

用法（在项目根目录）：
    python Tools/prepare_music_backdrop.py

输出：
    Content/Art/Backdrop_Music01.json   音乐关01（关卡2）：效果图「第二关 1018」的摆法
    Content/Art/Backdrop_Music.json     音乐关02 / 03（卷轴关卡）：两种窗户每两屏交替一次，地板一直铺到关卡尽头

位置是 1920x1080 画面像素（图的左上角）。三个音乐关的地面都在画面 y = GROUND（布局 tuning.playBottom）。
order 9～12：排序 = ClayLayer::Background - 8 + order，排在整张背景图（0）前面、物件（10 起）后面。
"""
import collections
import json
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = os.path.join(ROOT, "Content", "Art")
GROUND = 1000            # 地面在画面上的 y（= tuning.playBottom）
STRIP_ABOVE = 13         # 贴墙横条的上沿比地面高多少（效果图里物件底边压在横条上 1/3 处）
STRIP_H, FLOOR_TOP = 43, None


def layer(**kw):
    return collections.OrderedDict(kw)


def floor_layers():
    strip_y = GROUND - STRIP_ABOVE
    return [
        layer(art="L2.FloorStrip", tileArt="L2.FloorStrip", tileX=0, y=strip_y, depth=0, order=11),
        layer(art="L2.Floor", tileArt="L2.Floor", tileX=0, y=strip_y + STRIP_H, depth=0, order=12),
    ]


def write(name, comment, layers):
    data = collections.OrderedDict(_comment=comment, keepBackground=True, layers=layers)
    with open(os.path.join(ART, name), "w", encoding="utf-8", newline="\r\n") as f:
        json.dump(data, f, ensure_ascii=False, indent="\t")
        f.write("\n")
    print("写入", name, len(layers), "层")


def main():
    once = 100000          # 只摆一份（不按屏重复）
    shift = GROUND - 940   # 效果图里的地面在 y≈940，我们的在 GROUND：效果图上的位置整体往下挪这么多
    write("Backdrop_Music01.json",
          "音乐关01（关卡2）的背景装饰，由 Tools/prepare_music_backdrop.py 生成，请勿手改",
          [
              # 窗户1：效果图的位置（左上角 525, 115）
              layer(art="L2.Window1", x=525, y=115 + shift, depth=0, every=once, order=9),
              # 波浪五线谱横穿画面顶部，卷到第二屏时翻过来接上；音符在上面轻轻浮动
              layer(art="L2.StaffWave", x=0, y=60, depth=0, mirror=True, order=10),
              layer(art="L2.StaffNotes", x=420, y=52, depth=0, bob=4, period=5, order=11),
              # 摇滚尖刺手环（决策 R24）：三个叠在跷跷板和播放器2 中间的地板上，纯装饰
              layer(art="L2.BandPile", x=948, y=GROUND - 80 + 6, scale=0.75, depth=0, every=once, order=12),
          ] + floor_layers())
    write("Backdrop_Music.json",
          "音乐关02 / 03 的背景装饰，由 Tools/prepare_music_backdrop.py 生成，请勿手改",
          [
              # 两种窗户每两屏交替：窗户1 在第 1、3、5… 屏，窗户2 在第 2、4、6… 屏
              layer(art="L2.Window1", x=523, y=175, depth=0, every=3840, order=9),
              layer(art="L2.Window2", x=1920 + 515, y=170, depth=0, every=3840, order=9),
          ] + floor_layers())


if __name__ == "__main__":
    main()
