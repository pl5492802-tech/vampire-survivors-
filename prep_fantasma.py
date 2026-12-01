#!/usr/bin/env python3
# Cola os 8 quadros do fantasma (imagem 121481.png) no atlas sprites.raw (1024x1024), em celulas de 80x80 a partir de y=848.
# Uso: prep_fantasma.py [imagem.png] [sprites.raw]
import sys
import numpy as np
from PIL import Image
from scipy import ndimage

SRC = sys.argv[1] if len(sys.argv) > 1 else "121481.png"
RAW = sys.argv[2] if len(sys.argv) > 2 else "sprites.raw"
AW, AH, CELL, OY = 1024, 1024, 80, 848

im = Image.open(SRC).convert("RGBA")
op = np.array(im)[:, :, 3] > 40
lab, n = ndimage.label(ndimage.binary_dilation(op, iterations=6))
boxes = []
for o in ndimage.find_objects(lab):
    ys, xs = np.where(op[o])
    b = (o[1].start + xs.min(), o[0].start + ys.min(), o[1].start + xs.max() + 1, o[0].start + ys.max() + 1)
    if b[3] - b[1] > 100:
        boxes.append(b)
boxes.sort(key=lambda b: (round(b[1] / 300), b[0]))
assert len(boxes) == 8, len(boxes)
scale = (CELL - 4) / max(max(b[3] - b[1], b[2] - b[0]) for b in boxes)

data = np.fromfile(RAW, dtype=">u4")
assert data.size == AW * AH, "rode prep_esqueleto.py antes (atlas 1024x1024)"
atlas = np.zeros((AH, AW, 4), np.uint8)
atlas[:, :, 3] = (data.reshape(AH, AW) >> 24) & 255
atlas[:, :, 0] = (data.reshape(AH, AW) >> 16) & 255
atlas[:, :, 1] = (data.reshape(AH, AW) >> 8) & 255
atlas[:, :, 2] = data.reshape(AH, AW) & 255
atlas[OY:OY + CELL] = 0

def bleed(arr):
    o = arr[:, :, 3] > 8
    if o.any() and (~o).any():
        idx = ndimage.distance_transform_edt(~o, return_distances=False, return_indices=True)
        arr[:, :, :3] = arr[idx[0], idx[1], :3]
    return arr

for k, b in enumerate(boxes):
    spr = im.crop(b)
    ns = (max(1, round(spr.width * scale)), max(1, round(spr.height * scale)))
    spr = spr.convert("RGBa").resize(ns, Image.LANCZOS).convert("RGBA")
    cell = Image.new("RGBA", (CELL, CELL), (0, 0, 0, 0))
    cell.paste(spr, ((CELL - ns[0]) // 2, (CELL - ns[1]) // 2))
    atlas[OY:OY + CELL, k * CELL:(k + 1) * CELL] = bleed(np.array(cell))

argb = (atlas[:, :, 3].astype(">u4") << 24) | (atlas[:, :, 0].astype(">u4") << 16) | (atlas[:, :, 1].astype(">u4") << 8) | atlas[:, :, 2].astype(">u4")
open(RAW, "wb").write(argb.astype(">u4").tobytes())
Image.fromarray(atlas).save("atlas_preview.png")
print("ok", RAW)
