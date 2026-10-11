"""按 Content/Art/ArtManifest.json 把美术 PNG 批量导入 / 更新为 UE 贴图资源。

运行方式（二选一）：
  1. 编辑器里：菜单「工具 → 执行 Python 脚本」，选择本文件。
  2. 命令行（编辑器需关闭）：
     UnrealEditor-Cmd.exe <项目>/taptap.uproject -run=pythonscript -script="<项目>/Tools/import_art.py"

只导入某几项：在命令行 -script 参数里追加 key，例如
     -script="<项目>/Tools/import_art.py Common.Frame L1.Background"

需要编辑器插件：Python Editor Script Plugin、Editor Scripting Utilities（已在 taptap.uproject 中启用）。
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


def main():
    only = set(sys.argv[1:])
    manifest = load_manifest()
    entries = [e for e in manifest.get("textures", []) if not only or e["key"] in only]

    tasks = []
    for e in entries:
        source = os.path.join(project_dir(), e["source"])
        if not os.path.isfile(source):
            unreal.log_error(f"[import_art] 找不到源文件：{e['source']}（{e['key']}）")
            continue
        folder, name = e["asset"].rsplit("/", 1)
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", source)
        task.set_editor_property("destination_path", folder)
        task.set_editor_property("destination_name", name)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", False)
        tasks.append((e, task))

    # Interchange 导入完成后默认会同步内容浏览器；命令行无界面运行时没有内容浏览器会崩溃，先临时关掉
    sync_cvar = "Interchange.FeatureFlags.Import.SyncToBrowser"
    old_sync = unreal.SystemLibrary.get_console_variable_bool_value(sync_cvar)
    unreal.SystemLibrary.execute_console_command(None, f"{sync_cvar} 0")
    try:
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t for _, t in tasks])
    finally:
        unreal.SystemLibrary.execute_console_command(None, f"{sync_cvar} {1 if old_sync else 0}")

    ok = 0
    for e, _ in tasks:
        if configure_texture(e["asset"]):
            ok += 1
            unreal.log(f"[import_art] {e['key']} → {e['asset']}")
    unreal.log(f"[import_art] 完成：{ok} / {len(entries)}")


main()
