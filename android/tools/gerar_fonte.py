#!/usr/bin/env python3
"""Gera app/src/main/res/font/pixel.ttf, a fonte de pixels da tela inicial.

Os desenhos vêm de snesrecomp/runner/src/snes_overlay_font_latin1.h (font8x8_basic, domínio público, mais os acentos da
engine). Cada pixel da fonte vale 64 unidades e o "em" tem 16 pixels: com textSize = 16 * n, cada pixel ocupa n x n.

uso: python android/tools/gerar_fonte.py
"""
import re
import struct
from pathlib import Path

ANDROID = Path(__file__).resolve().parents[1]
FONTE = ANDROID.parent / "snesrecomp/runner/src/snes_overlay_font_latin1.h"
SAIDA = ANDROID / "app/src/main/res/font/pixel.ttf"
PX, EM, SUBIDA, DESCIDA = 64, 1024, 10, 2  # a linha de base fica embaixo da linha 9 da célula de 11
NOME = "BofPixel"


def ler():
    for m in re.finditer(r"\{\{((?:0x[0-9A-Fa-f]{2},?){11})\}, (\d+), (\d+)\}, /\* U\+([0-9A-F]{4})", FONTE.read_text("utf-8")):
        yield int(m[4], 16), [int(v, 16) for v in m[1].split(",")], int(m[2]), int(m[3])


def contornos(linhas, esquerda):
    """Um retângulo por faixa horizontal; faixas iguais em linhas seguidas viram um só."""
    abertos, prontos = {}, []
    for y, bits in enumerate(linhas + [0]):
        faixas, x = set(), 0
        while x < 8:
            if bits >> x & 1:
                fim = x
                while fim < 8 and bits >> fim & 1:
                    fim += 1
                faixas.add((x, fim))
                x = fim
            x += 1
        for f in [f for f in abertos if f not in faixas]:
            prontos.append((f[0] - esquerda, SUBIDA - y, f[1] - esquerda, SUBIDA - abertos.pop(f)))
        for f in faixas:
            abertos.setdefault(f, y)
    return prontos


def glifo(rets):
    if not rets:
        return b""
    pts = []
    for x0, y0, x1, y1 in rets:
        pts += [(x0 * PX, y0 * PX), (x0 * PX, y1 * PX), (x1 * PX, y1 * PX), (x1 * PX, y0 * PX)]
    xs, ys = [p[0] for p in pts], [p[1] for p in pts]
    dados = struct.pack(">hhhhh", len(rets), min(xs), min(ys), max(xs), max(ys))
    dados += b"".join(struct.pack(">H", i * 4 + 3) for i in range(len(rets))) + struct.pack(">H", 0) + b"\x01" * len(pts)
    for eixo in (xs, ys):
        dados += b"".join(struct.pack(">h", b - a) for a, b in zip([0] + eixo, eixo))
    return dados + b"\0" * (-len(dados) % 4)


def main():
    letras = sorted(ler())
    codigos = [c for c, *_ in letras]
    assert codigos == [*range(0x20, 0x7F), *range(0xA0, 0x100)], codigos  # Latin-1 sem os códigos de controle
    glifos = [glifo([(0, 0, 5, 7)])] + [glifo(contornos(l, e)) for _, l, e, _ in letras]
    avancos = [6] + [a for *_, a in letras]
    n = len(glifos)
    loca = [0]
    for g in glifos:
        loca.append(loca[-1] + len(g))
    primeiro, ultimo = codigos[0], codigos[-1]
    # Segmentos do cmap: (fim, início, diferença até o número do glifo)
    segs = [(0x7E, 0x20, 1 - 0x20), (0xFF, 0xA0, 1 + 95 - 0xA0), (0xFFFF, 0xFFFF, 1)]
    cmap4 = struct.pack(">HHHHHHH", 4, 16 + 8 * len(segs), 0, 2 * len(segs), 4, 1, 2)
    cmap4 += struct.pack(">3HH3H3h3H", *[s[0] for s in segs], 0, *[s[1] for s in segs], *[s[2] for s in segs], 0, 0, 0)
    nomes = [(i, t.encode("utf-16-be")) for i, t in ((1, NOME), (2, "Regular"), (3, NOME), (4, NOME), (5, "Version 1.0"), (6, NOME))]
    registros, textos = b"", b""
    for i, t in nomes:
        registros += struct.pack(">HHHHHH", 3, 1, 0x409, i, len(t), len(textos))
        textos += t
    sobe, desce, largura = SUBIDA * PX, DESCIDA * PX, max(avancos) * PX
    tabelas = {
        b"OS/2": struct.pack(">HhHHHhhhhhhhhhhh10s4I4sHHHhhhHHII", 3, 448, 400, 5, 0, *[0] * 11, bytes(10), 3, 0, 0, 0, b"BOFR",
                             0x40, primeiro, ultimo, sobe, -desce, 0, sobe, desce, 1, 0) + struct.pack(">hhHHH", 5 * PX, 7 * PX, 0, 32, 0),
        b"cmap": struct.pack(">HHHHI", 0, 1, 3, 1, 12) + cmap4,
        b"glyf": b"".join(glifos),
        b"head": struct.pack(">IIIIHHQQhhhhHHhhh", 0x10000, 0x10000, 0, 0x5F0F3CF5, 3, EM, 0, 0, 0, -desce, largura, sobe, 0, 8, 2, 1, 0),
        b"hhea": struct.pack(">IhhhHhhhhhh8xhH", 0x10000, sobe, -desce, 0, largura, 0, 0, largura, 1, 0, 0, 0, n),
        b"hmtx": b"".join(struct.pack(">Hh", a * PX, struct.unpack(">h", g[2:4])[0] if g else 0) for a, g in zip(avancos, glifos)),
        b"loca": struct.pack(f">{n + 1}I", *loca),
        b"maxp": struct.pack(">IHHHHHHHHHHHHHH", 0x10000, n, 256, 64, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0),
        b"name": struct.pack(">HHH", 0, len(nomes), 6 + 12 * len(nomes)) + registros + textos,
        b"post": struct.pack(">IIhhI16x", 0x30000, 0, -PX, PX, 0),
    }

    def soma(b):
        b += b"\0" * (-len(b) % 4)
        return sum(struct.unpack(f">{len(b) // 4}I", b)) & 0xFFFFFFFF

    q = len(tabelas)
    desloc, indice, corpo = 12 + 16 * q, b"", b""
    for tag, d in sorted(tabelas.items()):
        indice += tag + struct.pack(">III", soma(d), desloc + len(corpo), len(d))
        corpo += d + b"\0" * (-len(d) % 4)
    arq = bytearray(struct.pack(">IHHHH", 0x10000, q, 128, 3, q * 16 - 128) + indice + corpo)
    i = arq.index(b"head")
    pos = struct.unpack(">I", arq[i + 8:i + 12])[0]
    arq[pos + 8:pos + 12] = struct.pack(">I", (0xB1B0AFBA - soma(bytes(arq))) & 0xFFFFFFFF)
    SAIDA.parent.mkdir(parents=True, exist_ok=True)
    SAIDA.write_bytes(arq)
    print(SAIDA, len(arq), "bytes")


main()
