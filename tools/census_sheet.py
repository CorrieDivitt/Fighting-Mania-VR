#!/usr/bin/env python3
r"""census_sheet.py - read a sprite census (tools/gpu_census.py) and make a
contact sheet of everything the game drew in one shot: each sprite cut out of
the recorded video memory, with its draw order (OT), screen position (x, y on
the 320 x 240 picture), texture page and palette.

    python tools\census_sheet.py 12                 -> logs\census\sheet_012.png
    python tools\census_sheet.py 12 --list          also print every sprite

Needs numpy and Pillow. Positions: the game draws from the screen's centre;
y here is already on the visible picture.
"""
import os, sys, json
CENSUS_DIR = os.path.join("logs", "census")
def s11(v):
    v&=0x7FF
    return v-0x800 if v&0x400 else v
def xy(w): return s11(w&0xFFFF), s11((w>>16)&0xFFFF)
def prims(shot):
    d=json.load(open(os.path.join(CENSUS_DIR, f'shot_{shot:03d}.json')))
    ox=oy=0; tpage=0; out=[]
    for e in d['dump']['entries']:
        w=[int(x,16) for x in e['w']]; op=int(e['op'],16)
        if op==0xE5:
            ox=s11(w[0]&0x7FF); oy=s11((w[0]>>11)&0x7FF); continue
        if op==0xE1: tpage=w[0]&0xFFFF; continue
        rec=None
        if op in (0x2C,0x2D,0x2E,0x2F) and len(w)>=9:
            vs=[xy(w[1]),xy(w[3]),xy(w[5]),xy(w[7])]
            uvs=[(w[2]&0xFF,(w[2]>>8)&0xFF),(w[4]&0xFF,(w[4]>>8)&0xFF),(w[6]&0xFF,(w[6]>>8)&0xFF),(w[8]&0xFF,(w[8]>>8)&0xFF)]
            rec=dict(kind='quadT',clut=w[2]>>16,tpage=w[4]>>16,v=vs,uv=uvs,col=w[0]&0xFFFFFF)
        elif op in (0x24,0x25,0x26,0x27) and len(w)>=7:
            vs=[xy(w[1]),xy(w[3]),xy(w[5])]
            uvs=[(w[2]&0xFF,(w[2]>>8)&0xFF),(w[4]&0xFF,(w[4]>>8)&0xFF),(w[6]&0xFF,(w[6]>>8)&0xFF)]
            rec=dict(kind='triT',clut=w[2]>>16,tpage=w[4]>>16,v=vs,uv=uvs,col=w[0]&0xFFFFFF)
        elif op in (0x64,0x65,0x66,0x67):
            x,y=xy(w[1]); W,H=w[3]&0xFFFF,w[3]>>16
            rec=dict(kind='spr',clut=w[2]>>16,tpage=tpage,v=[(x,y),(x+W,y+H)],uv=[(w[2]&0xFF,(w[2]>>8)&0xFF)],wh=(W,H),col=w[0]&0xFFFFFF)
        elif op in (0x74,0x75,0x76,0x77,0x7C,0x7D,0x7E,0x7F):
            x,y=xy(w[1]); S=8 if op<0x78 else 16
            rec=dict(kind='spr%d'%S,clut=w[2]>>16,tpage=tpage,v=[(x,y),(x+S,y+S)],uv=[(w[2]&0xFF,(w[2]>>8)&0xFF)],col=w[0]&0xFFFFFF)
        elif op in (0x28,0x2A,0x38,0x3A,0x20,0x22,0x30,0x32,0x60,0x62):
            rec=dict(kind='flat%02X'%op,v=[xy(w[1])])
        if rec:
            rec.update(op=op,src=e['src'],ot=e['ot'],ox=ox,oy=oy,seq=e['seq'])
            xs=[p[0] for p in rec['v']]; ys=[p[1] for p in rec['v']]
            rec['box']=(min(xs)+ox, min(ys)+oy, max(xs)+ox, max(ys)+oy)
            out.append(rec)
    return out
def tp(t):  # texture page base x,y, mode
    return ((t&15)*64, ((t>>4)&1)*256 + ((t>>11)&1)*512, (t>>7)&3, (t>>5)&3)
def clutxy(c): return ((c&0x3F)*16, (c>>6)&0x3FF)
import numpy as np
def vram(shot):
    d=json.load(open(os.path.join(CENSUS_DIR, f'shot_{shot:03d}.json')))
    V=np.zeros((1024,1024),dtype=np.uint16)
    for k,name in d['vram_cells'].items():
        cx,cy=map(int,k.split(','))
        a=np.frombuffer(open(os.path.join(CENSUS_DIR, name),'rb').read(),dtype='>u2').reshape(128,128)
        V[cy*128:(cy+1)*128, cx*128:(cx+1)*128]=a
    return V
def rgb(p):
    r=(p&31)<<3; g=((p>>5)&31)<<3; b=((p>>10)&31)<<3
    return r,g,b
def texel(V,tpage,clut,u,v):
    bx,by,mode,_=tp(tpage); cx,cy=clutxy(clut)
    u&=0xFF; v&=0xFF
    if mode==0:
        w=V[(by+v)&1023,(bx+u//4)&1023]; i=(w>>((u&3)*4))&15; p=V[cy,(cx+i)&1023]
    elif mode==1:
        w=V[(by+v)&1023,(bx+u//2)&1023]; i=(w>>((u&1)*8))&255; p=V[cy,(cx+i)&1023]
    else:
        p=V[(by+v)&1023,(bx+u)&1023]
    return p
def sprite_img(V,r):
    from PIL import Image
    uvs=r['uv']
    if r['kind'].startswith('spr'):
        W,H=r.get('wh',(8 if r['kind']=='spr8' else 16,)*2); u0,v0=uvs[0]
        us=range(u0,u0+W); vs=range(v0,v0+H)
    else:
        us_=[a for a,b in uvs]; vs_=[b for a,b in uvs]
        us=range(min(us_),max(us_)+1); vs=range(min(vs_),max(vs_)+1)
    im=Image.new('RGBA',(max(1,len(us)),max(1,len(vs))))
    px=im.load()
    for j,v in enumerate(vs):
        for i,u in enumerate(us):
            p=int(texel(V,r['tpage'],r['clut'],u,v))
            if p==0: px[i,j]=(0,0,0,0)
            else: px[i,j]=rgb(p)+(255,)
    return im


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    shot = int(sys.argv[1])
    from PIL import Image, ImageDraw
    V = vram(shot)
    P = [r for r in prims(shot) if not r['kind'].startswith('flat')]
    cols, cw, ch = 8, 150, 150
    sheet = Image.new('RGB', (cols * cw, max(1, (len(P) + cols - 1) // cols) * ch), (40, 40, 48))
    d = ImageDraw.Draw(sheet)
    for k, r in enumerate(P):
        im = sprite_img(V, r); im.thumbnail((120, 120))
        x = (k % cols) * cw; y = (k // cols) * ch
        sheet.paste(im, (x + 5, y + 5), im)
        b = r['box']; sy = b[1] - (r['oy'] - 120)
        d.text((x + 3, y + 125), f"#{k} ot{r['ot']} ({b[0]},{sy})", fill=(255, 255, 0))
        d.text((x + 3, y + 137), f"tp{tp(r['tpage'])[:2]} c{clutxy(r['clut'])}", fill=(180, 255, 180))
        if '--list' in sys.argv:
            print(k, r['kind'], 'ot', r['ot'], 'screen', (b[0], sy, b[2], b[3] - (r['oy'] - 120)),
                  'tpage', tp(r['tpage']), 'clut', clutxy(r['clut']), 'uv', r['uv'], r['src'])
    out = os.path.join(CENSUS_DIR, f'sheet_{shot:03d}.png')
    sheet.save(out)
    print(out)


if __name__ == '__main__':
    main()
