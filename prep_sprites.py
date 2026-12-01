#!/usr/bin/env python3
# Gera sprites.raw (atlas 1024x768 ou 1024x1024, 0xAARRGGBB big-endian) a partir da imagem com os 12 personagens.
import sys
import numpy as np
from PIL import Image
from scipy import ndimage

SRC = sys.argv[1] if len(sys.argv) > 1 else "121441.png"
OUT = sys.argv[2] if len(sys.argv) > 2 else "sprites.raw"
NAMES = ["Vampiro","Arqueiro","Mago","Cavaleiro","Caçadora","Ceifador",
         "Esqueleto","Médico da Peste","Bárbaro","Necromante","Bruxa","Anjo"]
CELL, SCALE = 80, 0.75
AW, AH = 1024, 768
PORT = 128

im = Image.open(SRC).convert("RGBA")
a = np.array(im)
alpha = a[:, :, 3] > 40
cols = [(0,256),(256,512),(512,768),(768,1024),(1024,1280),(1280,1536)]
strips = [(282,490),(778,1010)]          # linha de cima / de baixo dos personagens
frame_y = [(10,224),(512,728)]            # molduras dos retratos

def boxes_in(x0,x1,y0,y1,minh=40):
    sub = alpha[y0:y1, x0:x1]
    lab, n = ndimage.label(ndimage.binary_dilation(sub, iterations=3))
    out = []
    for o in ndimage.find_objects(lab):
        b = (o[1].start+x0, o[0].start+y0, o[1].stop+x0, o[0].stop+y0)
        if b[3]-b[1] >= minh and b[2]-b[0] >= 20:
            out.append(b)
    return sorted(out, key=lambda b: b[0])

def thirds(x0,x1,y0,y1):
    sub = alpha[y0:y1, x0:x1]
    xs = np.where(sub.any(0))[0]
    bx0, bx1 = xs.min()+x0, xs.max()+1+x0
    prof = alpha[y0:y1, :].sum(0).astype(float)
    cuts = [bx0]
    for i in (1, 2):
        t = int(bx0 + (bx1-bx0)*i/3.0)
        lo, hi = t-22, t+22
        cuts.append(lo + int(np.argmin(prof[lo:hi])))
    cuts.append(bx1)
    res = []
    for i in range(3):
        sx0, sx1 = cuts[i], cuts[i+1]
        s2 = alpha[y0:y1, sx0:sx1]
        yy = np.where(s2.any(1))[0]; xx = np.where(s2.any(0))[0]
        res.append((sx0+xx.min(), y0+yy.min(), sx0+xx.max()+1, y0+yy.max()+1))
    return res

def bleed(rgba):
    arr = np.array(rgba)
    op = arr[:,:,3] > 8
    if op.any() and (~op).any():
        idx = ndimage.distance_transform_edt(~op, return_distances=False, return_indices=True)
        arr[:,:,:3] = arr[idx[0], idx[1], :3]
    return Image.fromarray(arr)

def to_cell(box):
    spr = im.crop(box)
    w, h = spr.size
    ns = (max(1,round(w*SCALE)), max(1,round(h*SCALE)))
    spr = spr.convert("RGBa").resize(ns, Image.LANCZOS).convert("RGBA")
    arr = np.array(spr)
    # centro horizontal pelos pes (40% de baixo), para os quadros nao tremerem
    low = arr[int(ns[1]*0.6):, :, 3] > 40
    xs = np.where(low.any(0))[0]
    cx = (xs.min()+xs.max())/2.0 if len(xs) else ns[0]/2.0
    cell = Image.new("RGBA", (CELL, CELL), (0,0,0,0))
    px = int(round(CELL/2 - cx)); py = CELL - 3 - ns[1]
    px = max(0, min(CELL-ns[0], px)); py = max(0, py)
    cell.paste(spr, (px, py))
    return cell

atlas = Image.new("RGBA", (AW, AH), (0,0,0,0))
for c in range(12):
    x0, x1 = cols[c % 6]
    row = c // 6
    frames = []
    for si, (y0, y1) in enumerate(strips if row == 0 else strips):
        pass
    # linhas de sprites do personagem: bloco de cima (c<6) usa y 282-490, o de baixo (c>=6) usa 778-1010
    y0, y1 = strips[row]
    bx = boxes_in(x0, x1, y0, y1)
    mid = (y0 + y1) / 2.0
    top = [b for b in bx if (b[1]+b[3])/2 < mid]
    bot = [b for b in bx if (b[1]+b[3])/2 >= mid]
    if len(top) != 3 or len(bot) != 3:
        print("grade fixa para", NAMES[c], len(top), len(bot))
        top = thirds(x0, x1, y0, int(mid)); bot = thirds(x0, x1, int(mid), y1)
    for f, b in enumerate(top + bot):
        cell = to_cell(b)
        k = c*6 + f
        atlas.paste(bleed(cell), ((k % 12)*CELL, (k // 12)*CELL))
    # retrato
    fy0, fy1 = frame_y[row]
    pb = boxes_in(x0, x1, fy0, fy1, minh=100)
    pb = max(pb, key=lambda b: (b[2]-b[0])*(b[3]-b[1]))
    por = im.crop(pb).convert("RGBa").resize((PORT, PORT), Image.LANCZOS).convert("RGBA")
    atlas.paste(bleed(por), ((c % 8)*PORT, 512 + (c // 8)*PORT))

atlas.save("atlas_preview.png")
arr = np.array(atlas)
argb = (arr[:,:,3].astype(">u4") << 24) | (arr[:,:,0].astype(">u4") << 16) | (arr[:,:,1].astype(">u4") << 8) | arr[:,:,2].astype(">u4")
open(OUT, "wb").write(argb.astype(">u4").tobytes())
print("ok", OUT, argb.size*4, "bytes")
