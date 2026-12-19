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
    if r > 200 and 150 < g < 220 and b < 90: return 'O'   # orange (churn load failed)
    if r < 60 and g < 60 and b < 60: return 'K'           # black
    return '?'

BG_OK = set('RGgBbWCMO?')  # anything that is not window chrome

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
        # black chrome begins within a few rows below the bar
        chrome = None
        for y in range(status_bot + 1, min(status_bot + 12, H)):
            if classify(px[xc, y]) == 'K': chrome = y; break
        if chrome is None:
            sys.exit('CALIB FAIL: bottom chrome row not found below status bar')
        sy = (chrome - status_top) / 10.0     # y230 -> status_top, y240 -> chrome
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

def main():
    if len(sys.argv) < 2:
        sys.exit('usage: verify_scan.py capture.png [--calib]')
    img = Image.open(sys.argv[1]).convert('RGB')
    c = calibrate(img)
    print(f'calib ox={c.ox} oy={c.oy:.1f} sx={c.sx:.4f} sy={c.sy:.4f} status={c.status}')
    if '--calib' in sys.argv:
        return
    ok = step_d_regress(c)
    print('RESULT: ' + ('ALL PASS' if ok else 'FAILURES PRESENT'))
    sys.exit(0 if ok else 1)

if __name__ == '__main__':
    main()
