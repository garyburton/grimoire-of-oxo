#!/usr/bin/env python3
"""Writes page.html: the browser app's own art laid out for the FM-1's 240 x 240 screen.

The scene SVG and the parchment noise are taken from reference/grimoire-of-oxo-48k.html. The top 240 x 240 of
page.html is the static background; the sprites sit below it, at SPRITES. Then capture.py and pack.py."""
import json
import re
from pathlib import Path

HERE = Path(__file__).resolve().parent
src = (HERE.parent.parent / "reference/grimoire-of-oxo-48k.html").read_text()

defs = re.search(r"<defs>.*?</defs>", src, re.S).group(0)
body = re.search(r"</defs>\s*(<g filter.*)</svg>\s*<div class=\"table\">", src, re.S).group(1)
noise = re.search(r'url\("(data:image/svg\+xml[^"]*)"\),var\(--paper\)', src).group(1)
flame = re.search(r'<g id="flame">.*?</g>', body, re.S).group(0)
scene = body.replace(flame, "")
# at 0.3 px a unit the strokes and the hatching need more weight to survive
defs = (defs.replace('width="6" height="6" patternUnits', 'width="9" height="9" patternUnits')
        .replace('<rect width="6" height="6"', '<rect width="9" height="9"')
        .replace('d="M0 0V6" stroke="#e8d6a8" stroke-width=".9"', 'd="M0 0V9" stroke="#e8d6a8" stroke-width="1.9"')
        .replace('scale="4"', 'scale="3"'))
scene = scene.replace('stroke-width="2.5"', 'stroke-width="3.3"')
flame_g = flame.replace('id="flame"', 'stroke="#2b1a0e" stroke-width="3" stroke-linejoin="round"')

# sprite boxes on the sheet, screen pixels: name: (x, y, w, h)
SPRITES = {
    "x": (0, 250, 20, 20), "o": (24, 250, 20, 20), "gold": (48, 250, 20, 20),
    "disc_r": (72, 250, 12, 12), "disc_y": (88, 250, 12, 12), "last": (104, 250, 16, 16),
    "flame": (124, 250, 18, 26), "flare": (148, 250, 18, 26),
}


def box(name, inner, style=""):
    x, y, w, h = SPRITES[name]
    return f'<div style="position:absolute;left:{x}px;top:{y}px;width:{w}px;height:{h}px;{style}">{inner}</div>'


def flame_svg(flare):
    # the box is screen x 111..129, y 53..77 (scene top 13, 0.3 px a unit)
    tr = 'transform="translate(400 196) scale(1.5 1.8) translate(-400 -196)"' if flare else ""
    return (f'<svg width="18" height="26" viewBox="370 {40 / .3} 60 {26 / .3}" style="display:block">'
            f'<g {tr}>{flame_g}</g></svg>')


mark = ('<div style="font:25px/20px \'Fell SC\';text-align:center;height:20px;color:{c};'
        '-webkit-text-stroke:.35px {c}">{t}</div>')
disc = ('<div style="margin:.75px;width:10.5px;height:10.5px;border-radius:50%;border:1px solid #2b1a0e;'
        'background:repeating-linear-gradient({a}deg,{c1} 0 1.6px,{c2} 1.6px 2.8px)"></div>')
sprites = "".join([
    box("x", mark.format(c="#8e1f12", t="X")),
    box("o", mark.format(c="#2b1a0e", t="O")),
    box("gold", '<div style="margin:0;width:20px;height:20px;background:#d9a441"></div>'),
    box("disc_r", disc.format(a=45, c1="#8e1f12", c2="#b33a22")),
    box("disc_y", disc.format(a=-45, c1="#c58a1c", c2="#e3b04a")),
    box("last", '<div style="margin:2.5px;width:11px;height:11px;border-radius:50%;'
                'box-shadow:0 0 0 1px #e8d6a8,0 0 0 2.2px #2b1a0e"></div>'),
    box("flame", flame_svg(False)),
    box("flare", flame_svg(True)),
])

nc = "".join('<i class="cell" style="background:#e8d6a8"></i>' for _ in range(9))
c4 = []
for row, note in zip(range(5, -1, -1), ["A", "G", "E", "D", "C", "A"]):
    c4.append(f'<span style="left:0;top:{(5 - row) * 11.6 + 1.5}px">{note}</span>')
    for col in range(7):
        c4.append(f'<i class="hole" data-i="{row * 7 + col}" style="left:{9 + col * 11.6}px;top:{(5 - row) * 11.6}px"></i>')
for col, rel in enumerate(["\u00bd", "1", "2", "3", "4", "6", "8"]):
    c4.append(f'<span style="left:{9 + col * 11.6}px;top:69px;width:10.6px;text-align:center">{rel}</span>')

grid = []
for t, (name, col) in enumerate([("Beep", "#8e1f12"), ("Snare", "#2b1a0e"), ("Kick", "#3f5a22"), ("Tune", "#5c2350")]):
    y = 205 + 7 * t
    grid.append(f'<b class="t" style="left:4px;top:{y - 1}px;color:{col};font:8px/8px \'Fell SC\'">{name}</b>')
    for s in range(16):
        x = 27 + 13 * s
        grid.append(f'<i style="position:absolute;left:{x}px;top:{y}px;width:12px;height:6px;box-sizing:border-box;'
                    f'border:.6px solid #2b1a0e90;border-left-width:{1.8 if s % 4 == 0 and s else .6}px"></i>')

html = f"""<!DOCTYPE html>
<meta charset="utf-8">
<style>
@font-face{{font-family:'Fell';src:url(fonts/IMFeENrm28P.ttf)}}
@font-face{{font-family:'Fell';font-style:italic;src:url(fonts/IMFeENit28P.ttf)}}
@font-face{{font-family:'Fell SC';src:url(fonts/IMFeENsc28P.ttf)}}
*{{margin:0;padding:0}}
html,body{{width:240px;height:310px;overflow:hidden;font-family:'Fell';color:#2b1a0e}}
.a{{position:absolute}}
.t{{position:absolute;font-weight:400;white-space:nowrap}}
.cell{{display:block;width:22px;height:22px}}
.hole{{position:absolute;width:10.6px;height:10.6px;box-sizing:border-box;border:1px solid #2b1a0e;border-radius:50%;background:#e8d6a8}}
#c4 span{{position:absolute;font:7px/8px 'Fell';-webkit-text-stroke:.15px}}
</style>
<div class="a" style="left:0;top:0;width:240px;height:240px;overflow:hidden;background:url(&quot;{noise}&quot;) 0 0/120px 120px,#e8d6a8">
 <div class="a" style="inset:0;box-shadow:inset 0 0 16px #6b4315"></div>
 <div class="a" style="left:1px;top:1px;width:236px;height:236px;border:1px solid #2b1a0e"></div>
 <div class="t" style="left:0;width:240px;top:2px;text-align:center;color:#8e1f12;font:16px/16px 'Fell SC';-webkit-text-stroke:.2px #8e1f12">The Grimoire of OXO-48K</div>
 <svg class="a" style="left:0;top:13px" width="240" height="90" viewBox="0 0 800 300">{defs}{scene}</svg>
 <div class="a" style="left:4px;top:101px;width:232px;height:79px;box-sizing:border-box;border:1.5px solid #2b1a0e;border-radius:1.5px;
   background:repeating-linear-gradient(178deg,transparent 0 4px,#2b1a0e38 4px 4.7px,transparent 4.7px 10px),#c9a564"></div>
 <div class="a" style="left:4px;top:180px;width:232px;height:2px;background:#8a6730;border-bottom:1px solid #2b1a0e"></div>
 <i class="a" style="left:8px;top:183px;width:4px;height:8px;border:1px solid #2b1a0e;background:#a98346"></i>
 <i class="a" style="left:226px;top:183px;width:4px;height:8px;border:1px solid #2b1a0e;background:#a98346"></i>
 <div class="a" id="nc" style="left:13px;top:106px;display:grid;grid-template-columns:repeat(3,22px);gap:1.4px;background:#2b1a0e;transform:rotate(-1.5deg)">{nc}</div>
 <div class="a" id="c4" style="left:131px;top:102px;width:90px;height:76px;transform:rotate(1deg)">{''.join(c4)}</div>
 <div class="a" style="left:5px;top:193.5px;width:230px;height:9.5px;border-top:.7px solid #2b1a0e;border-bottom:.7px solid #2b1a0e"></div>
 {''.join(grid)}
 <div class="a" style="left:4px;top:232px;width:232px;height:5.4px;border-top:.6px solid #2b1a0e60;border-bottom:.6px solid #2b1a0e60"></div>
</div>
<div class="a" style="left:0;top:248px;width:240px;height:30px;background:#fff"></div>
<div class="a" style="left:0;top:278px;width:240px;height:30px;background:#000"></div>
<div id="sprites">{sprites}</div>
<div class="a" style="left:0;top:30px">{sprites}</div>
<script>
const mid = e => {{ const r = e.getBoundingClientRect(); return [Math.round(r.x + r.width / 2), Math.round(r.y + r.height / 2)]; }};
window.layout = () => ({{
  cells: [...document.querySelectorAll('.cell')].map(mid),
  holes: [...document.querySelectorAll('.hole')].sort((a, b) => a.dataset.i - b.dataset.i).map(mid),
  sprites: {json.dumps(SPRITES)}
}});
</script>
"""
(HERE / "page.html").write_text(html)
print("page.html", len(html))
