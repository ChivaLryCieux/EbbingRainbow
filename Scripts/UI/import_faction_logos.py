"""势力 Logo 导入: Content/UI/Textures/Source/Factions/*.png -> /Game/UI/Textures/T_UI_Faction_* (+ T_UI_Icon_AI)

用法 (确保 UnrealEditor 已开启):
    python Scripts/UI/import_faction_logos.py
    # 或使用引擎 Python:
    # & "$env:UE_ROOT/Engine/Binaries/ThirdParty/Python3/Win64/python.exe" Scripts/UI/import_faction_logos.py

源图为带透明通道的 PNG (~500px), 直接导入不缩放 —— UI 显示尺寸 18~34px, 保留余量给大尺寸用途。
导入设置沿用项目 UI 纹理惯例: TEXTUREGROUP_UI + TC_DEFAULT + sRGB + NeverStream。
"""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "Common"))
from _project_paths import ensure_steeragents, proj_posix

ensure_steeragents()

from steeragents.console import exec_py
from steeragents.toolsets import connect

SRC_DIR = proj_posix("Content", "UI", "Textures", "Source", "Factions")
DEST = '/Game/UI/Textures'

# (源文件, 导入资产名)
LOGOS = [
    ('iris.png',     'T_UI_Faction_Iris'),
    ('empire.png',   'T_UI_Faction_Empire'),
    ('rebel.png',    'T_UI_Faction_Rebels'),
    ('autonomy.png', 'T_UI_Faction_Dominion'),
    ('ai.png',       'T_UI_Icon_AI'),
]


def main():
    m = connect()
    items = ', '.join(f'({src!r}, {name!r})' for src, name in LOGOS)
    out = exec_py(m, f"""
import os, unreal
EAL = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
src_dir = {SRC_DIR!r}
dest = {DEST!r}
if not EAL.does_directory_exist(dest):
    EAL.make_directory(dest)
for src_name, asset_name in [{items}]:
    src = src_dir + '/' + src_name
    if not os.path.isfile(src):
        raise RuntimeError('missing: ' + src)
    task = unreal.AssetImportTask()
    task.set_editor_property('filename', src)
    task.set_editor_property('destination_path', dest)
    task.set_editor_property('destination_name', asset_name)
    task.set_editor_property('automated', True)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('save', True)
    tools.import_asset_tasks([task])
    tex = EAL.load_asset(dest + '/' + asset_name)
    if not tex:
        raise RuntimeError('import failed: ' + asset_name)
    tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
    tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_DEFAULT)
    tex.set_editor_property('srgb', True)
    tex.set_editor_property('never_stream', True)
    EAL.save_asset(dest + '/' + asset_name, False)
    print('  imported:', tex.get_path_name())
print('ALL LOGOS IMPORTED')
""", timeout=180)
    print(out.rstrip())
    if 'Traceback (most recent call last)' in out:
        raise RuntimeError('Editor Python failed')


if __name__ == '__main__':
    main()
