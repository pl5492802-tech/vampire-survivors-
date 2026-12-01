#!/usr/bin/env python3
# Insere os 8 quadros do morcego gigante no atlas sprites.raw.
# Uso: python prep_morcego.py [imagem.png] [sprites.raw]
import sys
import numpy as np
from PIL import Image
from scipy import ndimage

SRC = sys.argv[1] if len(sys.argv) > 1 else "morcego_gigante.png"
RAW = sys.argv[2] if len(sys.argv) > 2 else "sprites.raw"
AW, CELL, AH = 1024, 80, 1344
OX, OY = 0, 640

im = Image.open(SRC).convert("RGBA")
a = np.array(im)
h, w = a.shape[:2]
# A arte vem em grade 4x2 sobre fundo preto. Remove apenas o fundo quase preto.
a[:, :, 3] = np.where(np.max(a[:, :, :3], axis=2) > 22, 255, 0).astype(np.uint8)
im = Image.fromarray(a)

# Extrai a caixa visível de cada célula da grade, preservando a ordem de animação.
boxes = []
for row in range(2):
    for col in range(4):
        x0, x1 = round(col * w / 4), round((col + 1) * w / 4)
        y0, y1 = round(row * h / 2), round((row + 1) * h / 2)
        mask = a[y0:y1, x0:x1, 3] > 0
        ys, xs = np.where(mask)
        if len(xs) == 0:
            raise ValueError(f"Quadro vazio: linha {row}, coluna {col}")
        boxes.append((x0 + xs.min(), y0 + ys.min(), x0 + xs.max() + 1, y0 + ys.max() + 1))

raw = np.fromfile(RAW, dtype=">u4")
if raw.size != AW * AH:
    raise ValueError(f"Atlas inesperado: {raw.size} pixels; esperado {AW * AH}")
data = raw.reshape(AH, AW)
atlas = np.empty((AH, AW, 4), np.uint8)
atlas[:, :, 3] = (data >> 24) & 255
atlas[:, :, 0] = (data >> 16) & 255
atlas[:, :, 1] = (data >> 8) & 255
atlas[:, :, 2] = data & 255

for k, box in enumerate(boxes):
    spr = im.crop(box)
    spr.thumbnail((CELL - 6, CELL - 6), Image.Resampling.LANCZOS)
    cell = Image.new("RGBA", (CELL, CELL), (0, 0, 0, 0))
    cell.alpha_composite(spr, ((CELL - spr.width) // 2, (CELL - spr.height) // 2))
    arr = np.array(cell)
    opaque = arr[:, :, 3] > 8
    if opaque.any():
        idx = ndimage.distance_transform_edt(~opaque, return_distances=False, return_indices=True)
        arr[:, :, :3] = arr[idx[0], idx[1], :3]
    x, y = OX + k * CELL, OY
    atlas[y:y + CELL, x:x + CELL] = arr

argb = (atlas[:, :, 3].astype(">u4") << 24) | (atlas[:, :, 0].astype(">u4") << 16) | (atlas[:, :, 1].astype(">u4") << 8) | atlas[:, :, 2].astype(">u4")
argb.tofile(RAW)
Image.fromarray(atlas).save("atlas_preview.png")
print("ok: 8 quadros do morcego gigante inseridos em x=0..640, y=640")
