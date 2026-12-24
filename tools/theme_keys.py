"""The theme keys Kerosene reads, from src/ui.cpp, as data/themes/keys.json: one list for the game, the Workshop tool
(tools/workshop/kws.mjs reads it) and the website (its theme checker, src/data/theme-keys.json).

    python3 tools/theme_keys.py                 writes data/themes/keys.json
    python3 tools/theme_keys.py --site <dir>    ... and <dir>/src/data/theme-keys.json (the website's copy)
    python3 tools/theme_keys.py --check [--site <dir>]   exits 1 if either file isn't what ui.cpp says

Read from ui.cpp: the parts (kPartNames, kPartAliases), the properties (kPropNames), today's keys (legacyKeys and the
KEROSENE_THEME_COLORS / _SIZES tables) and the keys a later version draws (comingKey). Which parts and properties are
drawn now is listed here (DRAWN_PARTS, COMING_PROPS) and checked against ui.cpp's drawMenu.
"""
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# Parts drawn from their style in this version (all of them since the Themes Revamp's steps 2 to 4); a part listed in
# ui.cpp but not here would be read and not drawn.
DRAWN_PARTS = ['menu', 'banner', 'logo', 'title', 'crumb', 'panel', 'row', 'row_alt', 'select', 'indicator', 'heading',
               'disabled', 'arrow', 'toggle', 'toggle_on', 'toggle_off', 'slider', 'slider_fill', 'slider_knob', 'list',
               'badge', 'scrollbar', 'thumb', 'desc', 'footer', 'search', 'notify', 'backdrop']
COMING_PROPS = ['image_tint']
# What each property takes (the website's checker and kws use it to check values).
PROP_KIND = {
    'color': 'colour', 'top': 'colour', 'bottom': 'colour', 'left': 'colour', 'right': 'colour', 'alpha': 'unit',
    'image': 'image', 'image_fit': 'fit', 'image_opacity': 'unit', 'image_tint': 'colour', 'radius': 'radius',
    'border_color': 'colour', 'border_width': 'px64', 'shadow_color': 'colour', 'shadow_size': 'px200',
    'shadow_x': 'offset', 'shadow_y': 'offset', 'text': 'colour', 'text_shadow': 'colour', 'text_size': 'textsize',
    'case': 'case', 'height': 'height', 'width': 'px64', 'padding_x': 'padding', 'padding_y': 'padding',
    'visible': 'bool', 'font': 'font', 'align': 'align', 'margin': 'margin', 'size': 'px200', 'scale': 'scale',
    'text_offset': 'offset100',
}
# What each key for the whole theme takes.
GLOBAL_KIND = {
    'corner_radius': 'radius', 'select_style': 'selectstyle', 'indicator_side': 'side', 'font': 'font', 'text_align': 'align',
    'menu_x': 'place', 'menu_y': 'place', 'selection_speed': 'seconds', 'open_fade': 'seconds', 'sound_nav': 'sound',
    'sound_select': 'sound', 'sound_back': 'sound', 'sound_toggle': 'sound', 'sound_open': 'sound', 'sound_close': 'sound',
    'sound_error': 'sound', 'sound_volume': 'unit', 'import': 'theme',
    'animation_fps': 'fps', 'particles': 'particles', 'particle_image': 'image', 'particle_count': 'count',
    'particle_speed': 'speed', 'particle_size': 'psize', 'particle_color': 'colour', 'particle_area': 'area',
    'particle_direction': 'direction', 'font_headers': 'font', 'font_body': 'font', 'font_small': 'font',
}


def strings(block):
    return re.findall(r'"([^"]*)"', block)


def read():
    src = open(os.path.join(ROOT, 'src', 'ui.cpp'), encoding='utf-8').read()
    m = re.search(r'kPartNames\[PartCount\] = \{(.*?)\};', src, re.S)
    parts = strings(m.group(1))
    m = re.search(r'kPartAliases\[\] = \{(.*?)\};', src, re.S)
    aliases = dict(re.findall(r'\{"(\w+)", P(\w+)\}', m.group(1)))
    enum = re.search(r'enum Part : uint8_t \{(.*?)\};', src, re.S).group(1)
    names = [p.strip() for p in enum.replace('\n', ' ').split(',') if p.strip() and p.strip() != 'PartCount']
    aliases = {a: parts[names.index('P' + p)] for a, p in aliases.items()}
    m = re.search(r'kPropNames\[PropCount\] = \{(.*?)\};', src, re.S)
    props = strings(m.group(1))
    m = re.search(r'legacyKeys\(\) \{.*?std::set<std::string> k = \{(.*?)\};', src, re.S)
    keys = strings(m.group(1))
    for table in ('KEROSENE_THEME_COLORS', 'KEROSENE_THEME_SIZES'):
        m = re.search(r'#define ' + table + r'\(X\) \\(.*?)\n(?!\s)', src, re.S)
        keys += re.findall(r'X\(\w+, [^,]+, "(\w+)"\)', m.group(1))
    m = re.search(r'kComing\[\] = \{(.*?)\};', src, re.S)
    coming = strings(m.group(1)) if m else []  # 0.13.5 draws every key it reads: none to come
    m = re.search(r'kThemeWideKeys\[\] = \{(.*?)\};', src, re.S)
    wide = strings(m.group(1))
    if sorted(GLOBAL_KIND) != sorted(wide):
        sys.exit('tools/theme_keys.py: GLOBAL_KIND and ui.cpp kThemeWideKeys differ: %s' % sorted(set(GLOBAL_KIND) ^ set(wide)))
    if sorted(PROP_KIND) != sorted(props):
        sys.exit('tools/theme_keys.py: PROP_KIND and ui.cpp kPropNames differ: %s' % sorted(set(PROP_KIND) ^ set(props)))
    for p in DRAWN_PARTS:
        if p not in parts:
            sys.exit('tools/theme_keys.py: DRAWN_PARTS names %s, which ui.cpp has no more' % p)
    globals_ = wide
    legacy = sorted(set(keys) - set(globals_))
    return {
        'about': 'Kerosene theme keys, from src/ui.cpp by tools/theme_keys.py. A key is a part and a property '
                 '(select_radius), one of "keys" (today\'s), or one of "global".',
        'parts': parts,
        'aliases': aliases,
        'properties': props,
        'propertyKinds': PROP_KIND,
        'drawnParts': DRAWN_PARTS,
        'comingProperties': COMING_PROPS,
        'keys': legacy,
        'global': globals_,
        'globalKinds': GLOBAL_KIND,
        'comingKeys': coming,
    }


def main():
    args = sys.argv[1:]
    site = args[args.index('--site') + 1] if '--site' in args else None
    text = json.dumps(read(), indent=1) + '\n'
    targets = [os.path.join(ROOT, 'data', 'themes', 'keys.json')]
    if site:
        targets.append(os.path.join(site, 'src', 'data', 'theme-keys.json'))
    bad = 0
    for t in targets:
        if '--check' in args:
            have = open(t, encoding='utf-8').read() if os.path.exists(t) else ''
            if have != text:
                print('out of date:', t, '(run tools/theme_keys.py%s)' % (' --site ' + site if site else ''))
                bad += 1
        else:
            os.makedirs(os.path.dirname(t), exist_ok=True)
            with open(t, 'w', encoding='utf-8', newline='\n') as f:
                f.write(text)
            print('wrote', t)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
