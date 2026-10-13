"""把粘土变形动画（球 → 方块 / 长条 / 三角）拼成图集，并量出最后一帧的形状，供分裂预览播放。

用法（在项目根目录）：
    python Tools/prepare_morph.py

素材：art/粘土变形/球变方、球变棍、球变角（由 art/球变形.zip 解压，10-12 版）
输出：
    art/粘土变形/图集/Morph_<形状>.png   每种形状一张，所有帧裁到同一个范围后从左到右横排
    Content/Art/ClayMorph.json          每种形状的帧数、格子大小、最后一帧的形状（生成文件，请勿手改）
    Content/Art/ArtManifest.json        自动更新其中 key 以 "Clay.Morph." 开头的条目

ClayMorph.json 里的位置单位是图片像素，以格子中心为原点、Y 向上：
    final.w / final.h   最后一帧的宽高（方块、三角）
    final.len           最后一帧长条的长度（沿主轴）；angle = 主轴的角度（度，逆时针）
    final.cx / final.cy 最后一帧形状的中心
游戏里按「最后一帧 = 碰撞体大小」缩放整段动画。帧率在文件里的 fps（手动改也会被覆盖，改这里的 FPS）。
之后运行 Tools/import_art.py 导入图集。
"""
import json
import math
import os
import re

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "art", "粘土变形")
OUT = os.path.join(SRC, "图集")
LAYOUT_OUT = os.path.join(ROOT, "Content", "Art", "ClayMorph.json")
MANIFEST = os.path.join(ROOT, "Content", "Art", "ArtManifest.json")
FPS = 24
SHAPES = {"Block": "球变方", "Bar": "球变棍", "Triangle": "球变角"}
ALPHA = 24


def natural_key(name):
    return [int(t) if t.isdigit() else t for t in re.split(r"(\d+)", name)]


def main():
    os.makedirs(OUT, exist_ok=True)
    shapes, entries = {}, []
    for shape, folder in SHAPES.items():
        d = os.path.join(SRC, folder)
        files = sorted((f for f in os.listdir(d) if f.lower().endswith(".png")), key=natural_key)
        frames = [Image.open(os.path.join(d, f)).convert("RGBA") for f in files]
        alphas = [np.array(fr)[:, :, 3] > ALPHA for fr in frames]
        # 所有帧的并集范围，四周留 2 像素
        union = np.logical_or.reduce(alphas)
        ys, xs = np.nonzero(union)
        x0, x1 = max(int(xs.min()) - 2, 0), min(int(xs.max()) + 3, frames[0].width)
        y0, y1 = max(int(ys.min()) - 2, 0), min(int(ys.max()) + 3, frames[0].height)
        cw, ch = x1 - x0, y1 - y0
        sheet = Image.new("RGBA", (cw * len(frames), ch))
        for i, fr in enumerate(frames):
            sheet.paste(fr.crop((x0, y0, x1, y1)), (i * cw, 0))
        sheet.save(os.path.join(OUT, f"Morph_{shape}.png"))

        # 最后一帧：中心（格子中心为原点、Y 向上）、尺寸；长条用主轴量长度和角度
        fy, fx = np.nonzero(alphas[-1][y0:y1, x0:x1])
        px = fx + 0.5 - cw / 2.0
        py = ch / 2.0 - (fy + 0.5)
        final = {}
        angle = 0.0
        if shape == "Bar":
            cx, cy = float(px.mean()), float(py.mean())
            cov = np.cov(np.vstack([px - cx, py - cy]))
            vals, vecs = np.linalg.eigh(cov)
            axis = vecs[:, int(np.argmax(vals))]
            if axis[0] < 0:
                axis = -axis
            proj = (px - cx) * axis[0] + (py - cy) * axis[1]
            lo, hi = np.percentile(proj, 0.5), np.percentile(proj, 99.5)
            angle = math.degrees(math.atan2(axis[1], axis[0]))
            mid = (lo + hi) / 2.0
            final = {"len": round(float(hi - lo), 1), "cx": round(cx + mid * axis[0], 1), "cy": round(cy + mid * axis[1], 1)}
        else:
            final = {"w": round(float(px.max() - px.min() + 1), 1), "h": round(float(py.max() - py.min() + 1), 1),
                     "cx": round(float(px.max() + px.min()) / 2.0, 1), "cy": round(float(py.max() + py.min()) / 2.0, 1)}
        key = f"Clay.Morph.{shape}"
        shapes[shape] = {"key": key, "frames": len(frames), "cell": [cw, ch], "final": final, "angle": round(angle, 1), "source": folder}
        entries.append({"key": key, "source": f"art/粘土变形/图集/Morph_{shape}.png", "asset": f"/Game/Art/Clay/T_ClayMorph_{shape}"})
        print(f"  {shape}: {len(frames)} 帧，格子 {cw}x{ch}，最后一帧 {final}，角度 {angle:.1f}")

    with open(LAYOUT_OUT, "w", encoding="utf-8") as f:
        json.dump({"_comment": "由 Tools/prepare_morph.py 生成，请勿手改。", "fps": FPS, "shapes": shapes}, f, ensure_ascii=False, indent=1)

    with open(MANIFEST, encoding="utf-8") as f:
        manifest = json.load(f)
    manifest["textures"] = [e for e in manifest.get("textures", []) if not e["key"].startswith("Clay.Morph.")] + entries
    with open(MANIFEST, "w", encoding="utf-8") as f:
        json.dump(manifest, f, ensure_ascii=False, indent="\t")
    print(f"图集 {len(entries)} 张 → art/粘土变形/图集；布局 → Content/Art/ClayMorph.json；资源清单已更新")


if __name__ == "__main__":
    main()
