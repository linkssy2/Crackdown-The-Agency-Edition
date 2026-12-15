"""Reapply native PC menus to the supplied Free-For-All XUI package, outside the mounted pack."""
import argparse
import hashlib
from pathlib import Path
import sys

sys.dont_write_bytecode = True
import build_native_options as recipe
from xui_format import edit, xzp

SOURCE_SHA256 = '66f67cd7b0803d67dd05d578babe0abbe143e1c4aab7355ed381980d7aa5d9bf'
OUTPUT_SHA256 = '05894bfcb9c686c88508eaf2ab30b5e3b02ace9ea4e8dd156d5f6f87dfb4c690'
OUTPUT = recipe.ROOT / 'out/menus/tu6-options/Scene_CommonDLC.xzp'


def build(original, assets=recipe.ROOT / 'assets'):
    if len(original) != 15807551 or hashlib.sha256(original).hexdigest() != SOURCE_SHA256:
        raise ValueError('unsupported Free-For-All Scene_CommonDLC.xzp size/SHA256')
    name = 'XUIFrontEnd/Scene.xzp'
    disc = (assets / name).read_bytes()
    if hashlib.sha256(disc).hexdigest() != recipe.SOURCES[name]['sha256']:
        raise ValueError('unsupported disc menu SHA256')
    templates = recipe.scene_templates(disc)
    before = xzp.parse(original)
    # DLC overrides these three disc resources. Keep its additional controls and styles.
    changed = {
        'controllerOptions.xur': recipe.controls_scene(xzp.get(before, 'controllerOptions.xur'), *templates),
        'skin_default.xur': recipe.controls_list_style(xzp.get(before, 'skin_default.xur')),
        'menuHud_3.xur': recipe.root_menu(xzp.get(before, 'menuHud_3.xur')),
    }
    output = xzp.build((e.name, changed.get(e.name, e.data)) for e in before)
    after = xzp.parse(output)
    if ([e.name for e in before] != [e.name for e in after] or
            {a.name for a, b in zip(before, after) if a.data != b.data} != changed.keys()):
        raise ValueError('unexpected DLC entry changes')
    if hashlib.sha256(output).hexdigest() != OUTPUT_SHA256:
        raise ValueError('unexpected TU6 PC menu SHA256')

    controls = edit.Editor.parse(xzp.get(after, 'controllerOptions.xur'))
    control = controls.find('controllerOptions/pcControlsList')
    if edit.property_value(control, 'ItemsText').count('\r\n') != 29:
        raise ValueError('wrong Controls row count')
    style = edit.property_value(control, 'Visual')
    edit.Editor.parse(xzp.get(after, 'skin_default.xur')).find(style + '/control_ListItem')
    if edit.property_value(controls.find('controllerOptions'), 'DefaultFocus') != 'pcControlsList':
        raise ValueError('wrong Controls focus')
    for node in ('vibration', 'invert', 'layout', 'XuiTabScene1'):
        if edit.property_value(controls.find('controllerOptions/' + node), 'Show'):
            raise ValueError('legacy controller diagram still visible')
    menu = edit.Editor.parse(xzp.get(after, 'menuHud_3.xur'))
    for key, text in recipe.ROOT_LABELS.items():
        if edit.property_value(menu.find('Menu/Menu/Tab1/' + key), 'Text') != text:
            raise ValueError('wrong Options label')
    return output


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path, help='Free-For-All Pack/XUIFrontEnd/Scene_CommonDLC.xzp')
    source = parser.parse_args().source.resolve(strict=True)
    if OUTPUT.resolve() == source or not OUTPUT.resolve().is_relative_to((recipe.ROOT / 'out/menus').resolve()):
        parser.error('unsafe private output path')
    original = source.read_bytes()
    result = build(original)
    recipe.write_file(OUTPUT, result)
    if OUTPUT.read_bytes() != result or source.read_bytes() != original:
        raise ValueError('private menu write or original file verification failed')
    print(f'PASS 3 native menus updated, 228 DLC entries unchanged, {len(result)} bytes, SHA256 {OUTPUT_SHA256}')


if __name__ == '__main__':
    main()
