"""把主角逐帧动画（art/逐帧动画/png/<状态>/<动作>/*.png）拼成图集，供 UE 导入。

用法（在项目根目录）：
    python Tools/prepare_anim.py

输出：
    art/逐帧动画/图集/S<状态>_<动作>.png   每段动画一张，所有帧从左到右横排（按文件名排序）
    Content/Art/AnimLayout.json            每段动画的资源 key 和帧数（生成文件，请勿手改）
    Content/Art/ArtManifest.json           自动更新其中 key 以 "Anim." 开头的条目

帧率、跳跃分段等可调参数在 Content/Art/AnimConfig.json（手动维护）。
之后运行 Tools/import_art.py 导入图集。
"""
import json
import os
import re

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "art", "逐帧动画", "png")
OUT = os.path.join(ROOT, "art", "逐帧动画", "图集")
LAYOUT_OUT = os.path.join(ROOT, "Content", "Art", "AnimLayout.json")
MANIFEST = os.path.join(ROOT, "Content", "Art", "ArtManifest.json")

# 文件夹名 → 动作名；"X-to-Y" 是进入状态 Y 的分裂转换动画，统一叫 Split
ACTIONS = {"idle": "Idle", "move": "Move", "jump": "Jump", "die": "Die"}


def natural_key(name):
    return [int(t) if t.isdigit() else t for t in re.split(r"(\d+)", name)]


def main():
    os.makedirs(OUT, exist_ok=True)
    clips, entries = {}, []
    frame_size = None
    for state in sorted(os.listdir(SRC)):
        state_dir = os.path.join(SRC, state)
        if not (state.isdigit() and os.path.isdir(state_dir)):
            continue
        for folder in sorted(os.listdir(state_dir)):
            action = ACTIONS.get(folder.lower(), "Split" if "-to-" in folder else None)
            files = sorted((f for f in os.listdir(os.path.join(state_dir, folder)) if f.lower().endswith(".png")), key=natural_key)
            if not action or not files:
                continue
            frames = [Image.open(os.path.join(state_dir, folder, f)).convert("RGBA") for f in files]
            w, h = frames[0].size
            frame_size = frame_size or [w, h]
            if any(fr.size != (w, h) for fr in frames):
                print(f"警告：{state}/{folder} 帧尺寸不一致，按第一帧 {w}x{h} 处理")
            sheet = Image.new("RGBA", (w * len(frames), h))
            for i, fr in enumerate(frames):
                sheet.paste(fr, (i * w, 0))
            name = f"S{state}_{action}"
            sheet.save(os.path.join(OUT, name + ".png"))
            key = f"Anim.S{state}.{action}"
            clips[f"S{state}.{action}"] = {"key": key, "frames": len(frames), "source": f"{state}/{folder}"}
            entries.append({"key": key, "source": f"art/逐帧动画/图集/{name}.png", "asset": f"/Game/Art/Anim/T_Anim_{name}"})

    with open(LAYOUT_OUT, "w", encoding="utf-8") as f:
        json.dump({"_comment": "由 Tools/prepare_anim.py 生成，请勿手改。", "frameSize": frame_size, "clips": clips}, f, ensure_ascii=False, indent=1)

    with open(MANIFEST, encoding="utf-8") as f:
        manifest = json.load(f)
    manifest["textures"] = [e for e in manifest.get("textures", []) if not e["key"].startswith("Anim.")] + entries
    with open(MANIFEST, "w", encoding="utf-8") as f:
        json.dump(manifest, f, ensure_ascii=False, indent="\t")

    print(f"图集 {len(entries)} 张 → art/逐帧动画/图集；布局 → Content/Art/AnimLayout.json；资源清单已更新")


if __name__ == "__main__":
    main()
