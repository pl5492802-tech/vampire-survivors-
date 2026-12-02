#!/usr/bin/env python3
# Insere os 20 icones (grade 5x4 em icones.png) no atlas sprites.raw, em y=1584 (12 por linha, celulas 80x80).
# Ordem: 0-7 armas (Varinha, Facas, Livro, Alho, Relampago, Fogo, Pentagrama, Chicote),
#        8-18 passivos (Espinafre, Asas, Ima, Coracao Vazio, Tomo Rapido, Coracao Vital, Candelabrador,
#        Bracadeira, Feitico, Duplicador, Coroa), 19 Frango.  Rode depois de prep_reaper.py.
import sys
import numpy as np
from PIL import Image
from scipy import ndimage
SRC = sys.argv[1] if len(sys.argv) > 1 else 'icones.png'
RAW = sys.argv[2] if len(sys.argv) > 2 else 'sprites.raw'
AW, OLD_H, NEW_H, CELL, OY = 1024, 1584, 1744, 80, 1584
im = Image.open(SRC).convert('RGB')
a = np.array(im).astype(int)
border = (a[:,:,0] > 200) & (a[:,:,1] > 120) & (a[:,:,1] < 200) & (a[:,:,2] < 60)
lab, _ = ndimage.label(ndimage.binary_closing(border, iterations=2))
boxes = [o for o in ndimage.find_objects(lab) if (o[0].stop-o[0].start) > 150 and (o[1].stop-o[1].start) > 150]
if len(boxes) != 20: raise ValueError(f'esperava 20 icones, achei {len(boxes)}')
boxes.sort(key=lambda o: (round(o[0].start / 100), o[1].start))
raw = np.fromfile(RAW, dtype='>u4')
if raw.size == AW * NEW_H: raw = raw[:AW * OLD_H]          # ja tinha icones: refaz
if raw.size != AW * OLD_H: raise ValueError(f'Atlas inesperado: {raw.size}')
full = np.zeros((NEW_H, AW), dtype='>u4'); full[:OLD_H] = raw.reshape(OLD_H, AW)
atlas = np.empty((NEW_H, AW, 4), np.uint8)
atlas[:,:,3] = (full >> 24) & 255; atlas[:,:,0] = (full >> 16) & 255
atlas[:,:,1] = (full >> 8) & 255;  atlas[:,:,2] = full & 255
for k, o in enumerate(boxes):
    sub = np.array(im)[o]
    m = ndimage.binary_closing(border[o], iterations=2)
    alpha = ndimage.binary_fill_holes(m).astype(np.uint8) * 255
    rgba = Image.fromarray(np.dstack([sub, alpha]).astype(np.uint8), 'RGBA').resize((CELL, CELL), Image.Resampling.LANCZOS)
    row, col = divmod(k, 12)
    atlas[OY + row*CELL:OY + (row+1)*CELL, col*CELL:(col+1)*CELL] = np.array(rgba)
argb = (atlas[:,:,3].astype('>u4')<<24)|(atlas[:,:,0].astype('>u4')<<16)|(atlas[:,:,1].astype('>u4')<<8)|atlas[:,:,2].astype('>u4')
argb.astype('>u4').tofile(RAW)
Image.fromarray(atlas).save('atlas_preview.png')
print('ok: 20 icones inseridos em y=1584; atlas 1024x1744')
