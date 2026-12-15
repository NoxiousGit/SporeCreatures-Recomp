"""Read only the supported IPA. Derive all texture identifiers and raw pixels locally."""
from pathlib import Path
from io import BytesIO
from zipfile import ZipFile
from concurrent.futures import ThreadPoolExecutor
from random import Random
from PIL import Image, ImageChops
import cv2, numpy as np
import hashlib, json, re, struct, os
import inference

D=Path(os.environ['HD_WORK'])/'hd'
WORK,OUT,REVIEW=(D/d for d in ('work','restored','review'))
for d in (WORK,OUT,REVIEW,D/'raw',WORK/'inputs',WORK/'vulkan'):
    d.mkdir(parents=True,exist_ok=True)

def selector(w,h,f,t,src):
    code=14695981039346656037
    for data in (struct.pack('<4I',w,h,int(f,16),int(t,16)),src):
        for byte in data:code=((code^byte)*1099511628211)&0xffffffffffffffff
    return f'{code:016x}'

def decode(src,w,h,f,t):
    if t=='1401':
        return Image.frombytes('LA' if f=='190a' else 'RGBA',(w,h),src).convert('RGBA').tobytes()
    a=np.frombuffer(src,'<u2').astype(np.uint32)
    rgba=np.full((w*h,4),255,'u1')
    shift=16
    for i,bits in enumerate({'8033':[4,4,4,4],'8363':[5,6,5,0]}[t]):
        shift-=bits
        if bits:
            mask=(1<<bits)-1
            rgba[:,i]=(((a>>shift)&mask)*255+mask//2)//mask
    return rgba.tobytes()

def sha(data):
    return hashlib.sha256(data).hexdigest()

def dump(target, obj):
    temp = target.with_suffix(".tmp")
    temp.write_text(json.dumps(obj, indent=2, sort_keys=True), encoding="utf-8")
    temp.replace(target)

def unpack(blob, expected):
    if not blob.startswith(bytes.fromhex("59cc0ba92ce99d24")):
        assert len(blob) == expected
        return blob
    assert struct.unpack_from("<I", blob, 8)[0] == expected
    result, i = bytearray(), 12
    while i < len(blob):
        n, v = blob[i:i+2]
        i += 2
        if n:
            result += bytes([v]) * n
        else:
            result += blob[i:i+v]
            i += v
    assert len(result) == expected and i == len(blob)
    return bytes(result)

def text(field):
    return field.split(b"\0")[0].decode("ascii")

def inventory(ipa):
    by_key,rectangles,index={},{},{}
    with ZipFile(ipa) as z:
        for member in sorted(z.namelist()):
            p = Path(member)
            if "texpack" not in p.stem and "subtexbank" not in p.stem:
                continue
            b = z.read(member)
            n, = struct.unpack_from("<I", b)
            if "subtexbank" in p.stem:
                for name, child, _, x, y, w, h in struct.iter_unpack("<32s32sI4H", b[4:4+n*76]):
                    cells = rectangles.setdefault(text(name), {})
                    cells[text(child)] = [x,y,w,h]
                continue
            o = 4 + n * 48
            for name, size, fmt, flags, w, h, _ in struct.iter_unpack("<32sI4HI", b[4:o]):
                src = unpack(b[o:o+size], w*h*(4 if fmt==0 else 2))
                f,t = {0:("1908","1401"),2:("1908","8033"),3:("190a","1401"),4:("1907","8363")}[fmt]
                digest = sha(src)
                # One unused alternate atlas was never bound by the renderer.
                if p.name=="maproomtexpack5.dat" and text(name)=="editor_icons2":
                    o+=size
                    continue
                if digest not in index:
                    key=selector(w,h,f,t,src)
                    index[digest]=key
                    (D/'raw'/f'{key}.{w}.{h}.rgba').write_bytes(decode(src,w,h,f,t))
                key=index[digest]
                name = text(name)
                if key:
                    record = by_key.setdefault(key, dict(names=[],banks=[],width=w,height=h,fmt=f))
                    if name not in record["names"]: record["names"].append(name)
                    if p.stem not in record["banks"]: record["banks"].append(p.stem)
                o += size
        icon = Image.open(BytesIO(z.read("iTunesArtwork")))
        assert icon.size == (512,512)
        icon.save(OUT / "icon.png")
    assert len(by_key)==401
    dump(REVIEW/'inventory.json',by_key)
    dump(REVIEW/'cells.json',rectangles)
    return by_key,rectangles

def source(key, info):
    w,h=info["width"],info["height"]
    return Image.frombytes("RGBA",(w,h),(D/"raw"/f"{key}.{w}.{h}.rgba").read_bytes())

def texture_pad(picture, pad, clamp):
    rgb = picture.convert("RGB")
    width, height = rgb.size
    if not clamp:
        tiled = Image.new("RGB", (3 * width, 3 * height))
        for y in range(3):
            for x in range(3):
                tiled.paste(rgb, (x * width, y * height))
        return tiled.crop((width-pad, height-pad, 2*width+pad, 2*height+pad))
    padded = Image.new("RGB", (width+pad*2, height+pad*2))
    padded.paste(rgb, (pad, pad))
    for source_x, dest_x in ((0, 0), (width-1, width+pad)):
        edge = rgb.crop((source_x, 0, source_x+1, height))
        padded.paste(edge.resize((pad, height)), (dest_x, pad))
    for source_y, dest_y in ((pad, 0), (height+pad-1, height+pad)):
        edge = padded.crop((0, source_y, padded.width, source_y+1))
        padded.paste(edge.resize((padded.width, pad)), (0, dest_y))
    return padded


def periodic_resize(image, size, sampling=Image.Resampling.LANCZOS):
    width, height = image.size
    tiled = Image.new(image.mode, (width * 3, height * 3))
    for y in range(3):
        for x in range(3):
            tiled.paste(image, (width * x, height * y))
    return tiled.resize(size, sampling, box=(width, height, 2 * width, 2 * height))


def sand_grain(picture, seed):
    random = Random(seed)
    def band(side, amplitude):
        lattice = Image.frombytes("L", (side, side), bytes(128+random.randrange(-amplitude, amplitude+1)
                                                          for _ in range(side*side)))
        return periodic_resize(lattice, picture.size, Image.Resampling.BILINEAR)
    grain = ImageChops.add(band(28,18), band(89,13), offset=-128)
    channels = picture.split()
    color = [ImageChops.add(channel, grain, offset=-128) for channel in channels[:3]]
    return Image.merge("RGBA", (*color, channels[3]))


def family(name):
    if re.fullmatch(r"(?:z\d)?[a-pw][1-4](?:mr)?", name): return "terrain"
    if name.startswith("player_pattern"): return "pattern"
    if name.startswith("fonts_"): return "font"
    if name.startswith("hud_"): return "hud"
    if name.startswith("editor_"): return "editor"
    if name.startswith(("caustic","water","lava","ripple")): return "water-lava"
    if name in ("texsheetl8a8","texsheet4444","texsheet5551","trails","lightray","vignette","focus"): return "vfx"
    if name.startswith(("texsheet","tail","eye","happy","angry")): return "parts"
    if name.startswith(("entity_","portal","entrance")):
        return "environment" if name.split("_")[-1] in ("bush","geyser","brush","rock","tree","portal","debris","wall","gourds","structure","vines","mushroom","nest","quicksand","crack","hole","carcass","artifact","shards","breakable","destructable","pushable","entrance","bonfire","creaturenest","willowtree","popweed","whipgrass") else "entities"
    return "menu"

def clean(rgb):
    a=np.array(rgb)
    hidden=a[:,:,3]==0
    if np.any(hidden) and not np.all(hidden):
        dist, labels=cv2.distanceTransformWithLabels(hidden.astype("u1"),cv2.DIST_L2,5,labelType=cv2.DIST_LABEL_PIXEL)
        a[hidden,:3]=a[~hidden,:3][labels[hidden]-1]
    return Image.fromarray(a[:,:,:3])

def prepare(key,info):
    name=info["names"][0]
    fam=family(name)
    tiled=fam in ("terrain","pattern") or name in ("water","lava","entity_quicksand") or name.startswith("causticanim")
    im=source(key,info)
    rgb=clean(im)
    alpha=im.getchannel("A")
    variant="rgb"
    if alpha.getextrema()!=(255,255) and all(a==b for a,b in rgb.getextrema()):
        variant="mask"
        rgb=alpha.convert("RGB")
    return im,rgb,variant,tiled

def run(by_key,cells):
    selected={k:v for k,v in sorted(by_key.items()) if v['names'][0] not in
              ('legal','policy','fonts_katakana','player_pattern11','vignette','focus','framecenter')}
    assert len(selected)==394
    def pad(item):
        k,v=item
        _,rgb,_,periodic=prepare(k,v)
        texture_pad(rgb,16,not periodic).save(WORK/'inputs'/(k+'.png'),compress_level=1)
    with ThreadPoolExecutor(3) as pool:list(pool.map(pad,selected.items()))
    inference.run(WORK/'inputs',WORK/'vulkan',0)
    def one(k):
        return restore(k,selected[k],cells)
    with ThreadPoolExecutor(3) as pool:rows=dict(zip(selected,pool.map(one,selected)))
    dump(REVIEW/'recipes.json',rows)

def resize(a, periodic, mode=cv2.INTER_CUBIC):
    if periodic:
        frame=cv2.copyMakeBorder(a,3,3,3,3,cv2.BORDER_WRAP)
        return cv2.resize(frame,None,fx=4,fy=4,interpolation=mode)[12:-12,12:-12]
    return cv2.resize(a,None,fx=4,fy=4,interpolation=mode)

def contour(mask, periodic, neural=None, weight=.68):
    # Bound the restored mask by the original filter support, down to isolated dots.
    soft=resize(mask,periodic,cv2.INTER_LINEAR)
    sharp=resize(mask,periodic)
    if neural is not None:
        sharp=cv2.addWeighted(sharp,1-weight,neural,weight,0)
    lower=cv2.subtract(soft,56)
    upper=cv2.add(soft,56)
    alpha=np.clip(sharp,lower,upper)
    alpha[soft==0]=0
    alpha[soft==255]=255
    return alpha

def guard(rectangles, name, shape):
    h,w=shape
    valid=[]
    for x,y,dx,dy in rectangles.get(name,{}).values():
        if dx>0 and dy>0 and x+dx<=w and y+dy<=h:
            valid.append((x,h-y-dy,dx,dy))
    return sorted(set(valid))

def original_edges(target, control, thickness=2):
    target[:thickness,:]=control[:thickness,:]
    target[-thickness:,:]=control[-thickness:,:]
    target[:,:thickness]=control[:,:thickness]
    target[:,-thickness:]=control[:,-thickness:]

def restore(k,info,rectangles):
    im,rgb,variant,tiled=prepare(k,info)
    name=info["names"][0]
    kind=family(name)
    w,h=im.size
    mat=np.array(im)
    raw=mat[:,:,3]
    cells=guard(rectangles,name,raw.shape)
    neural=np.array(Image.open(WORK/"vulkan"/f"{k}.png"))[64:-64,64:-64].copy()
    assert neural.shape==(h*4,w*4,3)
    out=np.empty((h*4,w*4,4),dtype="u1")
    if variant=="mask":
        out[:,:,:3]=mat[0,0,:3]
        out[:,:,3]=contour(raw,tiled,cv2.cvtColor(neural,cv2.COLOR_RGB2GRAY),.57 if kind=="font" else .81)
    else:
        clean_rgb=np.array(rgb)
        # Anchor the low-frequency palette to the source while retaining recovered fine edges.
        delta=cv2.resize(neural,(w,h),interpolation=cv2.INTER_AREA).astype("i2")-clean_rgb
        delta=cv2.GaussianBlur(delta,(5,5),1.3)
        delta=cv2.resize(delta,(4*w,4*h),interpolation=cv2.INTER_LINEAR)
        out[:,:,:3]=np.clip(neural.astype("i2")-delta,0,255).astype("u1")
        if info["fmt"]=="190a":
            out[:,:,:3]=cv2.cvtColor(out[:,:,:3],cv2.COLOR_RGB2GRAY)[:,:,None]
        out[:,:,3]=contour(raw,tiled)
    sand=any(bank in ("zone1texpack1","frontendtexpack1") for bank in info["banks"]) and bool(set(info["names"]) & {"a2","b2","c2","d2"})
    if sand:
        # ESRGAN removes nearly all sand grain. Recover some of the actual painted
        # detail and mix in a finer neutral, periodic component from the NK2 tool.
        field=sand_grain(Image.new("RGBA",(w*4,h*4),(128,128,128,255)),int(k,16))
        fine=np.asarray(field)[:,:,0].astype("i2")-128
        grey=cv2.cvtColor(mat,cv2.COLOR_RGBA2GRAY)
        band=grey.astype("i2")-cv2.GaussianBlur(grey,(5,5),1)
        detail=resize(np.clip(band,-28,28),True)*.24+fine*.38
        out[:,:,:3]=np.clip(out[:,:,:3]+detail.round().astype("i2")[:,:,None],0,255)
    if cells or kind=="terrain":
        # At exact atlas boundaries retain original edge colours and alpha. DAT y is top-down.
        for x,y,dx,dy in cells:
            crop=mat[y:y+dy,x:x+dx]
            target=out[4*y:4*(y+dy),4*x:4*(x+dx)]
            original_edges(target,resize(crop,False,cv2.INTER_LINEAR))
        if kind=="terrain":
            # These tiles are sampled CLAMP_TO_EDGE even if restoration uses a periodic margin.
            # Ease out to the source filter within the existing two-pixel native edge strip.
            base=resize(mat,False,cv2.INTER_LINEAR)
            for r in range(8,0,-1):
                for a,b in ((out,base),(out.transpose(1,0,2),base.transpose(1,0,2))):
                    mix=min(1.,(9-r)/7)
                    for row in (r-1,-r):
                        a[row]=cv2.addWeighted(a[row],1-mix,b[row],mix,0)
            original_edges(out,base)
    if kind=="pattern":
        # Preserve periodic bilinear sampling at the join, with a smooth shoulder.
        # An abrupt one-pixel reset caused a line inside the repeating stripe motif.
        base=resize(mat,True,cv2.INTER_LINEAR)
        pos=np.arange(w*4)
        distance=np.minimum(pos,w*4-1-pos)
        radius=np.minimum(distance[None,:],distance[:,None]).clip(0,8)
        weight=(.5-.5*np.cos(radius*np.pi/8)).astype("f4")[:,:,None]
        out=np.rint(out*weight+base*(1-weight)).astype("u1")
    low=cv2.resize(out,(w,h),interpolation=cv2.INTER_AREA)
    alpha_error=cv2.absdiff(raw,low[:,:,3])
    summary=dict(family=kind,names=info["names"],banks=info["banks"],width=w,height=h,scale=4,
                 method="realesrgan-x4plus/"+variant,periodic_margin=tiled,cells=len(cells),
                 alpha_mae=round(float(alpha_error.mean()),3),
                 alpha_bias=round(float(low[:,:,3].mean()-raw.mean()),3),
                 source_rgba_sha256=sha(mat.tobytes()),sha256=sha(out.tobytes()))
    if sand: summary["method"]+="+sand-grain"
    if kind=="pattern": summary["method"]+="+periodic-cos8"
    if kind=="terrain":
        edge=resize(mat,False,cv2.INTER_LINEAR)
        summary["edge_max"]=max(int(cv2.absdiff(a,b).max()) for a,b in ((out[0],edge[0]),(out[-1],edge[-1]),(out[:,0],edge[:,0]),(out[:,-1],edge[:,-1])))
        assert not summary["edge_max"]
    if name=="spore_logo":
        Image.fromarray(out[::-1]).crop((0,52,1024,452)).save(OUT/"logo.png")
    temp=OUT/f"{k}.tmp"
    temp.write_bytes(out.tobytes())
    temp.replace(OUT/f"{k}.rgba")
    return summary

