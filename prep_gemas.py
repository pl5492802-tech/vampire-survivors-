#!/usr/bin/env python3
# Insere 5 sprites de itens (celulas 64x64) no atlas sprites.raw em y=1744:
# 0 gema verde (1 XP), 1 gema azul (2 XP), 2 gema vermelha (5 XP), 3 frango, 4 moeda.
# Rode depois de prep_icones.py. O atlas passa de 1024x1744 para 1024x1808.
import sys
import numpy as np
from PIL import Image
from scipy import ndimage
RAW = sys.argv[1] if len(sys.argv) > 1 else 'sprites.raw'
AW, OLD_H, NEW_H, CELL, OY = 1024, 1744, 1808, 64, 1744

def halves(path):
    im = Image.open(path).convert('RGBA'); w, h = im.size
    return [im.crop((0, 0, w // 2, h)), im.crop((w // 2, 0, w, h))]

srcs = [Image.open('gema_verde.png').convert('RGBA')] + halves('gemas_vermelha_azul.png')[::-1] + halves('frango_moeda.png')
# ordem: verde, azul (direita), vermelha (esquerda), frango, moeda
raw = np.fromfile(RAW, dtype='<u4')
if raw.size == AW * NEW_H: raw = raw[:AW * OLD_H]
if raw.size != AW * OLD_H: raise ValueError(f'Atlas inesperado: {raw.size}; esperado {AW*OLD_H}')
full = np.zeros((NEW_H, AW), dtype='<u4'); full[:OLD_H] = raw.reshape(OLD_H, AW)
atlas = np.empty((NEW_H, AW, 4), np.uint8)
atlas[:,:,3] = (full >> 24) & 255; atlas[:,:,0] = (full >> 16) & 255
atlas[:,:,1] = (full >> 8) & 255;  atlas[:,:,2] = full & 255
for k, im in enumerate(srcs):
    a = np.array(im); a[:,:,3] = np.where(a[:,:,3] > 40, 255, 0)
    im = Image.fromarray(a, 'RGBA'); bb = im.getbbox()
    if not bb: raise ValueError(f'sprite vazio: {k}')
    im = im.crop(bb); im.thumbnail((CELL - 4, CELL - 4), Image.Resampling.LANCZOS)
    dst = Image.new('RGBA', (CELL, CELL), (0, 0, 0, 0))
    dst.alpha_composite(im, ((CELL - im.width) // 2, (CELL - im.height) // 2))
    arr = np.array(dst); op = arr[:,:,3] > 8
    idx = ndimage.distance_transform_edt(~op, return_distances=False, return_indices=True)
    arr[:,:,:3] = arr[idx[0], idx[1], :3]
    atlas[OY:OY + CELL, k * CELL:(k + 1) * CELL] = arr
argb = (atlas[:,:,3].astype('<u4')<<24)|(atlas[:,:,0].astype('<u4')<<16)|(atlas[:,:,1].astype('<u4')<<8)|atlas[:,:,2].astype('<u4')
argb.astype('<u4').tofile(RAW)
Image.fromarray(atlas).save('atlas_preview.png')
print('ok: 5 itens inseridos em y=1744; atlas 1024x1808')
