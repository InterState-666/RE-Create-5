"""Reference port of re-quickstart 2.0.5 text generation, used to validate the spec."""
import hashlib, os, sys
TPL = sys.argv[1]
W, H1U, RAIL, NP_BACK, NP_FRONT, FOLDED, MARGIN = 3770, 345, 155, 295, 90, 150, 25
SOCK_W, SOCK_H, TAPE, PH_W, PH_H = 95, 105, 'Tape_Horizontal_1frames', 300, 100
SOCK = 'Cable_Attachment_Audio_01_1frames'

def gen(long, man, med, short, pid, typ, u, version='1.0.0d1'):
    panels = ['front', 'back'] if typ == 'note_player' else ['front', 'back', 'folded_front', 'folded_back']
    def height(p): return H1U * u if p in ('front', 'back') else FOLDED
    def rail(p):
        return {'front': NP_FRONT if typ == 'note_player' else 0,
                'back': NP_BACK if typ == 'note_player' else RAIL,
                'folded_back': RAIL, 'folded_front': 0}[p]
    props = []  # dicts: motherboard, d2d{panel:str}, hd{panel:str}, rt[], texts[], images[]
    m = 10
    # device name
    d2d, hd = {}, {}
    for p in panels:
        x, y = MARGIN + rail(p) + m, MARGIN + m
        d2d[p] = f'{p}["DeviceName"] = {{ offset = {{ {x}, {y} }}, {{ path = "{TAPE}" }} }}'
        hd[p] = f'-- device name / tape\n{p}_widgets[#{p}_widgets + 1] = jbox.device_name {{\n  graphics = {{\n    node = "DeviceName",\n  }}\n}}'
    props.append(dict(mb='', d2d=d2d, hd=hd, rt=[], tx=[], img=[TAPE]))
    # placeholder
    x, y = W - PH_W - MARGIN, H1U * u - PH_H - MARGIN
    props.append(dict(mb='', d2d={'back': f'back["Placeholder"] = {{ offset = {{ {x}, {y} }}, {{ path = "Placeholder" }} }}'},
                      hd={'back': '-- placeholder\nback_widgets[#back_widgets + 1] = jbox.placeholder {\n  graphics = {\n    node = "Placeholder",\n  }\n}'},
                      rt=[], tx=[], img=['Placeholder']))
    routing = []
    cx, cy = W // 2, (H1U * u) // 2
    def sock(name, t, x, y):
        path = f'/audio_{t}s/{name}'
        off = f'offset = {{ {x}, {y} }}, ' if (x or y) else ''
        return dict(name=name, path=path,
                    mb=f'audio_{t}s["{name}"] = jbox.audio_{t} {{\n  ui_name = jbox.ui_text("{name} ui_name")\n}}',
                    d2d=f'back["{name}"] = {{ {off}{{ path = "{SOCK}" }} }}',
                    hd=f'--- {name} | audio {t} socket\nback_widgets[#back_widgets + 1] = jbox.audio_{t}_socket {{\n  graphics = {{\n    node = "{name}",\n  }},\n  socket = "{path}"\n}}')
    def pair(l, r):
        sp = '            '
        props.append(dict(
            mb=f'--------------------------------------------------------------------------\n-- stereo pair {l["name"]} / {r["name"]}{sp}\n--------------------------------------------------------------------------\n{l["mb"]}\n{r["mb"]}',
            d2d={'back': f'{l["d2d"]}{sp}\n{r["d2d"]}'}, hd={'back': f'{l["hd"]}{sp}\n{r["hd"]}'},
            rt=[l['path'] + '/connected', r['path'] + '/connected'],
            tx=[(f'{l["name"]} ui_name', f'TBD [{l["name"]} ui_name]'), (f'{r["name"]} ui_name', f'TBD [{r["name"]} ui_name]')],
            img=[SOCK, SOCK]))
        routing.append(f'jbox.add_stereo_audio_routing_pair {{\n  left = "{l["path"]}",\n  right = "{r["path"]}",\n}}')
        return (l, r)
    def target(pr): return f'jbox.add_stereo_audio_routing_target {{\n  signal_type = "normal",\n  left = "{pr[0]["path"]}",\n  right = "{pr[1]["path"]}",\n  auto_route_enable = true\n}}'
    if typ in ('studio_fx', 'creative_fx'):
        i = pair(sock('MainInLeft', 'input', cx - m - SOCK_W, cy - m - SOCK_H), sock('MainInRight', 'input', cx + m, cy - m - SOCK_H))
        o = pair(sock('MainOutLeft', 'output', cx - m - SOCK_W, cy + m), sock('MainOutRight', 'output', cx + m, cy + m))
        routing.append(f'jbox.add_stereo_effect_routing_hint {{\n  type = "true_stereo",\n  left_input = "{i[0]["path"]}",\n  right_input = "{i[1]["path"]}",\n  left_output = "{o[0]["path"]}",\n  right_output = "{o[1]["path"]}"\n}}')
        routing.append(target(o)); routing.append(target(i))
        routing.append(f'jbox.set_effect_auto_bypass_routing {{\n  {{\n    "{i[0]["path"]}",\n    "{o[0]["path"]}"\n  }},\n  {{\n    "{i[1]["path"]}",\n    "{o[1]["path"]}"\n  }}\n}}')
    elif typ == 'instrument':
        o = pair(sock('MainOutLeft', 'output', cx - m - SOCK_W, cy + m - SOCK_H // 2), sock('MainOutRight', 'output', cx + m, cy + m - SOCK_H // 2))
        routing.append(f'jbox.add_stereo_instrument_routing_hint {{\n  left_output = "{o[0]["path"]}",\n  right_output = "{o[1]["path"]}"\n}}')
        routing.append(target(o))
    imgs = []
    for p in props:
        for k in p['img']:
            if k not in imgs: imgs.append(k)
    keys = [f'Panel_{p}' for p in panels] + imgs
    instr = str(typ == 'instrument').lower()
    T = {
        're_sdk_version': '5.0.0', 'cmake_project_name': pid.split('.')[-1],
        'cmake_re_cpp_src_dir': '"${RE_PROJECT_ROOT_DIR}/src/cpp"',
        'cmake_re_sources_cpp': '\n'.join(f'    "${{RE_CPP_SRC_DIR}}/{f}"' for f in ['Device.h', 'Device.cpp', 'JukeboxExports.cpp']),
        'cmake_re_sources_2d': '\n'.join(f'    "${{RE_2D_SRC_DIR}}/{k}.png"' for k in keys),
        'options_re_mock_support_for_audio_file': 'OFF', 'options_extras': '',
        'info-long_name': long, 'info-medium_name': med, 'info-short_name': short, 'info-product_id': pid,
        'info-manufacturer': man, 'info-version_number': version, 'info-device_type': typ,
        'info-accepts_notes': instr, 'info-auto_create_track': instr, 'info-auto_create_note_lane': instr,
        'info-device_height_ru': str(u),
        'motherboard_def-properties': '\n\n'.join(p['mb'] for p in props if p['mb']),
        'motherboard_def-auto_routing': '\n\n'.join(routing),
        'realtime_controller-rt_input_setup': ',\n'.join(f'    "{r}"' for p in props for r in p['rt']),
        'texts-text_resources': ',\n'.join(f'    ["{k}"] = "{v}"' for p in props for k, v in p['tx']),
    }
    for pn in panels:
        T[f'device2D-{pn}_bg'] = f'Panel_{pn}'
        T[f'device2D-{pn}'] = '\n'.join(p['d2d'][pn] for p in props if p['d2d'].get(pn))
        T[f'hdgui2D-{pn}_widgets'] = '\n\n'.join(p['hd'][pn] for p in props if p['hd'].get(pn))
    T.update({'test_class_name': 'Device', 'test_includes': '#include <Device.h>',
              'tester_device_type': {'instrument': 'InstrumentTester', 'creative_fx': 'CreativeEffectTester', 'studio_fx': 'StudioEffectTester', 'helper': 'HelperTester', 'note_player': 'NotePlayerTester'}[typ],
              're-quickstart-version': '2.0.5',
              'reason-browser-section': {'instrument': 'Instruments', 'creative_fx': 'Effects', 'studio_fx': 'Effects', 'helper': 'Utilities', 'note_player': 'Players'}[typ]})
    out = {}
    for prefix in (f'skeletons/{typ}/', 'skeletons/common/'):
        base = os.path.join(TPL, prefix)
        if not os.path.isdir(base): continue
        for root, _, files in os.walk(base):
            for f in files:
                rel = os.path.relpath(os.path.join(root, f), base)
                if rel in out: continue
                c = open(os.path.join(root, f), encoding='utf-8').read()
                for k, v in T.items(): c = c.replace(f'[-{k}-]', v)
                out[rel] = c
    return out

if __name__ == '__main__':
    import json
    gold = json.load(open(sys.argv[2]))
    bad = 0
    for cfg, files in gold.items():
        typ, u = cfg.rsplit('_', 1)
        out = gen('Test Device Long Name', 'Acme Audio', 'Test Device', 'TestDev', 'com.acmeaudio.TestDev', typ, int(u))
        for path, spec in files.items():
            rel = path.split('/', 1)[1]
            if rel.endswith('.png'): continue
            b = out[rel].encode()
            h = hashlib.sha256(b).hexdigest()[:16] + f' {len(b)}'
            if h != spec: bad += 1; print('MISMATCH', cfg, rel, h, spec)
    print('mismatches:', bad)
