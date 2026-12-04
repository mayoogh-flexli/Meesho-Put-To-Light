"""Turn PTL-RAIL.kicad_pcb into a blueprint-style SVG for the web test station.

Every footprint becomes <g class="fp KIND" data-ref="REF"> holding its outline (courtyard bounding box),
its pads and, for the main parts, its reference. The page highlights parts by data-ref.
Coordinates stay in board millimetres, so the page can place overlays (IR beams, loopback wires) in mm too.
"""
import math, re

BOARD_LAYER_TAGS = ("Edge.Cuts",)


def _parse(src):
    toks = re.findall(r'\(|\)|"(?:\\.|[^"\\])*"|[^\s()]+', src)
    pos = 0

    def rd():
        nonlocal pos
        t = toks[pos]; pos += 1
        if t == "(":
            out = []
            while toks[pos] != ")":
                out.append(rd())
            pos += 1
            return out
        return t[1:-1] if t.startswith('"') else t
    return rd()


def _all(node, key):
    return [x for x in node if isinstance(x, list) and x and x[0] == key]


def _one(node, key):
    r = _all(node, key)
    return r[0] if r else None


def kind_of(ref, val):
    p = re.match(r"[A-Z]+", ref).group(0)
    if p == "H": return "hole"
    if p == "TP": return "tp"
    if p == "D" and "IR" in val: return "ir"
    if p == "D" and "WS2812" in val: return "rgb"
    if p == "U" and "TSOP" in val: return "tsop"
    if p == "U": return "ic"
    if p == "SW": return "sw"
    if p == "J": return "conn"
    if p in ("R", "C"): return "passive"
    if p == "Q": return "fet"
    return "misc"


def extract(pcb_path):
    T = _parse(open(pcb_path, encoding="utf-8").read())
    fps = []
    for fp in _all(T, "footprint"):
        at = _one(fp, "at"); X, Y = float(at[1]), float(at[2]); R = float(at[3]) if len(at) > 3 else 0.0
        layer = _one(fp, "layer")[1]
        props = {p[1]: p[2] for p in _all(fp, "property")}
        ref, val = props.get("Reference", "?"), props.get("Value", "")

        def tr(x, y):
            a = math.radians(-R)
            return X + x * math.cos(a) - y * math.sin(a), Y + x * math.sin(a) + y * math.cos(a)

        crt, fab = [], []
        for k in ("fp_line", "fp_rect", "fp_poly", "fp_circle", "fp_arc"):
            for e in _all(fp, k):
                ly = _one(e, "layer")[1]
                bucket = crt if "CrtYd" in ly else fab if "Fab" in ly else None
                if bucket is None: continue
                pts = []
                if k == "fp_circle":
                    c, en = _one(e, "center"), _one(e, "end")
                    cx, cy = float(c[1]), float(c[2]); r = math.hypot(float(en[1]) - cx, float(en[2]) - cy)
                    pts = [(cx - r, cy - r), (cx + r, cy + r), (cx - r, cy + r), (cx + r, cy - r)]
                else:
                    for kk in ("start", "end", "mid"):
                        q = _one(e, kk)
                        if q: pts.append((float(q[1]), float(q[2])))
                    pl = _one(e, "pts")
                    if pl: pts += [(float(q[1]), float(q[2])) for q in _all(pl, "xy")]
                    if k == "fp_rect":
                        (x1, y1), (x2, y2) = pts[:2]; pts = [(x1, y1), (x2, y1), (x2, y2), (x1, y2)]
                bucket += [tr(*p) for p in pts]
        pads = []
        for p in _all(fp, "pad"):
            pa, sz = _one(p, "at"), _one(p, "size")
            if sz is None: continue
            cx, cy = tr(float(pa[1]), float(pa[2]))
            pads.append(dict(num=p[1], x=cx, y=cy, w=float(sz[1]), h=float(sz[2]),
                             rot=float(pa[3]) if len(pa) > 3 else 0.0, shape=p[3]))
        pts = fab or crt or [(q["x"], q["y"]) for q in pads]   # fab = body outline; courtyard as fallback
        if not pts: continue
        xs, ys = [q[0] for q in pts], [q[1] for q in pts]
        fps.append(dict(ref=ref, val=val, layer=layer, x=X, y=Y, rot=R, kind=kind_of(ref, val),
                        bb=[min(xs), min(ys), max(xs), max(ys)], pads=pads))
    edge = []
    for k in ("gr_line", "gr_arc", "gr_rect", "gr_circle"):
        for e in _all(T, k):
            if _one(e, "layer")[1] != "Edge.Cuts": continue
            d = {"k": k}
            for kk in ("start", "end", "mid", "center"):
                q = _one(e, kk)
                if q: d[kk] = (float(q[1]), float(q[2]))
            edge.append(d)
    return fps, edge


def _f(v):
    return f"{v:.2f}".rstrip("0").rstrip(".")


def _arc_path(s, m, e):
    # circle through three points -> SVG arc
    (x1, y1), (x2, y2), (x3, y3) = s, m, e
    d = 2 * (x1 * (y2 - y3) + x2 * (y3 - y1) + x3 * (y1 - y2))
    ux = ((x1**2 + y1**2) * (y2 - y3) + (x2**2 + y2**2) * (y3 - y1) + (x3**2 + y3**2) * (y1 - y2)) / d
    uy = ((x1**2 + y1**2) * (x3 - x2) + (x2**2 + y2**2) * (x1 - x3) + (x3**2 + y3**2) * (x2 - x1)) / d
    r = math.hypot(x1 - ux, y1 - uy)
    cross = (x2 - x1) * (y3 - y1) - (y2 - y1) * (x3 - x1)
    sweep = 1 if cross > 0 else 0
    return f"M{_f(x1)} {_f(y1)} A{_f(r)} {_f(r)} 0 0 {sweep} {_f(x3)} {_f(y3)}"


LABELLED = {"ir", "tsop", "rgb", "ic", "sw", "conn", "tp", "fet"}


def build(pcb_path, margin_top=13.0, margin_bottom=8.0, margin_x=3.0):
    fps, edge = extract(pcb_path)
    pts = [p for e in edge for k in ("start", "end", "mid") if k in e for p in [e[k]]]
    bx0, by0 = min(p[0] for p in pts), min(p[1] for p in pts)
    bx1, by1 = max(p[0] for p in pts), max(p[1] for p in pts)
    vb = (bx0 - margin_x, by0 - margin_top, (bx1 - bx0) + 2 * margin_x, (by1 - by0) + margin_top + margin_bottom)

    out = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{_f(vb[0])} {_f(vb[1])} {_f(vb[2])} {_f(vb[3])}" '
           f'class="pcb" role="img" aria-label="PTL-RAIL rev A board">']
    out.append('<defs>'
               f'<pattern id="g1" width="1" height="1" patternUnits="userSpaceOnUse"><path d="M1 0H0V1" class="grid1"/></pattern>'
               f'<pattern id="g10" x="{_f(bx0)}" y="{_f(by0)}" width="10" height="10" patternUnits="userSpaceOnUse">'
               '<rect width="10" height="10" fill="url(#g1)"/><path d="M10 0H0V10" class="grid10"/></pattern>'
               '<filter id="glow" x="-3" y="-3" width="7" height="7"><feGaussianBlur stdDeviation="1.4"/></filter>'
               '<radialGradient id="irbeam" cx="0.5" cy="1" r="1"><stop offset="0" stop-color="var(--ir)" stop-opacity=".85"/>'
               '<stop offset="1" stop-color="var(--ir)" stop-opacity="0"/></radialGradient>'
               '</defs>')
    out.append(f'<rect x="{_f(vb[0])}" y="{_f(vb[1])}" width="{_f(vb[2])}" height="{_f(vb[3])}" class="bp-bg"/>')
    out.append(f'<rect x="{_f(vb[0])}" y="{_f(vb[1])}" width="{_f(vb[2])}" height="{_f(vb[3])}" fill="url(#g10)"/>')

    # board outline: lines + arcs joined into one path where possible, cut-outs separately
    d = []
    for e in edge:
        if e["k"] == "gr_line":
            d.append(f'M{_f(e["start"][0])} {_f(e["start"][1])}L{_f(e["end"][0])} {_f(e["end"][1])}')
        elif e["k"] == "gr_arc":
            d.append(_arc_path(e["start"], e["mid"], e["end"]))
    # filled board under the outline (the outline has 4 mm corner radii)
    out.append(f'<rect x="{_f(bx0)}" y="{_f(by0)}" width="{_f(bx1 - bx0)}" height="{_f(by1 - by0)}" rx="4" class="board"/>')
    out.append(f'<path d="{"".join(d)}" class="edge"/>')
    for e in edge:
        if e["k"] == "gr_rect":
            (x1, y1), (x2, y2) = e["start"], e["end"]
            out.append(f'<rect x="{_f(min(x1, x2))}" y="{_f(min(y1, y2))}" width="{_f(abs(x2 - x1))}" height="{_f(abs(y2 - y1))}" rx=".6" class="slot"/>')
    out.append('<g id="pcb-under"></g>')

    parts = {}
    for fp in sorted(fps, key=lambda q: (q["kind"] != "hole", q["layer"] != "B.Cu")):
        x0, y0, x1, y1 = fp["bb"]
        y0 = max(y0, by0); y1 = min(y1, by1)          # ESP32 antenna keep-out sticks out of the board
        cls = f'fp {fp["kind"]}' + (" bot" if fp["layer"].startswith("B.") else "")
        g = [f'<g class="{cls}" data-ref="{fp["ref"]}"><title>{fp["ref"]} {fp["val"]}{" (bottom side)" if "bot" in cls else ""}</title>']
        if fp["kind"] == "hole":
            r = (x1 - x0) / 2
            g.append(f'<circle cx="{_f(fp["x"])}" cy="{_f(fp["y"])}" r="{_f(r)}" class="ring"/>'
                     f'<circle cx="{_f(fp["x"])}" cy="{_f(fp["y"])}" r="{_f(min(1.6, r * .5))}" class="drill"/>')
        else:
            g.append(f'<rect x="{_f(x0)}" y="{_f(y0)}" width="{_f(x1 - x0)}" height="{_f(y1 - y0)}" rx=".5" class="body"/>')
            for p in fp["pads"]:
                w, h = p["w"], p["h"]
                if p["shape"] == "circle":
                    g.append(f'<circle cx="{_f(p["x"])}" cy="{_f(p["y"])}" r="{_f(w / 2)}" class="pad"/>')
                else:
                    g.append(f'<rect x="{_f(p["x"] - w / 2)}" y="{_f(p["y"] - h / 2)}" width="{_f(w)}" height="{_f(h)}" class="pad" '
                             f'transform="rotate({_f(-p["rot"])} {_f(p["x"])} {_f(p["y"])})"/>')
            if fp["kind"] in LABELLED:
                fs = 1.6 if fp["kind"] == "tp" else 2.1
                cx = (x0 + x1) / 2
                ly = y0 - 0.6 if fp["kind"] in ("ir",) else y1 + fs + 0.1 if y1 + fs + 0.3 < by1 else y0 - 0.6
                if fp["kind"] in ("tsop",): ly = y0 - 0.6
                g.append(f'<text x="{_f(cx)}" y="{_f(ly)}" class="lbl" font-size="{fs}">{fp["ref"]}</text>')
        g.append("</g>")
        out.append("".join(g))
        parts[fp["ref"]] = dict(bb=[round(x0, 2), round(y0, 2), round(x1, 2), round(y1, 2)], kind=fp["kind"],
                                val=fp["val"], bot=fp["layer"].startswith("B."),
                                pads={p["num"]: [round(p["x"], 2), round(p["y"], 2)] for p in fp["pads"]})
    out.append('<g id="pcb-over"></g>')
    out.append(f'<text x="{_f(bx0 + 2)}" y="{_f(by1 + margin_bottom - 2)}" class="note">PTL-RAIL rev A · 400 × 40 mm · from PTL-RAIL.kicad_pcb · dashed = bottom side</text>')
    out.append("</svg>")
    return "".join(out), dict(board=[bx0, by0, bx1, by1], parts=parts)


if __name__ == "__main__":
    import sys
    svg, meta = build(sys.argv[1])
    open(sys.argv[2], "w").write(svg)
    print(len(svg), "bytes,", len(meta["parts"]), "parts")
