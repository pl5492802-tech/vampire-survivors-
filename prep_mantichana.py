#!/usr/bin/env python3
# ATENCAO: sprites.raw e mapa.raw usam pixels de 32 bits em BIG-endian (bytes A,R,G,B, como o Xbox 360 le); os scripts leem/gravam ">u4".
# Insere 8 quadros da Mantichana (grade 4x2, fundo preto) no atlas sprites.raw em y=1344.
import sys
import numpy as np
from PIL import Image
from scipy import ndimage
SRC = sys.argv[1] if len(sys.argv) > 1 else 'mantichana.png'
RAW = sys.argv[2] if len(sys.argv) > 2 else 'sprites.raw'
AW, OLD_H, NEW_H, CELL, OY = 1024, 1344, 1424, 80, 1344
im = Image.open(SRC).convert('RGB')
a = np.array(im)
# Remove fundo preto conectado às bordas, preservando pixels escuros internos.
dark = np.max(a, axis=2) <= 3
lab, _ = ndimage.label(dark)
edge = set(np.unique(np.concatenate([lab[0], lab[-1], lab[:, 0], lab[:, -1]]))) - {0}
bg = np.isin(lab, list(edge))
alpha = ndimage.binary_fill_holes(~bg).astype(np.uint8) * 255
rgba = Image.fromarray(np.dstack([a, alpha]), 'RGBA')
raw = np.fromfile(RAW, dtype='>u4')
if raw.size % AW or raw.size // AW < NEW_H:
    raise ValueError(f'Atlas inesperado: {raw.size}')
old = raw.reshape(-1, AW)  # so a regiao y=1344..1424 e reescrita
full = old.copy()
atlas = np.empty((full.shape[0], AW, 4), np.uint8)
atlas[:,:,3] = (full >> 24) & 255
atlas[:,:,0] = (full >> 16) & 255
atlas[:,:,1] = (full >> 8) & 255
atlas[:,:,2] = full & 255
h,w = a.shape[:2]
for k in range(8):
    row,col = divmod(k,4)
    x0,x1 = round(col*w/4),round((col+1)*w/4)
    y0,y1 = round(row*h/2),round((row+1)*h/2)
    cell = rgba.crop((x0,y0,x1,y1))
    # recorta apenas o conteúdo não transparente
    bb = cell.getbbox()
    if not bb: raise ValueError(f'Quadro vazio: {k}')
    cell = cell.crop(bb)
    cell.thumbnail((CELL-6,CELL-6), Image.Resampling.LANCZOS)
    dst = Image.new('RGBA',(CELL,CELL),(0,0,0,0))
    dst.alpha_composite(cell,((CELL-cell.width)//2,(CELL-cell.height)//2))
    arr=np.array(dst); opaque=arr[:,:,3]>8
    if opaque.any():
        idx=ndimage.distance_transform_edt(~opaque,return_distances=False,return_indices=True)
        arr[:,:,:3]=arr[idx[0],idx[1],:3]
    atlas[OY:OY+CELL,k*CELL:(k+1)*CELL]=arr
argb=(atlas[:,:,3].astype('>u4')<<24)|(atlas[:,:,0].astype('>u4')<<16)|(atlas[:,:,1].astype('>u4')<<8)|atlas[:,:,2].astype('>u4')
argb.astype('>u4').tofile(RAW)
Image.fromarray(atlas).save('atlas_preview.png')
print('ok: 8 quadros da Mantichana inseridos em y=1344; atlas 1024x1424')
