#!/usr/bin/env python3
"""Writes crates/ui/src/icons_data.rs from the `lucide-static` package (ISC). Usage: icons.py <package dir>"""
import re, sys, pathlib
import xml.etree.ElementTree as X
NAMES = """layers moon-star moon chevron-down chevron-right chevron-left chevron-up search monitor-cog monitor wifi wifi-off volume-2 volume-x volume-1
settings-2 sliders-horizontal notebook-pen plus circle circle-check sunrise sunset sun cloud-sun cloud cloud-rain cloud-snow cloud-lightning cloud-fog
languages globe check user palette users lock log-out power refresh-cw rotate-cw settings folder folder-open trash-2 activity arrow-up-right arrow-right arrow-left
arrow-up arrow-down layout-dashboard list-tree history rocket list cog zap radio network blocks hard-drive chart-pie gauge panel-left panel-right minus square x copy
cpu memory-stick gpu microchip leaf circle-stop octagon-x calendar calendar-days thermometer fan house images file-text image music film scissors clipboard pencil share
ellipsis arrow-down-wide-narrow grid-2x2 columns-3 layout-grid download circle-alert info eye file file-archive file-code file-spreadsheet file-image file-video file-music
pin pin-off maximize minimize app-window layout-panel-left panels-top-left external-link play pause skip-back skip-forward mic mic-off bluetooth sun-medium bell bell-off
search-x cloud-off server printer type keyboard save undo-2 folder-plus timer accessibility shield-check triangle-alert battery battery-charging terminal
camera alarm-clock coffee clipboard-list repeat
briefcase book-open heart graduation-cap lamp layers-2
clock message-circle code flower gamepad-2 calculator shopping-bag mail package bug database wrench star ban circle-play circle-pause table-2 mountain headphones""".split()
def n(v): return ("%.3f" % float(v)).rstrip("0").rstrip(".")
def d(e):
    t, g = e.tag.split("}")[-1], lambda k, o="0": float(e.get(k, o))
    if t == "path": # the first "m" of a path is absolute, which matters once paths are joined
        N = r"[-+]?(?:\d+\.?\d*|\.\d+)"
        m = re.match(rf"\s*m\s*({N})[\s,]*({N})(.*)", e.get("d"), re.S)
        if not m: return e.get("d")
        rest = m[3].strip()
        return f"M{m[1]} {m[2]}" + ("l" if re.match(r"[-+.\d]", rest) else "") + rest
    if t == "line": return f"M{n(g('x1'))} {n(g('y1'))}L{n(g('x2'))} {n(g('y2'))}"
    if t in ("polyline", "polygon"): return "M" + e.get("points") + ("Z" if t == "polygon" else "")
    if t in ("circle", "ellipse"):
        cx, cy, rx, ry = g("cx"), g("cy"), g("r" if t == "circle" else "rx"), g("r" if t == "circle" else "ry")
        return f"M{n(cx+rx)} {n(cy)}A{n(rx)} {n(ry)} 0 1 1 {n(cx-rx)} {n(cy)}A{n(rx)} {n(ry)} 0 1 1 {n(cx+rx)} {n(cy)}Z"
    if t == "rect":
        x, y, w, h = g("x"), g("y"), g("width"), g("height"); r = float(e.get("rx", e.get("ry", "0")))
        if not r: return f"M{n(x)} {n(y)}h{n(w)}v{n(h)}h{n(-w)}Z"
        a = f"a{n(r)} {n(r)} 0 0 1 "
        return f"M{n(x+r)} {n(y)}h{n(w-2*r)}{a}{n(r)} {n(r)}v{n(h-2*r)}{a}{n(-r)} {n(r)}h{n(2*r-w)}{a}{n(-r)} {n(-r)}v{n(2*r-h)}{a}{n(r)} {n(-r)}Z"
    raise SystemExit("unknown element " + t)
p = pathlib.Path(sys.argv[1]); out = []; miss = []
for name in sorted(set(NAMES)):
    f = p / "icons" / (name + ".svg")
    if not f.exists(): miss.append(name); continue
    out.append((name, "".join(re.sub(r"\s+", " ", d(e)) for e in X.parse(f).getroot())))
if miss: print("missing:", miss)
here = pathlib.Path(__file__).resolve().parent.parent
with open(here / "crates/ui/src/icons_data.rs", "w") as o:
    o.write("// Made by tools/icons.py from Lucide (https://lucide.dev), ISC License, see assets/LUCIDE-LICENSE. Do not edit.\n#[rustfmt::skip]\npub static ICONS: &[(&str, &str)] = &[\n")
    for a, b in out: o.write(f'    ("{a}", "{b}"),\n')
    o.write("];\n")
print(len(out), "icons")
