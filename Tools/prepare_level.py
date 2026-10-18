"""准备关卡物件的美术图：去杂点、拆分、从图形上量出碰撞需要的尺寸。

用法（在项目根目录）：
    python Tools/prepare_level.py

输出：
    art/关卡1切图/*.png                   处理后的物件图
    Content/Art/LevelArt_L1.json         量出来的尺寸（生成文件，请勿手改；坐标单位为像素 = 关卡单位）
    Content/Art/ArtManifest.json         自动更新其中 key 以 "L1." 开头的物件条目（背景 L1.Background 不动）

之后运行 Tools/import_art.py 导入。依赖：pip install pillow numpy scipy
"""
import json
import os

import numpy as np
from PIL import Image
from scipy import ndimage

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "art", "第一关png导出 1011")
# 10-18 美术迭代（决策 L23）：平台（烟管鱼）、小鱼、水母、门换成新图，其余照旧用 1011 的
SRC_NEW = os.path.join(ROOT, "art", "第一关png导出 1018")
OUT = os.path.join(ROOT, "art", "关卡1切图")
METRICS_OUT = os.path.join(ROOT, "Content", "Art", "LevelArt_L1.json")
MANIFEST = os.path.join(ROOT, "Content", "Art", "ArtManifest.json")

ALPHA_MIN = 16
MIN_AREA = 40

entries, metrics = [], {}


def load(name, new=False):
    return Image.open(os.path.join(SRC_NEW if new else SRC, name)).convert("RGBA")


def components(img):
    a = np.array(img)[:, :, 3] > ALPHA_MIN
    labels, n = ndimage.label(a)
    sizes = ndimage.sum(a, labels, range(1, n + 1)) if n else []
    return labels, [i + 1 for i in np.argsort(-np.asarray(sizes)) if sizes[i] >= MIN_AREA]


def clean(img, keep=None):
    """去杂点并按内容裁剪；keep=N 只保留面积最大的 N 块。"""
    labels, ids = components(img)
    if keep:
        ids = ids[:keep]
    good = np.isin(labels, ids)
    ys, xs = np.nonzero(good)
    arr = np.array(img)
    arr[~good] = (0, 0, 0, 0)
    return Image.fromarray(arr[ys.min():ys.max() + 1, xs.min():xs.max() + 1])


def save(img, name, key):
    os.makedirs(OUT, exist_ok=True)
    img.save(os.path.join(OUT, name + ".png"))
    entries.append({"key": key, "source": f"art/关卡1切图/{name}.png", "asset": f"/Game/Art/Level1/T_L1_{name}"})
    metrics[f"{name}.W"], metrics[f"{name}.H"] = img.size
    return np.array(img)[:, :, 3] > ALPHA_MIN


def rows_wider_than(mask, ratio):
    """宽度超过最大宽度 ratio 倍的行（用来找身体 / 伞盖 / 球形底座）。"""
    widths = mask.sum(axis=1)
    return np.nonzero(widths >= widths.max() * ratio)[0]


def main():
    # ---- 直接使用的物件 ----
    for src, name in (("喷气口.png", "Nozzle"), ("按钮.png", "Button"), ("气泡.png", "Bubbles"), ("图层 81.png", "Star")):
        save(clean(load(src)), name, f"L1.{name}")
    save(clean(load("门.png", True)), "Door", "L1.Door")

    # ---- 平台：烟管鱼（10-18）。身体那一截才是能站的面：碰撞厚度 = 身体厚度，背鳍、尾巴、嘴从碰撞上下伸出去 ----
    m = save(clean(load("新平台（烟管鱼）.png", True)), "Platform", "L1.Platform")
    body = rows_wider_than(m, 0.6)
    metrics["Platform.ArtH"] = int(m.shape[0])                     # 整张图的高度
    metrics["Platform.ArtTop"] = int(body.min())                   # 图顶到鱼背（站的面）
    metrics["Platform.H"] = int(body.max() - body.min() + 1)       # 碰撞厚度 = 身体厚度

    # ---- 水宝宝：圆 ----
    m = save(clean(load("水宝宝.png")), "WaterBaby", "L1.WaterBaby")
    metrics["WaterBaby.Radius"] = round(max(m.shape) / 2.0, 1)

    # ---- 圆环：「套圈」里有三个环，取最大的一个 ----
    m = save(clean(load("套圈.png"), keep=1), "Ring", "L1.Ring")
    h, w = m.shape
    row = m[h // 2]
    xs = np.nonzero(row)[0]
    left_band = xs[xs < w // 2]
    metrics["Ring.Outer"] = round(w / 2.0, 1)
    metrics["Ring.Inner"] = round(w / 2.0 - (left_band.max() - left_band.min() + 1), 1) if len(left_band) else round(w * 0.4, 1)

    # ---- 珊瑚桩：尖端在顶部，下方有一个球形底座 ----
    m = save(clean(load("珊瑚桩.png")), "Stake", "L1.Stake")
    ball = rows_wider_than(m, 0.6)
    metrics["Stake.BallTop"] = int(m.shape[0] - ball.min())      # 球顶离图片底边的高度
    metrics["Stake.BallBottom"] = int(m.shape[0] - ball.max() - 1)

    # ---- 鱼：身体中心、身体尺寸、背鳍尖（套圆环的尖刺） ----
    m = save(clean(load("塑料小鱼新.png", True)), "Fish", "L1.Fish")
    body = rows_wider_than(m, 0.55)
    by0, by1 = body.min(), body.max()
    cols = np.nonzero(m[by0:by1 + 1].any(axis=0))[0]
    body_cx, body_cy = (cols.min() + cols.max()) / 2.0, (by0 + by1) / 2.0
    tip_y = np.nonzero(m.any(axis=1))[0].min()
    tip_x = np.nonzero(m[tip_y])[0].mean()
    h, w = m.shape
    metrics["Fish.BodyHalfW"] = round((cols.max() - cols.min() + 1) / 2.0, 1)
    metrics["Fish.BodyHalfH"] = round((by1 - by0 + 1) / 2.0, 1)
    # 以身体中心为原点（Y 向上）：图片中心、背鳍尖的位置
    metrics["Fish.ImageOffsetX"] = round(w / 2.0 - body_cx, 1)
    metrics["Fish.ImageOffsetY"] = round(body_cy - h / 2.0, 1)
    metrics["Fish.SpikeTipX"] = round(tip_x - body_cx, 1)
    metrics["Fish.SpikeTipY"] = round(body_cy - tip_y, 1)
    metrics["Fish.SpikeBaseY"] = round(body_cy - by0, 1)

    # ---- 水母：伞盖 ----
    m = save(clean(load("水母 新.png", True)), "Jelly", "L1.Jelly")
    dome = rows_wider_than(m, 0.7)
    h, w = m.shape
    dcy = (dome.min() + dome.max()) / 2.0
    metrics["Jelly.DomeRadius"] = round(m[dome].sum(axis=1).max() / 2.0, 1)
    metrics["Jelly.ImageOffsetY"] = round(dcy - h / 2.0, 1)       # 图片中心相对伞盖中心（Y 向上）

    # ---- 三种粘土 ----
    for src, name in (("积木.png", "ClayBlock"), ("三角金字塔.png", "ClayTriangle"), ("长条.png", "ClayBar")):
        save(clean(load("分裂出的粘土/" + src)), name, f"L1.{name}")

    with open(METRICS_OUT, "w", encoding="utf-8") as f:
        json.dump({"_comment": "由 Tools/prepare_level.py 从关卡1 美术图量出，请勿手改。单位：像素 = 关卡单位；相对位置以物件中心为原点、Y 向上。", "metrics": metrics}, f, ensure_ascii=False, indent=1)

    with open(MANIFEST, encoding="utf-8") as f:
        manifest = json.load(f)
    keys = {e["key"] for e in entries}
    manifest["textures"] = [e for e in manifest.get("textures", []) if e["key"] not in keys] + entries
    with open(MANIFEST, "w", encoding="utf-8") as f:
        json.dump(manifest, f, ensure_ascii=False, indent="\t")

    print(f"物件图 {len(entries)} 张 → art/关卡1切图；尺寸 → Content/Art/LevelArt_L1.json")
    for k, v in metrics.items():
        print(f"  {k} = {v}")


if __name__ == "__main__":
    main()
