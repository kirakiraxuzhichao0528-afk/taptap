"""按 Content/Greybox/SoundManifest.json 把音效 / 音乐 wav 批量导入 / 更新为 UE 的 SoundWave。

命令行（编辑器需关闭）：
    UnrealEditor-Cmd.exe <项目>/taptap.uproject -run=pythonscript -script="<项目>/Tools/import_audio.py"
只导入某几项：-script="<项目>/Tools/import_audio.py UI.Hover BGM.Ring"

循环的（清单里 loop = true）把 SoundWave 的 Looping 勾上。结果写在日志里，搜索 [import_audio]。
覆盖已有的 .uasset 前先 git lfs lock。
"""
import json
import os
import sys

import unreal


def project_dir() -> str:
    return unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())


def main():
    with open(os.path.join(project_dir(), "Content", "Greybox", "SoundManifest.json"), encoding="utf-8") as f:
        sounds = json.load(f)["sounds"]
    only = set(a for a in sys.argv[1:] if not a.startswith("-"))
    if only:
        sounds = [s for s in sounds if s["key"] in only]
    tasks = []
    for s in sounds:
        source = os.path.join(project_dir(), s["source"])
        if not os.path.isfile(source):
            unreal.log_error(f"[import_audio] 找不到源文件：{s['source']}（{s['key']}）")
            continue
        folder, name = s["asset"].rsplit("/", 1)
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", source)
        task.set_editor_property("destination_path", folder)
        task.set_editor_property("destination_name", name)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", False)
        tasks.append((s, task))
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t for _, t in tasks])
    ok = 0
    for s, _ in tasks:
        wave = unreal.EditorAssetLibrary.load_asset(s["asset"])
        if not isinstance(wave, unreal.SoundWave):
            unreal.log_error(f"[import_audio] 导入失败：{s['key']} → {s['asset']}")
            continue
        wave.set_editor_property("looping", bool(s.get("loop")))
        if s["key"].startswith("BGM."):
            # 背景音乐整首先读进内存（默认是边放边读，读不及会卡顿、甚至从头重放，10-19 试玩反馈，决策 A8），优先级调高，不被音效挤掉
            wave.set_editor_property("loading_behavior", unreal.SoundWaveLoadingBehavior.FORCE_INLINE)
            wave.set_editor_property("priority", 10.0)
        unreal.EditorAssetLibrary.save_asset(s["asset"], only_if_is_dirty=False)
        ok += 1
    unreal.log(f"[import_audio] 导入 {ok} / {len(tasks)} 个")


main()
