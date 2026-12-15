import sys,os,zlib,struct,glob,json
d,outp=sys.argv[1],sys.argv[2]
items=[]
for info in glob.glob(os.path.join(d,"*.info.json")):
    tag=os.path.basename(info)[:-10]
    try: fr=json.load(open(info)).get("frame",0)
    except Exception: fr=0
    items.append((fr,tag))
items.sort()
def bmp(p):
    b=open(p,'rb').read(); off=struct.unpack_from("<I",b,10)[0]; w,h=struct.unpack_from("<ii",b,18); bpp=struct.unpack_from("<H",b,28)[0]//8
    flip=h>0; h=abs(h); stride=(w*bpp+3)&~3; rows=[]
    for y in range(h):
        r=b[off+y*stride:off+y*stride+w*bpp]; rows.append(bytes(x for i in range(0,len(r),bpp) for x in (r[i+2],r[i+1],r[i])))
    if flip: rows.reverse()
    return w,h,rows
def ch(t,dd): return struct.pack(">I",len(dd))+t+dd+struct.pack(">I",zlib.crc32(t+dd))
COLS=4; PER=12
for page in range(0,len(items),PER):
    chunk=items[page:page+PER]; imgs=[bmp(os.path.join(d,t+".fb.bmp")) for _,t in chunk]
    w=256;h=max(i[1] for i in imgs); rows=(len(imgs)+COLS-1)//COLS; out=bytearray()
    for r in range(rows):
        for y in range(h):
            out.append(0)
            for c in range(COLS):
                k=r*COLS+c
                out+= imgs[k][2][y] if k<len(imgs) and y<imgs[k][1] else b"\x20\x00\x20"*w
    open("%s%d.png"%(outp,page//PER),"wb").write(b"\x89PNG\r\n\x1a\n"+ch(b"IHDR",struct.pack(">IIBBBBB",w*COLS,h*rows,8,2,0,0,0))+ch(b"IDAT",zlib.compress(bytes(out)))+ch(b"IEND",b""))
    def pos(t):
        w=open(os.path.join(d,t+".wram.bin"),"rb").read(); return "(%d,%d)"%(w[0xC94]|w[0xC95]<<8, w[0xC96]|w[0xC97]<<8)
    print("sheet%d:"%(page//PER)," | ".join("%s@%d%s"%(t,f,pos(t)) for f,t in chunk))
