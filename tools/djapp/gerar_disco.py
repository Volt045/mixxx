# DJ App: gera o prato (fixo, com a arte no centro) e o vinil (gira, com furo no centro).
# Uso:  python tools/djapp/gerar_disco.py caminho/da/imagem.png [centro_x centro_y metade_do_recorte]
# Precisa do Pillow (pip install pillow). Grava em res/skins/LateNight/djapp/style/.
import base64, io, re, math, sys, os
from PIL import Image, ImageDraw, ImageFilter, ImageChops
S = 512; C = S / 2
R_DISC, R_LABEL = 250, 112
src = Image.open(sys.argv[1]).convert('RGB')
CX = int(sys.argv[2]) if len(sys.argv) > 2 else src.width // 2
CY = int(sys.argv[3]) if len(sys.argv) > 3 else src.height // 2
HALF = int(sys.argv[4]) if len(sys.argv) > 4 else min(src.width, src.height) // 2
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'res', 'skins', 'LateNight', 'djapp', 'style') + os.sep

def circle(r, blur=0):
    m = Image.new('L', (S, S), 0)
    ImageDraw.Draw(m).ellipse([C-r, C-r, C+r, C+r], fill=255)
    return m.filter(ImageFilter.GaussianBlur(blur)) if blur else m

# ---------- vinil (gira): anel com sulcos e marca, furo transparente no centro ----------
v = Image.new('RGBA', (S, S), (0, 0, 0, 0))
d = ImageDraw.Draw(v)
d.ellipse([C-R_DISC, C-R_DISC, C+R_DISC, C+R_DISC], fill=(12, 11, 14, 255))
for r in range(R_LABEL + 10, R_DISC - 4, 3):
    g = 20 + int(10 * (0.5 + 0.5 * math.sin(r * 0.7)))
    d.ellipse([C-r, C-r, C+r, C+r], outline=(g, g, g + 3, 255), width=1)
for r in (165, 200, 230):
    d.ellipse([C-r, C-r, C+r, C+r], outline=(6, 6, 8, 255), width=3)
d.ellipse([C-R_DISC, C-R_DISC, C+R_DISC, C+R_DISC], outline=(40, 38, 46, 255), width=3)
sheen = Image.new('L', (S, S), 0)
ds = ImageDraw.Draw(sheen)
ds.pieslice([C-R_DISC, C-R_DISC, C+R_DISC, C+R_DISC], 200, 235, fill=60)
ds.pieslice([C-R_DISC, C-R_DISC, C+R_DISC, C+R_DISC], 20, 55, fill=35)
sheen = ImageChops.multiply(sheen.filter(ImageFilter.GaussianBlur(18)), circle(R_DISC - 2))
v = Image.composite(Image.new('RGBA', (S, S), (190, 170, 230, 255)), v, sheen)
d = ImageDraw.Draw(v)
d.rounded_rectangle([C-5, C-R_DISC+4, C+5, C-R_LABEL-8], radius=4, fill=(200, 120, 255, 255))
d.rounded_rectangle([C-2, C-R_DISC+6, C+2, C-R_LABEL-10], radius=2, fill=(255, 245, 255, 255))
# alfa: disco inteiro menos o furo do selo
alpha = ImageChops.subtract(circle(R_DISC), circle(R_LABEL + 2))
v.putalpha(alpha)

# ---------- prato (fixo): brilho roxo + caveira inteira no centro ----------
bg = Image.new('RGBA', (S, S), (0, 0, 0, 0))
glow = Image.new('L', (S, S), 0)
ImageDraw.Draw(glow).ellipse([C-255, C-255, C+255, C+255], outline=255, width=8)
bg = Image.composite(Image.new('RGBA', (S, S), (150, 60, 255, 255)), bg, glow.filter(ImageFilter.GaussianBlur(6)))
db = ImageDraw.Draw(bg)
db.ellipse([C-252, C-252, C+252, C+252], fill=(22, 20, 26, 255), outline=(90, 50, 140, 255), width=2)
# arte no centro (a caveira usou: centro 630,560 e metade 400)
face = src.crop((CX-HALF, CY-HALF, CX+HALF, CY+HALF)).resize((2*R_LABEL, 2*R_LABEL), Image.LANCZOS)
lab = Image.new('RGBA', (S, S), (0, 0, 0, 0)); lab.paste(face, (int(C-R_LABEL), int(C-R_LABEL)))
bg = Image.composite(lab, bg, circle(R_LABEL))
db = ImageDraw.Draw(bg)
db.ellipse([C-R_LABEL, C-R_LABEL, C+R_LABEL, C+R_LABEL], outline=(170, 80, 255, 255), width=4)

# ---------- marca do scratch (ghost) ----------
gh = Image.new('RGBA', (S, S), (0, 0, 0, 0))
ImageDraw.Draw(gh).rounded_rectangle([C-5, C-R_DISC+4, C+5, C-R_LABEL-8], radius=4, fill=(200, 120, 255, 130))

def svg(img, path):
    buf = io.BytesIO(); img.save(buf, 'PNG', optimize=True)
    b64 = base64.b64encode(buf.getvalue()).decode()
    open(path, 'w').write(
        f'<svg width="{S}" height="{S}" viewBox="0 0 {S} {S}" version="1.1" '
        f'xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink">\n'
        f'  <!-- DJ App: imagem gerada a partir da arte da caveira -->\n'
        f'  <image x="0" y="0" width="{S}" height="{S}" xlink:href="data:image/png;base64,{b64}"/>\n</svg>\n')
svg(bg, out + 'spinny_bg.svg')
svg(v, out + 'spinny_indicator.svg')
svg(gh, out + 'spinny_indicator_ghost.svg')
print('ok')
