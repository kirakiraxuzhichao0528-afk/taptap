"""准备引导关（床铺）的物件图：去杂点、裁边，量出家具能站的面，写进尺寸文件。

用法（在项目根目录）：
    python Tools/prepare_level0.py

素材：art/引导关素材导出/（由 art/引导关素材导出.zip 解压，10-12）；
     art/1018引导关优化/（10-18 美术优化：背景、床、懒人沙发、小桌子、台灯重画，新增吊灯、墙上装饰壁画、小书柜，决策 F15～F18）
输出：
    art/引导关切图/*.png               处理后的物件图
    Content/Art/LevelArt_L0.json      量出来的尺寸（生成文件，请勿手改）。单位：图片像素；
                                      「相对」位置以图片左下角为原点、Y 向上
    Content/Art/ArtManifest.json      更新其中 key 以 "L0." 开头的条目

家具的碰撞在布局 JSON（Content/Greybox/Level0_Layout.json）里用 "boxes" 按图片像素写，
本脚本打印每件家具每一列的顶面高度，方便核对。之后运行 Tools/import_art.py 导入。
依赖：pip install pillow numpy scipy
"""
import json
import os

import numpy as np
from PIL import Image
from scipy import ndimage

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "art", "引导关素材导出")
NEW = os.path.join(ROOT, "art", "1018引导关优化")
OUT = os.path.join(ROOT, "art", "引导关切图")
METRICS_OUT = os.path.join(ROOT, "Content", "Art", "LevelArt_L0.json")
MANIFEST = os.path.join(ROOT, "Content", "Art", "ArtManifest.json")

ALPHA_MIN = 24
MIN_AREA = 40
entries, metrics = [], {}


def load(name):
    """10-18 优化过的图优先，没有的还用 10-12 那版。"""
    path = os.path.join(NEW, name)
    return Image.open(path if os.path.isfile(path) else os.path.join(SRC, name)).convert("RGBA")


def clean(img, solid=ALPHA_MIN):
    """去掉几乎透明的杂点（只保留不透明度 > solid 的连通块，面积太小的也去掉），再裁到内容。"""
    arr = np.array(img)
    a = arr[:, :, 3] > solid
    labels, n = ndimage.label(a)
    sizes = ndimage.sum(a, labels, range(1, n + 1)) if n else []
    ids = [i + 1 for i in range(n) if sizes[i] >= MIN_AREA]
    good = np.isin(labels, ids)
    # 半透明的边缘留下（连通块膨胀 2 像素），远处的杂点去掉
    good = ndimage.binary_dilation(good, iterations=2) & (arr[:, :, 3] > 0)
    arr[~good] = (0, 0, 0, 0)
    ys, xs = np.nonzero(good)
    return Image.fromarray(arr[ys.min():ys.max() + 1, xs.min():xs.max() + 1])


def save(img, name):
    os.makedirs(OUT, exist_ok=True)
    img.save(os.path.join(OUT, name + ".png"))
    entries.append({"key": "L0." + name, "source": f"art/引导关切图/{name}.png", "asset": f"/Game/Art/Level0/T_L0_{name}"})
    metrics[f"{name}.W"], metrics[f"{name}.H"] = img.size
    return np.array(img)[:, :, 3] > ALPHA_MIN


def tops(mask, step):
    """每隔 step 列，这一列最上面的不透明像素离底边的高度。"""
    h, w = mask.shape
    out = []
    for x in range(0, w, step):
        col = np.nonzero(mask[:, x])[0]
        out.append((x, int(h - col.min()) if len(col) else None))
    return out


def main():
    for src, name in (("小桌子.png", "Table"), ("懒人沙发.png", "Sofa"), ("床.png", "Bed"), ("床头柜.png", "Cabinet"),
                      ("小熊.png", "Bear"), ("游戏机2.png", "Console"), ("窗户.png", "Window"),
                      ("小书柜.png", "Bookshelf"), ("吊灯.png", "CeilingLamp"), ("墙上装饰壁画.png", "WallShelf")):
        m = save(clean(load(src)), name)
        if name in ("Table", "Sofa", "Bed", "Bookshelf"):
            print(f"  {name} {m.shape[1]}x{m.shape[0]} 顶面：", tops(m, 30 if name != "Bed" else 40))

    # 台灯：原图 1738 宽，左边是几乎透明的杂点（隐约是床和桌子的轮廓），只保留灯本身
    lamp = load("台灯.png")
    a = np.array(lamp)[:, :, 3] > 200
    ys, xs = np.nonzero(a)
    lamp = lamp.crop((max(xs.min() - 4, 0), max(ys.min() - 4, 0), min(xs.max() + 5, lamp.width), min(ys.max() + 5, lamp.height)))
    m = save(clean(lamp, 60), "Lamp")
    print(f"  Lamp {m.shape[1]}x{m.shape[0]}")

    # 背景：整张 1920x1080，横向平铺
    save(load("背景.png"), "Background")

    with open(METRICS_OUT, "w", encoding="utf-8") as f:
        json.dump({"_comment": "由 Tools/prepare_level0.py 从引导关美术图量出，请勿手改。单位：像素 = 关卡单位（再乘 objectScale）。", "metrics": metrics}, f, ensure_ascii=False, indent=1)
    with open(MANIFEST, encoding="utf-8") as f:
        manifest = json.load(f)
    manifest["textures"] = [e for e in manifest.get("textures", []) if not e["key"].startswith("L0.")] + entries
    with open(MANIFEST, "w", encoding="utf-8") as f:
        json.dump(manifest, f, ensure_ascii=False, indent="\t")
    print(f"切图 {len(entries)} 张 → art/引导关切图；尺寸 → Content/Art/LevelArt_L0.json；资源清单已更新")


if __name__ == "__main__":
    main()
