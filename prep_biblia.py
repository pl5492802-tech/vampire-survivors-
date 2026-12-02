#!/usr/bin/env python3
# Cola os 24 quadros do Livro Sagrado (biblia.png = imagem 121919.png) no atlas sprites.raw em y=1936.
# Celulas de 96x96, 10 por linha (3 linhas), na ordem de leitura da imagem (fechado -> gira -> abre).
# Todos os quadros usam a MESMA escala (o livro aberto e maior que o fechado, como no original).
# Tambem troca o livro dentro do icone da arma (icone 2, y=1584), mantendo a moldura dourada.
# Rode depois de prep_hud.py. O atlas passa de 1024x1936 para 1024x2224.
import sys
import numpy as np
from PIL import Image
from scipy import ndimage
RAW = sys.argv[1] if len(sys.argv) > 1 else 'sprites.raw'
SRC = sys.argv[2] if len(sys.argv) > 2 else 'biblia.png'
AW, OLD_H, NEW_H, OY = 1024, 1936, 2224, 1936
CELL, PER_ROW, FRAMES = 96, 10, 24

src = np.array(Image.open(SRC).convert('RGBA'))
m = src[:, :, 3] > 40
lab, n = ndimage.label(ndimage.binary_dilation(m, iterations=6))
boxes = []
for i, sl in enumerate(ndimage.find_objects(lab)):
    sub = m[sl] & (lab[sl] == i + 1)
    if sub.sum() < 400:
        continue
    ys, xs = np.nonzero(sub)
    boxes.append((sl[1].start + xs.min(), sl[0].start + ys.min(), sl[1].start + xs.max() + 1, sl[0].start + ys.max() + 1))
boxes.sort(key=lambda b: ((b[1] + b[3]) // 2 // 250, b[0]))
if len(boxes) != FRAMES:
    raise ValueError(f'esperava {FRAMES} quadros, achei {len(boxes)}')
scale = (CELL - 4) / max(max(b[2] - b[0], b[3] - b[1]) for b in boxes)

raw = np.fromfile(RAW, dtype='<u4')
if raw.size == AW * NEW_H: raw = raw[:AW * OLD_H]
if raw.size != AW * OLD_H: raise ValueError(f'Atlas inesperado: {raw.size}; esperado {AW*OLD_H}')
full = np.zeros((NEW_H, AW), dtype='<u4'); full[:OLD_H] = raw.reshape(OLD_H, AW)
atlas = np.empty((NEW_H, AW, 4), np.uint8)
atlas[:, :, 3] = (full >> 24) & 255; atlas[:, :, 0] = (full >> 16) & 255
atlas[:, :, 1] = (full >> 8) & 255;  atlas[:, :, 2] = full & 255
atlas[OY:] = 0

for k, (x0, y0, x1, y1) in enumerate(boxes):
    crop = src[y0:y1, x0:x1].copy()
    crop[:, :, 3] = np.where(crop[:, :, 3] > 40, 255, 0)
    # cor dos pixels transparentes = cor do vizinho opaco (sem halo escuro ao redimensionar)
    op = crop[:, :, 3] > 0
    idx = ndimage.distance_transform_edt(~op, return_distances=False, return_indices=True)
    crop[:, :, :3] = crop[idx[0], idx[1], :3]
    im = Image.fromarray(crop, 'RGBA')
    im = im.resize((max(1, round(im.width * scale)), max(1, round(im.height * scale))), Image.Resampling.LANCZOS)
    dst = Image.new('RGBA', (CELL, CELL), (0, 0, 0, 0))
    dst.alpha_composite(im, ((CELL - im.width) // 2, (CELL - im.height) // 2))
    arr = np.array(dst); op = arr[:, :, 3] > 8
    idx = ndimage.distance_transform_edt(~op, return_distances=False, return_indices=True)
    arr[:, :, :3] = arr[idx[0], idx[1], :3]
    cx, cy = (k % PER_ROW) * CELL, OY + (k // PER_ROW) * CELL
    atlas[cy:cy + CELL, cx:cx + CELL] = arr

# Icone da arma (tela de nivel / inventario): o livro fechado (quadro 0) DENTRO da moldura dourada do icone 2
# (celulas de 80x80, y=1584). O miolo da moldura e preenchido com a cor de fundo dela e o livro vai por cima.
ICON, ICON_Y, ICON_IDX, INSET = 80, 1584, 2, 7
cell = atlas[ICON_Y:ICON_Y + ICON, ICON_IDX * ICON:(ICON_IDX + 1) * ICON].copy()
inner_bg = np.median(cell[9:13, 30:50].reshape(-1, 4), axis=0).astype(np.uint8)
cell[INSET:ICON - INSET, INSET:ICON - INSET] = inner_bg
x0, y0, x1, y1 = boxes[0]
ic = src[y0:y1, x0:x1].copy()
ic[:, :, 3] = np.where(ic[:, :, 3] > 40, 255, 0)
op = ic[:, :, 3] > 0
idx = ndimage.distance_transform_edt(~op, return_distances=False, return_indices=True)
ic[:, :, :3] = ic[idx[0], idx[1], :3]
im = Image.fromarray(ic, 'RGBA'); im.thumbnail((50, 50), Image.Resampling.LANCZOS)
base = Image.fromarray(cell, 'RGBA'); base.alpha_composite(im, ((ICON - im.width) // 2, (ICON - im.height) // 2))
atlas[ICON_Y:ICON_Y + ICON, ICON_IDX * ICON:(ICON_IDX + 1) * ICON] = np.array(base)

argb = (atlas[:, :, 3].astype('<u4') << 24) | (atlas[:, :, 0].astype('<u4') << 16) | (atlas[:, :, 1].astype('<u4') << 8) | atlas[:, :, 2].astype('<u4')
argb.astype('<u4').tofile(RAW)
Image.fromarray(atlas).save('atlas_preview.png')
print(f'ok: {FRAMES} quadros do Livro Sagrado em y={OY} (celulas {CELL}x{CELL}, {PER_ROW} por linha); atlas 1024x{NEW_H}')
