"""按 Content/Art/ArtManifest.json 把美术 PNG（textures）和字体（fonts）批量导入 / 更新为 UE 资源。

运行方式（二选一）：
  1. 编辑器里：菜单「工具 → 执行 Python 脚本」，选择本文件。
  2. 命令行（编辑器需关闭）：
     UnrealEditor-Cmd.exe <项目>/taptap.uproject -run=pythonscript -script="<项目>/Tools/import_art.py"

只导入某几项：在命令行 -script 参数里追加 key，例如
     -script="<项目>/Tools/import_art.py Common.Frame L1.Background"

字体只能在完整编辑器里导入（导入时引擎要刷新界面字体缓存，命令行无界面模式会崩溃），
命令行模式会自动跳过字体。需要导入字体时用（会短暂打开编辑器，导入完自动退出）：
     UnrealEditor.exe <项目>/taptap.uproject -ExecutePythonScript="<项目>/Tools/import_art.py UI.Font --quit"

需要编辑器插件：Python Editor Script Plugin、Editor Scripting Utilities（已在 taptap.uproject 中启用）。
结果写在 Saved/Logs/taptap.log，搜索 [import_art]。
"""
import json
import os
import sys

import unreal


def project_dir() -> str:
    return unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())


def load_manifest():
    path = os.path.join(project_dir(), "Content", "Art", "ArtManifest.json")
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def make_task(entry, save):
    source = os.path.join(project_dir(), entry["source"])
    if not os.path.isfile(source):
        unreal.log_error(f"[import_art] 找不到源文件：{entry['source']}（{entry['key']}）")
        return None
    folder, name = entry["asset"].rsplit("/", 1)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", source)
    task.set_editor_property("destination_path", folder)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", save)
    return task


def configure_texture(asset_path: str):
    tex = unreal.EditorAssetLibrary.load_asset(asset_path)
    if not isinstance(tex, unreal.Texture2D):
        unreal.log_error(f"[import_art] 不是贴图：{asset_path}")
        return False
    # 2D UI 贴图的统一设置：不压缩的 UI 格式、不生成 mipmap、不流送
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    tex.set_editor_property("srgb", True)
    tex.set_editor_property("never_stream", True)
    unreal.EditorAssetLibrary.save_asset(asset_path, only_if_is_dirty=False)
    return True


def running_headless() -> bool:
    return "-run=pythonscript" in unreal.SystemLibrary.get_command_line().lower()


def main():
    args = sys.argv[1:]
    quit_after = "--quit" in args
    only = {a for a in args if not a.startswith("--")}
    manifest = load_manifest()
    textures = [e for e in manifest.get("textures", []) if not only or e["key"] in only]
    fonts = [e for e in manifest.get("fonts", []) if not only or e["key"] in only]
    if fonts and running_headless():
        unreal.log_warning("[import_art] 命令行无界面模式不能导入字体，已跳过：" + ", ".join(e["key"] for e in fonts))
        fonts = []

    tex_tasks = [(e, t) for e in textures if (t := make_task(e, save=False))]
    font_tasks = [(e, t) for e in fonts if (t := make_task(e, save=True))]  # 字体导入为 FontFace，无需额外设置

    # Interchange 导入完成后默认会同步内容浏览器；命令行无界面运行时没有内容浏览器会崩溃，先临时关掉
    sync_cvar = "Interchange.FeatureFlags.Import.SyncToBrowser"
    old_sync = unreal.SystemLibrary.get_console_variable_bool_value(sync_cvar)
    unreal.SystemLibrary.execute_console_command(None, f"{sync_cvar} 0")
    try:
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t for _, t in tex_tasks + font_tasks])
    finally:
        unreal.SystemLibrary.execute_console_command(None, f"{sync_cvar} {1 if old_sync else 0}")

    ok = 0
    for e, _ in tex_tasks:
        if configure_texture(e["asset"]):
            ok += 1
            unreal.log(f"[import_art] {e['key']} → {e['asset']}")
    for e, _ in font_tasks:
        asset = unreal.EditorAssetLibrary.load_asset(e["asset"])
        if asset:
            ok += 1
        unreal.log(f"[import_art] 字体 {e['key']} → {e['asset']}（{type(asset).__name__ if asset else '导入失败'}）")
    unreal.log(f"[import_art] 完成：{ok} / {len(textures) + len(fonts)}")
    if quit_after:
        unreal.SystemLibrary.quit_editor()


main()
