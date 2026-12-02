#!/usr/bin/env python3
# Cola a moldura do inventario (hud_inventario.png) no atlas sprites.raw em y=1808:
#  - moldura das armas/passivas (2 linhas x 6 slots), 398x127, em x=0
#  - painel LV / moedas / abates, 128x108, em x=400
# Os icones de exemplo e os numeros da imagem sao apagados (o jogo desenha os de verdade).
# Rode depois de prep_gemas.py. O atlas passa de 1024x1808 para 1024x1936.
import sys
import numpy as np
from PIL import Image
RAW = sys.argv[1] if len(sys.argv) > 1 else 'sprites.raw'
SRC = sys.argv[2] if len(sys.argv) > 2 else 'hud_inventario.png'
AW, OLD_H, NEW_H, OY = 1024, 1808, 1936, 1808
im = Image.open(SRC).convert('RGBA'); a = np.array(im)
slot = a[385, 400, :3].copy()            # cor do interior de um slot vazio
def fill(x0, y0, x1, y1, col): a[y0:y1, x0:x1, :3] = col; a[y0:y1, x0:x1, 3] = 255
fill(192, 346, 300, 442, slot)           # icone de exemplo (espadas), linha 1
fill(192, 488, 300, 584, slot)           # icone de exemplo (asa), linha 2
panel = a[440, 1480, :3].copy()          # cor do painel da direita
fill(1205, 335, 1440, 410, panel)        # "LV 1"
fill(1320, 440, 1470, 500, panel)        # numero das moedas
fill(1320, 520, 1470, 580, panel)        # numero de abates
im = Image.fromarray(a, 'RGBA')
left = im.crop((143, 292, 1190, 625)).resize((398, 127), Image.Resampling.LANCZOS)
right = im.crop((1190, 318, 1526, 602)).resize((128, 108), Image.Resampling.LANCZOS)
raw = np.fromfile(RAW, dtype='<u4')
if raw.size == AW * NEW_H: raw = raw[:AW * OLD_H]
if raw.size != AW * OLD_H: raise ValueError(f'Atlas inesperado: {raw.size}; esperado {AW*OLD_H}')
full = np.zeros((NEW_H, AW), dtype='<u4'); full[:OLD_H] = raw.reshape(OLD_H, AW)
atlas = np.empty((NEW_H, AW, 4), np.uint8)
atlas[:,:,3] = (full >> 24) & 255; atlas[:,:,0] = (full >> 16) & 255
atlas[:,:,1] = (full >> 8) & 255;  atlas[:,:,2] = full & 255
for img, x in ((left, 0), (right, 400)):
    arr = np.array(img); arr[:,:,3] = np.where(arr[:,:,3] > 100, 255, 0)
    atlas[OY:OY + arr.shape[0], x:x + arr.shape[1]] = arr
argb = (atlas[:,:,3].astype('<u4')<<24)|(atlas[:,:,0].astype('<u4')<<16)|(atlas[:,:,1].astype('<u4')<<8)|atlas[:,:,2].astype('<u4')
argb.astype('<u4').tofile(RAW)
Image.fromarray(atlas).save('atlas_preview.png')
print('ok: moldura do inventario em y=1808; atlas 1024x1936')
