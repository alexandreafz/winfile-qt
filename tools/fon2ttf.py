#!/usr/bin/env python3
"""Converte uma fonte bitmap do Windows (.fon, formato FNT 2.0/3.0) num TTF
de contornos "pixel a pixel", para o Qt desenhar a fonte original exata.

Uso: fon2ttf.py entrada.fon saida.ttf "Nome da família" [pontos] [--bold]

--bold reproduz o negrito simulado do GDI (cada pixel repetido 1 px à direita,
avanço + 1), como nas barras de título do Windows NT.
"""
import struct
import sys

from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen

K = 128  # unidades por pixel


def read_strikes(path):
    d = open(path, 'rb').read()
    ne = struct.unpack_from('<H', d, 0x3c)[0]
    assert d[ne:ne + 2] == b'NE', 'não é um executável NE (.fon)'
    rt = ne + struct.unpack_from('<H', d, ne + 0x24)[0]
    shift = struct.unpack_from('<H', d, rt)[0]
    p = rt + 2
    out = []
    while True:
        t = struct.unpack_from('<H', d, p)[0]
        if t == 0:
            break
        n = struct.unpack_from('<H', d, p + 2)[0]
        p += 8
        for _ in range(n):
            off, ln = struct.unpack_from('<HH', d, p)
            p += 12
            if t == 0x8008:
                out.append(d[off << shift:(off << shift) + (ln << shift)])
    return out


def parse_fnt(f):
    ver = struct.unpack_from('<H', f, 0)[0]
    pts, vres, hres, asc, il, el = struct.unpack_from('<HHHHHH', f, 0x44)
    ph = struct.unpack_from('<H', f, 0x58)[0]
    first, last, default, brk = f[0x5f], f[0x60], f[0x61], f[0x62]
    glyphs = {}
    if ver == 0x300:
        table, entry = 148, 6
    else:
        table, entry = 118, 4
    for i in range(last - first + 1):
        e = table + i * entry
        if ver == 0x300:
            w, off = struct.unpack_from('<HI', f, e)
        else:
            w, off = struct.unpack_from('<HH', f, e)
        rows = []
        cols = (w + 7) // 8
        for r in range(ph):
            bits = []
            for c in range(cols):
                b = f[off + c * ph + r]
                for k in range(8):
                    if c * 8 + k < w:
                        bits.append((b >> (7 - k)) & 1)
            rows.append(bits)
        glyphs[first + i] = (w, rows)
    return dict(points=pts, ascent=asc, height=ph, leading=il, glyphs=glyphs)


def build(strike, family, bold, out):
    asc, ph = strike['ascent'], strike['height']
    names = ['.notdef']
    cmap = {}
    outlines = {}
    widths = {}
    for code, (w, rows) in sorted(strike['glyphs'].items()):
        try:
            ch = bytes([code]).decode('cp1252')
        except UnicodeDecodeError:
            continue
        name = 'uni%04X' % ord(ch)
        if bold:
            rows = [[1 if (x < len(r) and r[x]) or (x > 0 and x - 1 < len(r) and r[x - 1]) else 0
                     for x in range(len(r) + 1)] for r in rows]
            w += 1
        names.append(name)
        cmap[ord(ch)] = name
        widths[name] = w
        pen = TTGlyphPen(None)
        for r, bits in enumerate(rows):
            x = 0
            while x < len(bits):
                if bits[x]:
                    x0 = x
                    while x < len(bits) and bits[x]:
                        x += 1
                    top = (asc - r) * K
                    bot = (asc - r - 1) * K
                    pen.moveTo((x0 * K, bot))
                    pen.lineTo((x0 * K, top))
                    pen.lineTo((x * K, top))
                    pen.lineTo((x * K, bot))
                    pen.closePath()
                else:
                    x += 1
        outlines[name] = pen.glyph()
    # espaço não separável igual ao espaço
    if 0x20 in cmap and 0xA0 not in cmap:
        cmap[0xA0] = cmap[0x20]
    nd = TTGlyphPen(None).glyph()
    outlines['.notdef'] = nd
    widths['.notdef'] = widths.get(cmap.get(0x20, ''), 3)

    upm = (ph - strike['leading']) * K    # em = altura da célula menos o espaçamento interno
    fb = FontBuilder(upm, isTTF=True)
    fb.setupGlyphOrder(names)
    fb.setupCharacterMap(cmap)
    fb.setupGlyf(outlines)
    fb.setupHorizontalMetrics({n: (widths[n] * K, 0) for n in names})
    fb.setupHorizontalHeader(ascent=asc * K, descent=-(ph - asc) * K)
    style = 'Bold' if bold else 'Regular'
    fb.setupNameTable({'familyName': family, 'styleName': style,
                       'uniqueFontIdentifier': f'{family} {style} (fon2ttf)',
                       'fullName': f'{family} {style}', 'psName': (family + '-' + style).replace(' ', ''),
                       'copyright': 'Convertido de sserife.fon do Wine (LGPL 2.1+)'})
    fb.setupOS2(sTypoAscender=asc * K, sTypoDescender=-(ph - asc) * K, sTypoLineGap=0,
                usWinAscent=asc * K, usWinDescent=(ph - asc) * K,
                usWeightClass=700 if bold else 400, fsSelection=0x20 if bold else 0x40)
    fb.setupPost()
    fb.font['head'].macStyle = 1 if bold else 0
    fb.save(out)


def main():
    a = [x for x in sys.argv[1:] if not x.startswith('--')]
    bold = '--bold' in sys.argv
    src, dst, family = a[0], a[1], a[2]
    pts = int(a[3]) if len(a) > 3 else 8
    strikes = [parse_fnt(s) for s in read_strikes(src)]
    strike = next(s for s in strikes if s['points'] == pts)
    build(strike, family, bold, dst)
    print(f'{dst}: {family} {"Bold" if bold else "Regular"}, {pts} pt, em {strike["height"] - strike["leading"]} px')


if __name__ == '__main__':
    main()
