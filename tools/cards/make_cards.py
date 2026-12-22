"""Elxie code cards: 85.6 x 54 mm, 6-cell code strip on the left short edge.
Code: 5 data bits (b0..b4, b0 = card code LSB) + odd parity P. White = 1, black = 0.
Strip positions 1..6 top to bottom = b0, b1, b2, b3, b4, P. Strip 44.4 mm long (6 cells of 7.4 mm,
the measured sensor pitch: 37 mm first to last sensor) and 20 mm deep (sensors sit ~9 mm above the
slot bottom; an 11 mm strip left some sensors half on white). Verified on robot ..FB:C8, 22 Dec 2026."""
import os
from playwright.sync_api import sync_playwright

# Overridable for test prints: STRIP_LEN=44.4 DEPTH=20 TEST=1 python3 make_cards.py
STRIP_LEN = float(os.environ.get('STRIP_LEN', 44.4))  # mm, whole 6-cell strip (22 Dec 2026: 44.4 mm)
PITCH = STRIP_LEN / 6   # mm per cell
DEPTH = float(os.environ.get('DEPTH', 20.0))     # mm, cell size in the insertion direction (22 Dec 2026: 20 mm)
TEST = os.environ.get('TEST') == '1'
STRIP_TOP = (54 - 6 * PITCH) / 2   # centre the strip on the 54 mm edge

C = {'ctrl': ('#FF8C1A', '#FFF1E2'), 'move': ('#3D7EF0', '#E8F0FE'),
     'act': ('#A35BE0', '#F3EAFB'), 'stop': ('#E0453A', '#FDECEA'),
     'prof': ('#14A38B', '#E3F6F2')}

ICONS = {
 'start': "<polygon points='30,18 82,50 30,82' fill='{c}'/>",
 'stop':  "<polygon points='35,10 65,10 90,35 90,65 65,90 35,90 10,65 10,35' fill='{c}'/><rect x='28' y='44' width='44' height='12' rx='3' fill='#fff'/>",
 'fwd':   "<path d='M50 8 L86 46 H63 V92 H37 V46 H14 Z' fill='{c}'/>",
 'back':  "<path d='M50 92 L86 54 H63 V8 H37 V54 H14 Z' fill='{c}'/>",
 'left':  "<path d='M76 92 V48 Q76 34 62 34 H40 V16 L10 42 L40 68 V50 H58 Q60 50 60 52 V92 Z' fill='{c}'/>",
 'right': "<path d='M24 92 V48 Q24 34 38 34 H60 V16 L90 42 L60 68 V50 H42 Q40 50 40 52 V92 Z' fill='{c}'/>",
 'spin':  "<path d='M50 14 A36 36 0 1 1 18 34' fill='none' stroke='{c}' stroke-width='13' stroke-linecap='round'/><polygon points='4,36 30,24 30,50' fill='{c}'/>",
 'wait':  "<path d='M24 8 H76 V16 Q76 38 56 50 Q76 62 76 84 V92 H24 V84 Q24 62 44 50 Q24 38 24 16 Z' fill='{c}'/><path d='M36 20 H64 Q62 36 50 44 Q38 36 36 20 Z' fill='#fff'/><path d='M38 84 Q44 68 50 66 Q56 68 62 84 Z' fill='#fff'/>",
 'beep':  "<path d='M14 38 H32 L56 18 V82 L32 62 H14 Z' fill='{c}'/><path d='M66 34 Q76 50 66 66' fill='none' stroke='{c}' stroke-width='8' stroke-linecap='round'/><path d='M76 22 Q94 50 76 78' fill='none' stroke='{c}' stroke-width='8' stroke-linecap='round'/>",
 'lights':"<circle cx='50' cy='50' r='18' fill='{c}'/>" + "".join(
     f"<rect x='46' y='6' width='8' height='18' rx='4' fill='{{c}}' transform='rotate({a} 50 50)'/>" for a in range(0, 360, 45)),

 'profA': "<circle cx='42' cy='30' r='18' fill='{c}'/><path d='M8 92 Q8 56 42 56 Q76 56 76 92 Z' fill='{c}'/><circle cx='78' cy='26' r='18' fill='#fff' stroke='{c}' stroke-width='5'/><text x='78' y='34' text-anchor='middle' font-family='Arial' font-weight='900' font-size='24' fill='{c}'>A</text>",
 'profB': "<circle cx='42' cy='30' r='18' fill='{c}'/><path d='M8 92 Q8 56 42 56 Q76 56 76 92 Z' fill='{c}'/><circle cx='78' cy='26' r='18' fill='#fff' stroke='{c}' stroke-width='5'/><text x='78' y='34' text-anchor='middle' font-family='Arial' font-weight='900' font-size='24' fill='{c}'>B</text>",
 'oops':  "<path d='M30 40 H62 Q86 40 86 64 Q86 88 62 88 H34' fill='none' stroke='{c}' stroke-width='13' stroke-linecap='round'/><polygon points='6,40 36,16 36,64' fill='{c}'/>",
 'clear': "<rect x='14' y='18' width='72' height='11' rx='4' fill='{c}'/><rect x='38' y='8' width='24' height='12' rx='4' fill='{c}'/><path d='M22 34 H78 L72 92 H28 Z' fill='{c}'/><rect x='36' y='44' width='6' height='38' rx='3' fill='#fff'/><rect x='58' y='44' width='6' height='38' rx='3' fill='#fff'/>",
 'happy': "<circle cx='50' cy='50' r='42' fill='{c}'/><circle cx='36' cy='40' r='6' fill='#fff'/><circle cx='64' cy='40' r='6' fill='#fff'/><path d='M30 58 Q50 80 70 58' fill='none' stroke='#fff' stroke-width='7' stroke-linecap='round'/>",
}

CARDS = [  # code, title, subtitle, icon, colour group
 (1, 'GO', 'run my cards', 'start', 'ctrl'),
 (2, 'STOP', 'card coding', 'stop', 'stop'),
 (3, 'FORWARD', 'drive ahead', 'fwd', 'move'),
 (4, 'BACK', 'drive back', 'back', 'move'),
 (5, 'TURN LEFT', '90°', 'left', 'move'),
 (6, 'TURN RIGHT', '90°', 'right', 'move'),
 (7, 'SPIN', 'full turn', 'spin', 'move'),
 (8, 'WAIT', '1 second', 'wait', 'act'),
 (9, 'BEEP', 'make a sound', 'beep', 'act'),
 (10, 'FLASH LIGHTS', 'blink the lights', 'lights', 'act'),
 (11, 'HAPPY', 'show joy', 'happy', 'act'),
 (12, 'PROFILE A · OWL', 'player A', 'profA', 'prof'),
 (13, 'PROFILE B · TURTLE', 'player B', 'profB', 'prof'),
 (14, 'OOPS', 'undo the last card', 'oops', 'ctrl'),
 (15, 'CLEAR', 'remove all cards', 'clear', 'stop'),
]

def bits(code):
    d = [(code >> i) & 1 for i in range(5)]
    p = 0 if sum(d) % 2 == 1 else 1          # odd parity
    return d + [p]

def strip(b):
    cells = []
    for i, v in enumerate(b):
        y = STRIP_TOP + i * PITCH
        fill = '#fff' if v else '#000'
        cells.append(f"<rect x='0' y='{y:.2f}' width='{DEPTH}' height='{PITCH}' fill='{fill}' stroke='#bbb' stroke-width='0.12'/>")
    return "".join(cells)

def card(code, title, sub, icon, grp):
    main, tint = C[grp]
    b = bits(code)
    pattern = "".join('W' if v else 'B' for v in b)
    svg_icon = ICONS[icon].replace('{c}', main)
    return f"""
<div class="card" style="--main:{main};--tint:{tint}">
  <svg class="strip" viewBox="0 0 {DEPTH} 54" width="{DEPTH}mm" height="54mm">{strip(b)}</svg>
  <div class="arrow">◀</div>
  <div class="body">
    <svg class="icon" viewBox="0 0 100 100">{svg_icon}</svg>
    <div class="txt"><div class="title">{title}</div><div class="sub">{sub}</div></div>
  </div>
  <div class="foot"><span>ELXIE</span><span>#{code:02d} · {pattern}</span></div>
</div>"""

INK = '#1d2433'
STAR = "<polygon points='0,-5 1.5,-1.6 5,-1.5 2.3,0.8 3.1,4.6 0,2.5 -3.1,4.6 -2.3,0.8 -5,-1.5 -1.5,-1.6' fill='#F4C430' stroke='#1d2433' stroke-width='0.8' stroke-linejoin='round' transform='translate({x} {y}) scale({k})'/>"
OWL = f"""
<path d='M26 30 L22 12 L38 24 Z M74 30 L78 12 L62 24 Z' fill='#4E9E8E' stroke='{INK}' stroke-width='2.6' stroke-linejoin='round'/>
<ellipse cx='50' cy='56' rx='28' ry='33' fill='#4E9E8E' stroke='{INK}' stroke-width='2.6'/>
<ellipse cx='50' cy='66' rx='16' ry='17' fill='#DCEFEA' stroke='{INK}' stroke-width='2'/>
<path d='M40 62 q3 -2 6 0 t6 0 t6 0 M40 68 q3 -2 6 0 t6 0 t6 0' fill='none' stroke='#4E9E8E' stroke-width='1.6' stroke-linecap='round'/>
<circle cx='39' cy='38' r='10' fill='#fff' stroke='{INK}' stroke-width='2.4'/><circle cx='61' cy='38' r='10' fill='#fff' stroke='{INK}' stroke-width='2.4'/>
<circle cx='40' cy='39' r='4.6' fill='{INK}'/><circle cx='60' cy='39' r='4.6' fill='{INK}'/>
<circle cx='41.5' cy='37.5' r='1.4' fill='#fff'/><circle cx='61.5' cy='37.5' r='1.4' fill='#fff'/>
<path d='M47 47 L53 47 L50 53 Z' fill='#F2A33A' stroke='{INK}' stroke-width='1.2' stroke-linejoin='round'/>
<rect x='38' y='86' width='3' height='7' rx='1' fill='#F28C1E'/><rect x='43' y='86' width='3' height='7' rx='1' fill='#F28C1E'/>
<rect x='54' y='86' width='3' height='7' rx='1' fill='#F28C1E'/><rect x='59' y='86' width='3' height='7' rx='1' fill='#F28C1E'/>
"""
TURTLE = f"""
<path d='M14 70 L4 76 L16 74 Z' fill='#8CCB5E' stroke='{INK}' stroke-width='2' stroke-linejoin='round'/>
<ellipse cx='30' cy='78' rx='9' ry='6' fill='#8CCB5E' stroke='{INK}' stroke-width='2'/><ellipse cx='64' cy='78' rx='9' ry='6' fill='#8CCB5E' stroke='{INK}' stroke-width='2'/>
<circle cx='83' cy='50' r='13' fill='#8CCB5E' stroke='{INK}' stroke-width='2.4'/>
<circle cx='86' cy='46' r='3.6' fill='{INK}'/><circle cx='87.2' cy='44.8' r='1.1' fill='#fff'/>
<path d='M80 55 Q85 59 90 54' fill='none' stroke='{INK}' stroke-width='1.8' stroke-linecap='round'/>
<path d='M12 72 Q12 36 46 34 Q78 36 78 72 Z' fill='#E8907A' stroke='{INK}' stroke-width='2.6' stroke-linejoin='round'/>
<path d='M36 46 L46 40 L56 46 L56 56 L46 61 L36 56 Z' fill='#F4B3A2' stroke='#C9705C' stroke-width='1.4'/>
<path d='M18 64 L28 58 L36 62 M56 62 L64 58 L74 64 M46 61 V70 M28 58 L26 48 M64 58 L68 49' fill='none' stroke='#C9705C' stroke-width='1.4'/>
<rect x='10' y='70' width='70' height='4' rx='2' fill='{INK}'/>
"""
PROFILE_ART = {'profA': (OWL, '#4E9E8E', '#DCEFEA', 'OWL', 'A'), 'profB': (TURTLE, '#E8907A', '#F9E1D9', 'TURTLE', 'B')}

def pcard(code, title, sub, icon, grp):
    art, main, tint, name, letter = PROFILE_ART[icon]
    b = bits(code)
    pattern = "".join('W' if v else 'B' for v in b)
    stars = "".join(STAR.format(x=x, y=y, k=k) for x, y, k in [(8, 10, 1.2), (90, 8, 0.9), (10, 88, 0.9)])
    return f"""
<div class="card" style="--main:{main};--tint:{tint}">
  <svg class="strip" viewBox="0 0 {DEPTH} 54" width="{DEPTH}mm" height="54mm">{strip(b)}</svg>
  <div class="arrow">◀</div>
  <div class="body pbody">
    <svg class="picon" viewBox="0 0 100 100"><circle cx='50' cy='50' r='46' fill='{tint}'/>{art}{stars}</svg>
    <div class="ptxt"><div class="eyebrow">PLAYER CARD</div><div class="pname">{name}</div>
      <div class="badge">{letter}</div><div class="myname">My name</div><div class="line"></div></div>
  </div>
  <div class="foot"><span>ELXIE</span><span>#{code:02d} · {pattern}</span></div>
</div>"""

CSS = f"""
@page {{ size: A4; margin: 0 }}
* {{ box-sizing: border-box }}
body {{ margin:0; font-family: Inter, 'DejaVu Sans', sans-serif; -webkit-print-color-adjust: exact; print-color-adjust: exact }}
.sheet {{ width:210mm; height:297mm; position:relative; page-break-after:always; padding:12mm 0 0 0 }}
.sheet:last-child {{ page-break-after:auto }}
.head {{ text-align:center; font-size:8pt; color:#666; height:6mm }}
.grid {{ display:grid; grid-template-columns: 85.6mm 85.6mm; grid-auto-rows:54mm; gap:0; justify-content:center }}
.card {{ width:85.6mm; height:54mm; position:relative; background:var(--tint); outline:0.15mm dashed #999; overflow:hidden; border-radius:0 }}
.strip {{ position:absolute; left:0; top:0; background:#fff }}
.arrow {{ position:absolute; left:{DEPTH+0.8}mm; top:50%; transform:translateY(-50%); font-size:7pt; color:#999 }}
.body {{ position:absolute; left:{DEPTH+5}mm; right:3mm; top:3mm; bottom:8mm; display:flex; align-items:center; gap:3mm;
        background:#fff; border-radius:4mm; border:0.8mm solid var(--main); padding:2mm 3mm }}
.icon {{ width:26mm; height:26mm; flex:none }}
.title {{ font-weight:800; font-size:13pt; color:#1d2433; line-height:1.05 }}
.sub {{ font-size:8.5pt; color:#555; margin-top:1.5mm }}
.foot {{ position:absolute; left:{DEPTH+5}mm; right:3mm; bottom:2mm; display:flex; justify-content:space-between;
        font-size:6.5pt; color:#777; letter-spacing:.05em }}
.foot span:first-child {{ font-weight:800; color:var(--main) }}
.pbody {{ gap:2mm; padding:1.5mm 2.5mm 1.5mm 1.5mm; border-width:1.1mm }}
.picon {{ width:30mm; height:30mm; flex:none }}
.ptxt {{ flex:1; min-width:0 }}
.eyebrow {{ font-weight:800; font-size:6.5pt; letter-spacing:.06em; color:var(--main) }}
.pname {{ font-weight:900; font-size:15pt; color:#1d2433; line-height:1.1; margin-top:0.6mm }}
.badge {{ display:inline-block; margin-top:1.2mm; min-width:10mm; text-align:center; font-weight:800; font-size:7.5pt;
          color:#1d2433; background:var(--main); border:0.5mm solid #1d2433; border-radius:3mm; padding:0.4mm 2mm }}
.myname {{ font-weight:700; font-size:7pt; color:#5a6475; margin-top:2mm }}
.line {{ border-bottom:0.35mm solid #1d2433; margin-top:5mm }}
.calbody {{ left:{DEPTH+5}mm; right:{DEPTH+5}mm; border-color:#888 }}
.calbody {{ left:{DEPTH+2.5}mm; right:{DEPTH+2.5}mm; padding:1.5mm 2mm }}
.calbody .title {{ font-size:11pt }} .calbody .calrow {{ font-size:7pt }} .calbody .sub {{ font-size:6.5pt; margin-top:1mm }}
.cal .arrow {{ display:none }}
.calfoot {{ left:{DEPTH+2.5}mm; right:{DEPTH+2.5}mm; font-size:5.5pt }}
.calfoot {{ right:{DEPTH+5}mm }}
.calrow {{ font-size:7.5pt; color:#1d2433; margin-top:1.6mm }}
.chip {{ display:inline-block; font-weight:800; font-size:6.5pt; border:0.35mm solid #1d2433; border-radius:2mm; padding:0.2mm 1.6mm; margin-right:1mm }}
.chip.w {{ background:#fff }} .chip.k {{ background:#1d2433; color:#fff }}
.info {{ width:171.2mm; margin:8mm auto 0; font-size:8.6pt; color:#1d2433; line-height:1.45 }}
.info h2 {{ font-size:12pt; margin:0 0 2mm; color:#12305f }}
.info table {{ border-collapse:collapse; width:100%; margin:2mm 0 3mm; font-size:8pt }}
.info td, .info th {{ border:0.2mm solid #d5dbe6; padding:1mm 2mm; text-align:left }}
.info th {{ background:#fff2e0 }}
.cal {{ background:#fff }}
"""

def calcard_both():
    """One card: all-white strip on the left edge, all-black strip on the right edge (same face).
    Both strips are centred on the 54 mm edge, so the card reads the same after turning it round."""
    def edge(fill, full=False):  # full: the whole 54 mm edge
        y, h = (0, 54) if full else (STRIP_TOP, 6 * PITCH)
        return (f"<rect x='0' y='{y:.2f}' width='{DEPTH}' height='{h:.2f}' fill='{fill}' stroke='#bbb' stroke-width='0.12'/>")
    return f"""
<div class="card cal" style="--main:#555;--tint:#fff">
  <svg class="strip" viewBox="0 0 {DEPTH} 54" width="{DEPTH}mm" height="54mm">{edge('#fff')}</svg>
  <svg class="strip" style="left:auto;right:0" viewBox="0 0 {DEPTH} 54" width="{DEPTH}mm" height="54mm">{edge('#000', full=True)}</svg>
  <div class="arrow">◀</div><div class="arrow" style="left:auto;right:{DEPTH+0.8}mm">▶</div>
  <div class="body calbody"><div class="txt">
    <div class="title">CALIBRATE</div>
    <div class="calrow"><span class="chip w">WHITE</span> step: white end first ◀</div>
    <div class="calrow"><span class="chip k">BLACK</span> step: turn the card round, black end first ▶</div>
    <div class="sub">For CALIBRATE_CARDS only. Not a play card.</div></div></div>
  <div class="foot calfoot"><span>ELXIE</span><span>calibration · WWWWWW / BBBBBB</span></div>
</div>"""

def table_rows():
    rows = ""
    for code, title, sub, icon, grp in CARDS:
        b = bits(code)
        rows += f"<tr><td>{code}</td><td>{title.title()}</td><td>{''.join(map(str,b[:5]))}</td><td>{b[5]}</td><td>{''.join('W' if v else 'B' for v in b)}</td></tr>"
    return rows

cards_html = [pcard(*c) if c[3] in PROFILE_ART else card(*c) for c in CARDS]
page1 = "".join(cards_html[:10])
by_code = {c[0]: h for c, h in zip(CARDS, cards_html)}
# row by row: Happy, Oops | Clear, calibration | Owl, Turtle | Owl, Turtle (two pairs of player cards)
page2 = by_code[11] + by_code[14] + by_code[15] + calcard_both() + by_code[12] + by_code[13] + by_code[12] + by_code[13]
NS = 3
html = f"""<!doctype html><html><head><meta charset="utf-8"><style>{CSS}</style></head><body>
<div class="sheet"><div class="head">Elxie code cards · sheet 1 of {NS} · print at 100 % (no "fit to page") · cut on the dashed lines</div>
<div class="grid">{page1}</div></div>
<div class="sheet"><div class="head">Elxie code cards · sheet 2 of {NS}</div>
<div class="grid">{page2}</div></div>
<div class="sheet"><div class="head">Elxie code cards · sheet 3 of {NS} · how the cards work</div>
<div class="info">
<h2>How the code strip works</h2>
Each card has a 6-cell strip on its left short edge: one cell per sensor, {PITCH:.2f} mm each, centred on the 54 mm edge (strip {STRIP_LEN:g} mm long, {DEPTH:g} mm deep).
Insert the card <b>strip edge first</b> (◀), printed side facing the sensors. Reading top to bottom, the cells are bits b0, b1, b2, b3, b4 and P.
White = 1, black = 0. b0–b4 give the card code (b0 is the lowest bit); P is odd parity, so "no card" (all black) and blank paper (all white) can never read as a card.
<table><tr><th>Code</th><th>Card</th><th>b0–b4</th><th>P</th><th>Strip, top to bottom</th></tr>{table_rows()}</table>
<b>Calibration card:</b> all white on the left edge, all black along the whole right edge. In CALIBRATE_CARDS, insert the white end for the WHITE step, then turn the card round and insert the black end for the BLACK step.
<b>GO (code 1, was START)</b> runs the cards in Card Coding and in Adventure 2 (Card Magic). <b>Oops (14)</b> and <b>Clear (15)</b> edit the cards in Adventure 2; STOP does nothing there. <b>Owl / Turtle (12, 13)</b> are the player (profile) cards.
<b>Printing:</b> use a <b>laser printer</b> or pigment-black ink: many inkjet blacks are invisible to infrared, so the sensor would read them as white.
Use <b>matte</b> card stock (250–350 gsm); don't laminate or use glossy paper. Check that the strip is exactly {STRIP_LEN:g} mm long and {DEPTH:g} mm deep after printing.
<b>Card size:</b> 85.6 × 54 mm (credit card). The cell depth ({DEPTH:.0f} mm) is deeper than the sensors sit above the slot bottom (about 9 mm, measured 22 Dec 2026), and the {PITCH:.2f} mm cell pitch matches the sensor spacing (37 mm from first to last sensor).
</div></div>
</body></html>"""

OUT = os.path.dirname(os.path.abspath(__file__))
PDF = 'Elxie_Code_Cards.pdf'
if TEST:
    # One sheet: calibration card + cards that failed on robot ..FB:C8 (22 Dec), and a scale check.
    tcards = calcard_both() + "".join(by_code[c] for c in (1, 4, 11, 14, 8, 3, 5))
    scale = ("<div style='width:100mm;margin:4mm auto 0;font-size:7.5pt;color:#333'>"
             "<div style='height:3mm;border:0.3mm solid #000;border-top:none;background:"
             "repeating-linear-gradient(90deg,#000 0 0.3mm,transparent 0.3mm 10mm)'></div>"
             "Scale check: this bar is exactly 100 mm (ticks every 10 mm). If not, the printer scaled the page.</div>")
    html = f"""<!doctype html><html><head><meta charset="utf-8"><style>{CSS}</style></head><body>
<div class="sheet"><div class="head">TEST PRINT · strip {STRIP_LEN:.1f} mm long ({PITCH:.2f} mm cells) × {DEPTH:.0f} mm deep · print at 100 % · laser · cut on the dashed lines</div>
<div class="grid">{tcards}</div>{scale}
<div style="width:171mm;margin:3mm auto 0;font-size:8pt;color:#333">Calibration card, GO (1), Back (4), Happy (11), Oops (14), Wait (8), Forward (3), Turn left (5).
Check after printing: each code strip is {STRIP_LEN:.1f} mm long and {DEPTH:.0f} mm deep. Then run CALIBRATE_CARDS.bat and CHECK_ALL_CARDS.bat (skip the cards not on this sheet).</div>
</div></body></html>"""
    PDF = f'Elxie_Card_Test_{STRIP_LEN:g}x{DEPTH:g}mm.pdf'
open(os.path.join(OUT, 'cards.html'), 'w').write(html)
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(); pg.set_content(html, wait_until='load')
    pg.pdf(path=os.path.join(OUT, PDF), format='A4', print_background=True, margin={'top':'0','bottom':'0','left':'0','right':'0'})
    b.close()
for c in CARDS: print(c[0], c[1], bits(c[0]))
