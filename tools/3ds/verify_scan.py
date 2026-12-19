# tools/3ds/verify_scan.py
# Text-only pixel verifier for the 3DS test game (NEVER read captures into the
# agent context). Same-frame landmark auto-calibration; refuses ambiguous frames.
#
#   python tools/3ds/verify_scan.py capture.png            # calib + status + step B/C/D regression
#   python tools/3ds/verify_scan.py capture.png --calib    # calibration only
#
# Landmarks (see Engram #547): status bar top edge = game y230, first all-black
# chrome row below the (red sliver) = game y240; red column start = game x0,
# blue column end = game x400. Vertical sy DRIFTS between boots -- always
# re-solve; never hardcode.

import sys
from PIL import Image

# --- color classes (tolerant to the green/blue pulse dimming) ---------------
def classify(rgb):
    r, g, b = rgb
    if r > 200 and g < 90 and b < 90: return 'R'          # red
    if r < 90 and g > 200 and b < 90: return 'G'          # lime/green bright
    if r < 90 and 60 < g < 160 and b < 90: return 'g'     # green mid-pulse
    if r < 90 and g < 90 and b > 200: return 'B'          # blue bright
    if r < 90 and g < 90 and 60 < b < 200: return 'b'     # blue mid-pulse / 50% alpha black over blue
    if r > 200 and g > 200 and b > 200: return 'W'        # white
    if r < 90 and g > 200 and b > 200: return 'C'         # cyan frame
    if r > 200 and g < 90 and b > 200: return 'M'         # magenta (script dead)
    if r > 200 and g > 200 and b < 90: return 'Y'         # yellow (E-2 z probes)
    if r > 200 and 90 < g < 220 and b < 90: return 'O'    # orange (E-2 probes)
    if r < 60 and g < 60 and b < 60: return 'K'           # black
    return '?'

BG_OK = set('RGgBbWCMOY?')  # anything that is not window chrome

def is_lime(rgb):  return rgb == (127, 255, 0)   # Color(0.5,1,0) churn-alive, exact after passthrough

class Calib:
    def __init__(self, px, W, ox, oy, sx, sy, status):
        self.px, self.W, self.ox, self.oy, self.sx, self.sy, self.status = px, W, ox, oy, sx, sy, status
    def x(self, gx): return int(round(self.ox + gx * self.sx))
    def y(self, gy): return int(round(self.oy + gy * self.sy))
    def sample(self, gx, gy): return self.px[self.x(gx), self.y(gy)]
    def cls(self, gx, gy): return classify(self.sample(gx, gy))
    def row(self, gy, gx0, gx1): return ''.join(self.cls(gx, gy) for gx in range(gx0, gx1))

def calibrate(img):
    W, H = img.size
    px = img.load()
    # -- vertical: walk a column inside the red column (game x~65) later, but
    # for now use the leftmost 1/4 of the bright content band (x picked after
    # horizontal solve). Two-pass: horizontal from a mid row, vertical from a
    # column solved right after.
    # pass A: horizontal on several rows; take red-run start & blue-run end of
    # the row with the widest total red+blue span (avoids pulse-dropout rows).
    best = None
    for sy_guess_row in range(60, H - 60, 7):
        x = 0
        runs = []
        while x < W:
            c = classify(px[x, sy_guess_row]); n = 1
            while x + n < W and classify(px[x + n, sy_guess_row]) == c: n += 1
            if n > 20: runs.append((x, n, c))
            x += n
        reds = [r for r in runs if r[2] == 'R']
        blues = [r for r in runs if r[2] in 'Bb']
        if reds and blues:
            span = (blues[-1][0] + blues[-1][1]) - reds[0][0]
            if best is None or span > best[0]:
                best = (span, reds[0][0], blues[-1][0] + blues[-1][1])
    if not best or best[0] < 300:
        sys.exit('CALIB FAIL: horizontal landmarks (red x0 / blue x400) not found')
    ox, x400 = best[1], best[2]
    sx = (x400 - ox) / 400.0
    # pass B: vertical on column game x=65 (inside red column & status bar).
    xc = int(round(ox + 65 * sx))
    col = [(y, px[xc, y]) for y in range(0, H)]
    lime = [y for (y, c) in col if is_lime(c)]
    if lime:
        status_top, status_bot = lime[0], lime[-1]
        # bottom landmark: the red sliver (game y238..240) directly under the
        # status bar; its last red row = game y240. Window chrome/gap position
        # varies between boots (console screen may adjoin) - do NOT use it.
        sliver_end = None
        y = status_bot + 1
        reds = 0
        while y < min(status_bot + 9, H):
            if classify(px[xc, y]) == 'R':
                reds += 1; sliver_end = y
            elif reds:
                break
            y += 1
        if sliver_end is None or reds < 1:
            # fallback: bar height only (8 game rows)
            sy = (status_bot + 1 - status_top) / 8.0
        else:
            sy = (sliver_end + 1 - status_top) / 10.0   # y230..y240 span
        oy = status_top - 230 * sy
        status = 'churning(lime)'
    else:
        # fallback: first/last non-black rows of the column (game y0..y240)
        nb = [y for (y, c) in col if classify(c) != 'K']
        if len(nb) < 100:
            sys.exit('CALIB FAIL: neither status bar nor screen column found')
        oy, bottom = nb[0], nb[-1] + 1
        sy = (bottom - oy) / 240.0
        st = classify(px[xc, int(round(oy + 234 * sy))])
        status = {'M': 'DEAD SCRIPT (magenta)', 'O': 'churn load failed (orange)',
                  'W': 'stepC ok (white)', 'R': 'no status bar visible?'}.get(st, st)
    if abs(sy - 1.10) > 0.10 or abs(sx - 1.1125) > 0.05:
        sys.exit(f'CALIB FAIL: implausible sx={sx:.4f} sy={sy:.4f}')
    return Calib(px, W, ox, oy, sx, sy, status)

# --- Step B/C/D regression asserts (game px) --------------------------------
def spans(c, gy, gx0, gx1, *expects):
    """expects: (class, min_len). Walks the row, returns (ok, detail)."""
    runs, x = [], gx0
    while x < gx1:
        cl = c.cls(x, gy); n = 1
        while x + n < gx1 and c.cls(x + n, gy) == cl: n += 1
        if cl not in 'K': runs.append((x, n, cl))
        x += n
    return runs

def check(name, ok):
    print(('PASS  ' if ok else 'FAIL  ') + name)
    return ok

def step_d_regress(c):
    ok = True
    # Strip A: red|lime @ x285..327 y196..208 (rows 199-205)
    r = c.row(202, 283, 331)
    ok &= check('D stripA red|lime @285..327', 'R' * 15 in r and 'G' * 12 in r and r.index('R') < r.index('G'))
    # Strip B: flipped lime|red @ x340..382
    r = c.row(218, 338, 386)
    iG, iR = r.find('G'), r.find('R')
    ok &= check('D stripB FLIP_H lime|red @340..382', 0 <= iG < iR and 'G' * 12 in r and 'R' * 15 in r)
    # Atlas crops
    ok &= check('D AtlasRed 18px @145..163', 'R' * 14 in c.row(29, 143, 167))
    ok &= check('D AtlasLime 17px @30..47',  'G' * 14 in c.row(130, 28, 50))
    rv = c.row(213, 148, 164); rw = c.row(222, 148, 164)
    ok &= check('D AtlasVBend RED-over-BLUE (no Y flip)', 'R' * 8 in rv and 'B' * 8 in rw)
    rw = c.row(50, 283, 347)
    ok &= check('D AtlasWhite 60px @285..345', 'W' * 50 in rw)
    # churn sprite full marker over blue: TL red quadrant row (300,132)->(306..331 R)
    rw = c.row(140, 300, 362)
    ok &= check('C churn marker quad on screen', rw.count('R') > 5 and rw.count('G') > 5)
    return ok

def step_e1(c):
    ok = True
    # Clip test: cyan clipper (150,140,90x50) w/ child bleed (130,126)-(260,204).
    # With E-1 scissor, cyan must fill exactly the clipper and never bleed.
    # best row in the band above the inner-clip zone (±2px calibration
    # wobble; inner orange may reach y149 there)
    fill = max(c.row(gy, 152, 238).count('C') for gy in (143, 145, 146, 147, 148))
    ok &= check('E1 cyan fills clipper (best of rows 143..148)', fill > 70)
    ok &= check('E1 no bleed LEFT (x132..148 @y165)', 'C' not in c.row(165, 132, 149))
    ok &= check('E1 no bleed RIGHT (x242..258 @y165)', 'C' not in c.row(165, 242, 259))
    ok &= check('E1 no bleed ABOVE (y128..138 @x160..230)', 'C' not in c.row(133, 160, 231))
    ok &= check('E1 no bleed BELOW (y192..202 @x160..230)', 'C' not in c.row(197, 160, 231))
    # No scissor leak onto later unclipped items: red strip must still reach
    # x0 (first-drawn, but proves clip state off at pass start), and the
    # status bar lime row is drawn after all scene items.
    ok &= check('E1 no leak: lime status bar visible', c.status == 'churning(lime)')
    return ok

def step_e3(c):
    ok = True
    # Probes use AtlasTexture crop (28,20,24,24) of marker: local content is
    # RED(x28..31)|GREEN(x32..51) on top rows, BLUE|WHITE on bottom rows,
    # i.e. a 4-col minority strip + 20-col majority. AABBs: P1 x118..142
    # y38..62 (scale.x=-1), P2 x118..142 y73..97 (flip_h), P3 x158..182
    # y38..62 (scale.y=-1), P4 x158..182 y73..97 (flip_v).
    def seg(gy, xa, xb):
        return ''.join(c.cls(x, gy) for x in range(xa, xb + 1))
    def probe(name, x0, ytop, ybot, top_maj, top_min, top_min_left, bot_maj, bot_min, bot_min_left):
        # top_min_left: minority 4-col strip sits at world LEFT (else RIGHT).
        def row_ok(gy, maj, mn, mn_left):
            if mn_left:
                return seg(gy, x0 + 1, x0 + 4).count(mn) >= 3 and seg(gy, x0 + 6, x0 + 22).count(maj) >= 12
            return seg(gy, x0 + 20, x0 + 23).count(mn) >= 3 and seg(gy, x0 + 1, x0 + 18).count(maj) >= 12
        ot = any(row_ok(gy, top_maj, top_min, top_min_left) for gy in range(ytop - 4, ytop + 6))
        ob = any(row_ok(gy, bot_maj, bot_min, bot_min_left) for gy in range(ybot - 4, ybot + 6))
        return check(name, ot and ob)
    # H-mirrored: green/red minority (R) moves RIGHT, white/blue minority (B) RIGHT
    ok &= probe('E3 P1 scale.x=-1 H-mirror (G..R / W..B)', 118, 40, 57, 'G', 'R', False, 'W', 'B', False)
    ok &= probe('E3 P2 flip_h parity', 118, 75, 92, 'G', 'R', False, 'W', 'B', False)
    # V-mirrored: bottom content (blue/white) on TOP; minority stays LEFT
    ok &= probe('E3 P3 scale.y=-1 V-mirror (B..W / R..G)', 158, 40, 57, 'W', 'B', True, 'G', 'R', True)
    ok &= probe('E3 P4 flip_v parity', 158, 75, 92, 'W', 'B', True, 'G', 'R', True)
    return ok

def step_e2(c):
    ok = True
    def seg(gy, xa, xb):
        return ''.join(c.cls(x, gy) for x in range(xa, xb + 1))
    # C2 nested clip: orange must fill intersection (160..190,150..180) only
    ok &= check('E2 C2 orange fills intersection row y165', seg(165, 162, 188).count('O') >= 24)
    ok &= check('E2 C2 no orange LEFT (x155..159 @y165)', 'O' not in seg(165, 155, 159))
    ok &= check('E2 C2 no orange RIGHT (x191..195 @y165)', 'O' not in seg(165, 191, 195))
    ok &= check('E2 C2 no orange ABOVE (y145..149 @x165..185)', 'O' not in seg(147, 165, 185))
    ok &= check('E2 C2 no orange BELOW (y182..186 @x165..185)', 'O' not in seg(184, 165, 185))
    # CLIP_IGNORE: RS-level clip_ignore rect must bleed outside the clipper
    ok &= check('E2 clip-ignore magenta bleed (x145..149 @y136..138)',
                any(seg(gy, 145, 149).count('M') >= 3 for gy in (136, 137, 138)))
    # C6 flush sanity: magenta drawn after clipped items keeps the band ABOVE
    # the clipper's top edge (would be cut if batches stuck to stale scissor)
    ok &= check('E2 C6 magenta rows above clipper intact (y134..138)',
                all(seg(gy, 227, 233).count('M') >= 5 for gy in (134, 136, 138)))
    # Z-order matrix (red strip band y158..174)
    ok &= check('E2 Z1 tree-order top=orange', c.cls(20, 166) == 'O')
    ok &= check('E2 Z2 z_index top=yellow', c.cls(48, 166) == 'Y')
    ok &= check('E2 Z3 z-chain beats tree', c.cls(72, 166) == 'O')
    ok &= check('E2 Z4 textured z above untextured', c.cls(98, 166) == 'G')
    dim = c.sample(117, 166)
    ok &= check('E2 Z7 modulate chain dims ~127', all(90 <= v <= 170 for v in dim) and max(dim) - min(dim) < 30)
    ok &= check('E2 Z5 CanvasLayer 1 over main', c.cls(196, 104) == 'W')
    ok &= check('E2 Z5 CanvasLayer -1 renders', c.cls(271, 216) == 'Y')
    return ok

def main():
    if len(sys.argv) < 2:
        sys.exit('usage: verify_scan.py capture.png [--calib]')
    img = Image.open(sys.argv[1]).convert('RGB')
    c = calibrate(img)
    print(f'calib ox={c.ox} oy={c.oy:.1f} sx={c.sx:.4f} sy={c.sy:.4f} status={c.status}')
    if '--calib' in sys.argv:
        return
    ok = step_d_regress(c)
    ok = step_e1(c) and ok
    ok = step_e2(c) and ok
    ok = step_e3(c) and ok
    print('RESULT: ' + ('ALL PASS' if ok else 'FAILURES PRESENT'))
    sys.exit(0 if ok else 1)

if __name__ == '__main__':
    main()
