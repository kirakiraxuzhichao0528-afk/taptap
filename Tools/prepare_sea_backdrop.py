"""海底关卡（关卡1、套圈关02 / 03）的分层背景、外壳装饰、海胆（美术 10-18 素材，决策 L23～L26）。

输入：art/第一关png导出 1018/（美术原图，不改）
输出：
    art/关卡1切图/海底/*.png                  处理后的图（沙地另做一张能无缝平铺的）
    Content/Art/Backdrop_Sea.json            分层背景：每层的位置（1920x1080 画面像素，左上为原点）、前后顺序、动画参数
    Content/Art/FrameDecor_Sea.json          游戏机外壳上的装饰（贝壳、沙钱、海星）的位置
    Content/Art/ArtManifest.json             更新 Sea.* / Frame.* / L1.Urchin / L1.Background 条目

位置是从「优化后背景.png」（美术合成好的整张图）里对出来的；之后可以直接改 JSON 微调（重新跑脚本会覆盖）。
用法：py -3 -I Tools/prepare_sea_backdrop.py，然后 Tools/import_art.py 导入新 key。
"""
import json
import os

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "art", "第一关png导出 1018")
OUT = os.path.join(ROOT, "art", "关卡1切图", "海底")
MANIFEST = os.path.join(ROOT, "Content", "Art", "ArtManifest.json")
entries = []


def put(img, name, key):
    os.makedirs(OUT, exist_ok=True)
    img.save(os.path.join(OUT, name + ".png"))
    entries.append({"key": key, "source": f"art/关卡1切图/海底/{name}.png", "asset": f"/Game/Art/Level1/Sea/T_Sea_{name}"})
    return img.size


def src(rel):
    return Image.open(os.path.join(SRC, rel)).convert("RGBA")


def tileable_sand(img, x0=30, x1=1860, blend=220):
    """沙地两头的轮廓接不上：取中间一段，尾巴 blend 像素和开头交叉淡化，得到能左右无缝平铺的一张"""
    a = np.asarray(img).astype(np.float64)
    core = a[:, x0:x1].copy()
    w = core.shape[1] - blend
    out = core[:, :w].copy()
    t = np.linspace(0.0, 1.0, blend)[None, :, None]
    head = core[:, :blend]
    tail = core[:, w:w + blend]
    # 预乘 alpha 再混合，边缘不发黑
    def pre(x):
        y = x.copy(); y[..., :3] *= y[..., 3:4] / 255.0; return y
    mix = pre(tail) * (1 - t) + pre(head) * t
    alpha = mix[..., 3:4]
    rgb = np.where(alpha > 0.5, mix[..., :3] * 255.0 / np.maximum(alpha, 1e-3), 0)
    out[:, :blend] = np.concatenate([rgb, alpha], axis=2)
    return Image.fromarray(np.clip(out, 0, 255).astype(np.uint8))


def main():
    # ---- 背景分层 ----
    L = {}
    for rel, name in (("背景/底图.png", "Water"), ("背景/沙地.png", "Sand"), ("背景/漫反射.png", "Haze"), ("背景/鱼群.png", "School"),
                      ("背景/灰水草1（远景）.png", "WeedFar1"), ("背景/灰水草2（远景）.png", "WeedFar2"), ("背景/灰水草3（远景）.png", "WeedFar3"),
                      ("背景/黄水草1（中景）.png", "WeedMid1"), ("背景/黄水草2（中景）.png", "WeedMid2"),
                      ("背景/章鱼1.png", "Octopus1"), ("背景/章鱼2.png", "Octopus2"),
                      ("背景/热带鱼1.png", "Tropical1"), ("背景/热带鱼2.png", "Tropical2"), ("装饰用泡沫.png", "Foam")):
        L[name] = put(src(rel), name, "Sea." + name)
    sand_tile = tileable_sand(src("背景/沙地.png"))
    L["SandTile"] = put(sand_tile, "SandTile", "Sea.SandTile")

    # 位置：从合成图「优化后背景.png」对出来的（左上角，1920x1080 像素）
    # depth：卷轴关卡里的视差，0 = 和关卡一起动（沙地），1 = 固定在屏幕上（海水底色、雾光、泡沫），中间值越大越远、动得越慢
    layers = [
        {"art": "Sea.Water", "x": 170, "y": 112, "depth": 1.0, "order": 0},
        {"art": "Sea.WeedFar2", "x": 310, "y": 0, "depth": 0.6, "order": 1, "sway": 1.2, "period": 7.0, "phase": 0.0},
        {"art": "Sea.WeedFar1", "x": 708, "y": 132, "depth": 0.6, "order": 1, "sway": 1.2, "period": 8.0, "phase": 1.7},
        {"art": "Sea.WeedFar3", "x": 1352, "y": 52, "depth": 0.6, "order": 1, "sway": 1.2, "period": 7.5, "phase": 3.1},
        {"art": "Sea.School", "x": 0, "y": 8, "depth": 1.0, "order": 2, "drift": -14.0, "wrap": 1920},  # 鱼群图比一屏还宽：固定在屏幕上循环漂，不按关卡重复
        {"art": "Sea.Octopus1", "alt": "Sea.Octopus2", "x": 360, "y": 414, "depth": 0.45, "order": 3, "blink": [3.0, 5.5, 0.22], "bob": 5.0, "period": 4.5, "opacity": 0.9},
        {"art": "Sea.Tropical1", "alt": "Sea.Tropical2", "x": 1027, "y": 449, "depth": 0.45, "order": 3, "blink": [4.0, 7.0, 0.5], "bob": 6.0, "period": 5.5, "opacity": 0.9},
        {"art": "Sea.WeedMid1", "x": 136, "y": 118, "depth": 0.25, "order": 4, "sway": 2.0, "period": 6.0, "phase": 0.6},
        {"art": "Sea.WeedMid2", "x": 1478, "y": 118, "depth": 0.25, "order": 4, "sway": 2.0, "period": 6.5, "phase": 2.4},
        # 雾光、泡沫：原来固定在屏幕上，卷轴关卡里看着像跟着角色走（负责人 10-19），改成远景视差，图两头接不上就隔一张翻转
        {"art": "Sea.Haze", "x": 0, "y": 70, "depth": 0.5, "mirror": True, "every": 1920, "order": 5, "pulse": [0.8, 1.0, 6.0]},
        {"art": "Sea.Sand", "tileArt": "Sea.SandTile", "x": 30, "y": 736, "tileX": 30, "depth": 0.0, "order": 6},
    ]
    backdrop = {
        "_comment": "由 Tools/prepare_sea_backdrop.py 生成（可以手改微调，重跑会覆盖）。x / y = 图片左上角在 1920x1080 画面里的位置；"
                    "depth：卷轴关卡的视差（0 跟关卡走、1 固定在屏幕）；sway：水草绕根部摆动的角度；drift：横向漂移速度（像素/秒，wrap 宽度循环）；"
                    "blink：[最短间隔, 最长间隔, 换图持续] 秒，换成 alt 图（眨眼 / 换表情）；bob：上下浮动幅度；pulse：[最低, 最高, 周期] 不透明度呼吸；"
                    "卷轴关卡里 depth < 1 的层每 tileW 像素重复一次，沙地用 tileArt（能无缝平铺的那张）。foam：盖在物件前面的泡沫，往上飘。",
        "layers": layers,
        "foam": {"art": "Sea.Foam", "x": 14, "y": 0, "rise": 12.0, "opacity": 0.85, "depth": 0.3},
        "sizes": {k: list(v) for k, v in L.items()},
    }
    with open(os.path.join(ROOT, "Content", "Art", "Backdrop_Sea.json"), "w", encoding="utf-8") as f:
        json.dump(backdrop, f, ensure_ascii=False, indent=1)

    # ---- 外壳装饰：位置量自美术效果图（1920x1080） ----
    decor = []
    for rel, name, x, y in (("游戏机上装饰/贝壳1.png", "Shell1", 62, 178), ("游戏机上装饰/沙钱1.png", "SandDollar1", 1445, 5),
                            ("游戏机上装饰/贝壳2.png", "Shell2", 1730, 595), ("游戏机上装饰/沙钱2.png", "SandDollar2", 1730, 729),
                            ("游戏机上装饰/图层 132.png", "Starfish", 140, 880)):
        w, h = put(src(rel), name, "Frame." + name)
        decor.append({"art": "Frame." + name, "x": x, "y": y, "w": w, "h": h})
    with open(os.path.join(ROOT, "Content", "Art", "FrameDecor_Sea.json"), "w", encoding="utf-8") as f:
        json.dump({"_comment": "由 Tools/prepare_sea_backdrop.py 生成。游戏机外壳上的装饰，x / y / w / h = 1920x1080 画面里的位置和大小；"
                               "盖住角色或平台时变成 75% 透明（决策 L25）", "decor": decor}, f, ensure_ascii=False, indent=1)

    # ---- 滑索（套圈关03，决策 L27）：带鱼拆成鱼尾 / 鱼身（左右无缝，可重复）/ 鱼头，挂钩是玩家抓的把手 ----
    # 三段原图的上下位置不一样：鱼尾往下 14、鱼头往下 6 才和鱼身对齐；鱼尾右边、鱼头左边各有几列杂边裁掉。
    # 都放进同一高度的画布，鱼身中线（原图第 46 行）放在画布正中：游戏里图中心直接对准轨道
    tail = src("滑索/鱼尾.png").crop((0, 0, 303, 96))
    body = src("滑索/鱼身体（连续）.png")
    head = src("滑索/鱼头.png").crop((3, 0, 151, 74))
    mid = 46                      # 鱼身原图里身体（第 16～76 行）的中线
    H = 2 * (mid + 14 + 4)        # 画布高：中线在正中，上下都放得下
    top = H // 2 - mid            # 鱼身在画布里的上边
    for img, name, dy in ((tail, "ZipTail", top - 14), (body, "ZipBody", top), (head, "ZipHead", top - 6)):
        canvas = Image.new("RGBA", (img.width, H), (0, 0, 0, 0))
        canvas.alpha_composite(img, (0, dy))
        put(canvas, name, "L1." + name)
    put(src("滑索/挂钩.png"), "ZipHook", "L1.ZipHook")

    # ---- 海胆（尖刺障碍物）、合成背景（没有分层时用） ----
    put(src("海胆.png"), "Urchin", "L1.Urchin")
    entries.append({"key": "L1.Background", "source": "art/第一关png导出 1018/优化后背景.png", "asset": "/Game/Art/Level1/T_L1_Background"})

    with open(MANIFEST, encoding="utf-8") as f:
        manifest = json.load(f)
    keys = {e["key"] for e in entries}
    manifest["textures"] = [e for e in manifest.get("textures", []) if e["key"] not in keys] + entries
    with open(MANIFEST, "w", encoding="utf-8") as f:
        json.dump(manifest, f, ensure_ascii=False, indent="\t")
        f.write("\n")
    print("ok", len(entries), "entries")


if __name__ == "__main__":
    main()
