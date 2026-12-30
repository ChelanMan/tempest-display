from playwright.sync_api import sync_playwright
from PIL import Image; import io
cloud='<path d="M22 42 A12 12 0 0 1 22 18 A18 18 0 0 1 56 16 A13 13 0 0 1 58 42 Z"/>'
S=lambda d,w:f'<path d="{d}" fill="none" stroke="#fff" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round"/>'
I={ # name:(w,h,viewBox,svg)
'dial':(105,105,'0 0 84 84','<circle cx="42" cy="42" r="38" fill="none" stroke="#fff" stroke-width="4"/><path d="M42 4v10M42 70v10M4 42h10M70 42h10" stroke="#fff" stroke-width="4"/>'),
'needle':(105,105,'0 0 84 84','<path d="M42 14 L58 62 L42 52 L26 62 Z"/>'),
'up':(42,42,'-1 0 32 34',S('M15 32V4M4 15L15 4l11 11',6)),
'bolt':(120,138,'0 0 96 110','<path d="M58 0 L10 62 H42 L32 110 L86 42 H52 Z"/>'),
'sun':(100,80,'0 0 80 64','<circle cx="40" cy="32" r="14"/>'+S('M40 4v8M40 52v8M12 32h8M60 32h8M20.2 12.2l5.7 5.7M54.1 46.1l5.7 5.7M20.2 51.8l5.7-5.7M54.1 17.9l5.7-5.7',5)),
'cloud':(100,80,'0 0 80 64',cloud),
'snow':(100,80,'0 0 80 64','<circle cx="24" cy="54" r="4.5"/><circle cx="40" cy="58" r="4.5"/><circle cx="56" cy="54" r="4.5"/>'),
'rain':(100,80,'0 0 80 64',S('M27 49l-4 10M42 49l-4 10M57 49l-4 10',5)),
'storm':(100,80,'0 0 80 64','<path d="M43 44 L31 55 H39 L35 64 L50 52 H42 L47 44 Z"/>'),
'fog':(100,80,'0 0 80 64',S('M16 50h44M24 59h36',5)),
'wind':(100,80,'0 0 80 64',S('M10 24h38a8 8 0 1 0-8-8M10 36h52a8 8 0 1 1-8 8M10 48h26a6 6 0 1 1-6 6',5)),
# partly cloudy: the sun is cut away where the cloud (with a small gap) sits in front
'psun':(100,80,'0 0 80 64','<defs><mask id="m"><rect width="80" height="64" fill="#fff"/><g transform="translate(6 14)" fill="#000" stroke="#000" stroke-width="7">'+cloud+'</g></mask></defs><g mask="url(#m)"><circle cx="54" cy="22" r="11"/>'+S('M54 2v5M74 22h-5M39.9 7.9l3.5 3.5M68.1 7.9l-3.5 3.5M68.1 36.1l-3.5-3.5M34 22h5',4.5)+'</g>'),
'pcloud':(100,80,'0 0 80 64','<g transform="translate(6 14)">'+cloud+'</g>'),
}
c='#include "lvgl.h"\n';h='#pragma once\n#include "lvgl.h"\n'
with sync_playwright() as p:
    b=p.chromium.launch(); g=b.new_page(viewport={'width':200,'height':200})
    for n,(w,H,v,s) in I.items():
        g.set_content(f'<body style="margin:0;background:transparent"><svg width="{w}" height="{H}" viewBox="{v}" fill="#fff" style="display:block">{s}</svg>')
        a=Image.open(io.BytesIO(g.screenshot(omit_background=True,clip=dict(x=0,y=0,width=w,height=H)))).convert('RGBA').getchannel('A').tobytes()
        c+=f'static const uint8_t {n}_px[] = {{{",".join(map(str,a))}}};\nconst lv_image_dsc_t ic_{n} = {{.header = {{.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_A8, .w = {w}, .h = {H}, .stride = {w}}}, .data_size = {w*H}, .data = {n}_px}};\n'
        h+=f'extern const lv_image_dsc_t ic_{n};\n'
open('../main/icons.c','w').write(c);open('../main/icons.h','w').write(h)
