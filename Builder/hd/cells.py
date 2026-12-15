"""Second pass over qualifying atlas cells. Use bank and usage rules, never trace dumps."""
import cv2 as cv, numpy as np, json, hashlib
from PIL import Image
from terrain import recipes, opaque as protected, T
from textures import D as base
import inference

B=base.parent
D=B/'cells'
P=D/'result'
P.mkdir(exist_ok=True,parents=True)
def sha(data): return hashlib.sha256(data).hexdigest()
def digest(p):
    with p.open('rb') as f:return hashlib.file_digest(f,"sha256").hexdigest()
def read(p):return json.loads(p.read_bytes())
def save(p,obj):p.write_text(json.dumps(obj,indent=2,sort_keys=True),encoding="utf-8")

cells=read(base/'review/cells.json')
excluded={
    ('frontendtexpack3', 'entity_bush'),
    ('maproomtexpack1', 'j1'),
    ('maproomtexpack1', 'n1'),
    ('maproomtexpack1', 'z1i2'),
    ('maproomtexpack1', 'z1k2'),
    ('maproomtexpack1', 'z1m2'),
    ('maproomtexpack1', 'z3e2'),
    ('maproomtexpack1', 'z3f2'),
    ('maproomtexpack1', 'z3j2'),
    ('maproomtexpack1', 'z3k2'),
    ('maproomtexpack1', 'z3m2'),
    ('maproomtexpack1', 'z3o2'),
    ('maproomtexpack1', 'z4e2'),
    ('maproomtexpack1', 'z4m2'),
    ('maproomtexpack1', 'z4o2'),
    ('maproomtexpack1', 'z6o2'),
    ('maproomtexpack3', 'entity_pushable'),
    ('zone1texpack1', 'e2'),
    ('zone1texpack1', 'f2'),
    ('zone1texpack1', 'g2'),
    ('zone1texpack1', 'w4'),
    ('zone1texpack2', 'entity_breakable'),
    ('zone1texpack2', 'entity_debris'),
    ('zone1texpack2', 'entity_gourds'),
    ('zone1texpack2', 'entity_pushable'),
    ('zone3texpack1', 'g2'),
    ('zone3texpack2', 'entity_geyser'),
    ('zone4texpack1', 'g2'),
    ('zone4texpack1', 'k1'),
    ('zone4texpack2', 'entity_breakable'),
    ('zone4texpack2', 'entity_debris'),
    ('zone4texpack2', 'entity_gourds'),
    ('zone4texpack2', 'entity_pushable'),
    ('zone6texpack1', 'm2'),
    ('zone6texpack2', 'entity_breakable'),
    ('zone6texpack2', 'entity_geyser'),
    ('zone6texpack2', 'entity_gourds'),
}
types={'tree','bush','brush','gourds','rock','breakable','pushable','wall','structure','debris','mushroom','shards','creaturenest','nest','geyser'}
def channel(k):
    r=recipes[k]
    name=r['names'][0]
    if k in protected or (r['banks'][0],name) in excluded:return None
    if r['family']=='terrain' and name!='w4':return 'overlay'
    if name.startswith('entity_') and name[7:] in types:return name[7:]
    return None
selected={k:channel(k) for k in recipes if channel(k)}
def rectangles(k):
    v=recipes[k]
    name=v['names'][0]
    bank=cells.get(name,{'all':[0,0,v['width'],v['height']]})
    out={}
    for child,(x,y,w,h) in bank.items():
        if child.endswith('_shadow') or child in ('tree_base','bush_base'):continue
        assert x+w<=v['width'] and y+h<=v['height'] and w*h
        rect=(x,y,w,h)
        if rect in out.values(): continue
        out[child]=rect
    return out

def image(path,w,h):
    return np.fromfile(path,'u1').reshape(h,w,4)[::-1].copy()
def source(k):
    v=recipes[k]
    w,h=v['width'],v['height']
    p=B/'hd/raw'/f'{k}.{w}.{h}.rgba'
    assert digest(p)==v['source_rgba_sha256']
    return image(p,w,h)
def previous(k):
    v=recipes[k]
    p=(T/'result' if k in protected else base/'restored')/f'{k}.rgba'
    assert digest(p)==v['sha256']
    return image(p,4*v['width'],4*v['height'])
def crop(a,rect,s):
    x,y,w,h=rect
    return a[y*s:(y+h)*s,x*s:(x+w)*s]
def clean(a):
    # Fill RGB only in this member's transparent padding. Alpha remains external.
    rgb=a[:,:,:3].copy()
    hidden=a[:,:,3]==0
    if np.any(hidden) and not np.all(hidden):
        _,idx=cv.distanceTransformWithLabels(hidden.astype('u1'),cv.DIST_L2,5,labelType=cv.DIST_LABEL_PIXEL)
        rgb[hidden]=rgb[~hidden][idx[hidden]-1]
    return rgb
def infer(masks=False):
    inp=D/('mask-input' if masks else 'input');out=D/('mask-output' if masks else 'inference')
    inp.mkdir(exist_ok=True);out.mkdir(exist_ok=True)
    plan={}
    for k,kind in selected.items():
        if masks and kind not in ('tree','bush','brush','gourds'): continue
        im=source(k)
        for child,r in rectangles(k).items():
            a=crop(im,r,1)
            if a[:,:,3].max()<=60:continue
            m=2 if max(r[2:])<=128 else 1
            rgb=cv.cvtColor(a[:,:,3],cv.COLOR_GRAY2RGB) if masks else clean(a)
            if m==2:rgb=cv.resize(rgb,None,fx=2,fy=2,interpolation=cv.INTER_LANCZOS4)
            fill=cv.copyMakeBorder(rgb,24,24,24,24,cv.BORDER_REPLICATE)
            file=f'{k}-{child}'
            Image.fromarray(fill).save(inp/(file+'.png'))
            plan[file]=dict(key=k,kind=kind,rect=r,scale=m,child=child)
    save(D/('masks.json' if masks else 'plan.json'),plan)
    print('Vulkan textures',len(selected),'cells',len(plan),flush=True)
    inference.run(inp,out)

def result(f,r,mask=False):
    s=r['scale']
    w,h=r['rect'][2:]
    pic=np.asarray(Image.open(D/('mask-output' if mask else 'inference')/(f+'.png')).convert("RGB"))[96:-96,96:-96]
    assert pic.shape==(h*4*s,w*4*s,3)
    if s==2:pic=cv.resize(pic,(w*4,h*4),interpolation=cv.INTER_LANCZOS4)
    return pic.astype('f4')

def grey(rgb):return cv.cvtColor(rgb,cv.COLOR_RGB2GRAY)
def gauss(a,s):return cv.GaussianBlur(a,(0,0),s)
def smooth(a):
    p=np.clip(a,0,1)
    return p*p*(3.-2.*p)
def weight(a):
    h,w=a.shape[:2]
    x,y=np.arange(w),np.arange(h)
    d=np.minimum(np.minimum(x,w-1-x)[None,:],np.minimum(y,h-1-y)[:,None])
    return smooth((d.astype('f4')-3)/9)

def restore_cell(old,neural,mask,kind):
    # Work in straight colour, use a locally normalised estimate to prevent dark
    # or bright padding from leaking through soft edges.
    a=old[:,:,3].astype('f4')
    base=old[:,:,:3].astype('f4')
    leaf=kind in ('tree','bush','brush','gourds')
    overlay=kind=='overlay'
    gate=weight(old)*smooth((a-(55 if overlay else 6))/(150 if overlay else 125))
    low=gauss(a,3.2)
    shift=gauss((neural-base)*a[:,:,None],3.2)/np.maximum(low,1)[:,:,None]
    recovered=neural-shift
    old_g,new_g=grey(base),grey(recovered)
    old_e=cv.blur(np.abs(old_g-gauss(old_g,1.5)),(13,13))
    new_e=cv.blur(np.abs(new_g-gauss(new_g,1.5)),(13,13))
    # Favour the strongest reconstruction. Reduce phase-sensitive differences
    # when both candidates already contain comparable fine detail.
    mix=.20+.62*smooth((new_e-old_e+1.6)/5)
    restored=base+np.clip(recovered-base,-48,48)*mix[:,:,None]
    g=grey(restored)
    body=gauss(g,1.05)
    broad=gauss(g,2.8)
    compensation=np.clip((g-body)*1.05+(body-broad)*.45,-27,27)
    local=np.clip(1.25-old_e*.038,.48,1.12)
    if leaf:local*=1.05
    restored+=((compensation*local)[:,:,None])
    # High-frequency excursions are bounded independently of feature orientation.
    correction=restored-base
    delta=np.clip(correction,-46,46)*gate[:,:,None]
    new=old.copy()
    new[:,:,:3]=np.clip(np.rint(base+delta),0,255).astype('u1')
    if leaf and mask is not None:
        # Recover the leaf silhouette from its independent coverage map.
        # Preserve endpoints, the original alpha-test classification and cell guards.
        estimate=grey(mask)
        # Floor the transition width at a fraction of an HD texel. This avoids
        # hairline alpha spikes at the tips of the desert branches.
        crisp=gauss(estimate,.66)+.21*(estimate-gauss(estimate,2.0))
        scaled=127.5+1.28*(.48*a+.52*crisp-127.5)
        proposed=a+np.clip(scaled-a,-53.,53.)*weight(old)
        proposed=np.where(a>=128,np.clip(proposed,128,254),np.clip(proposed,1,127))
        proposed=np.where((a==0)|(a==255),a,proposed)
        new[:,:,3]=np.rint(proposed).astype('u1')
    assert np.array_equal(old[:,:,:3][a==0],new[:,:,:3][a==0])
    return new

def changed(old,new):
    return (old!=new).any(axis=2)
def process():
    plan=read(D/'plan.json')
    masks=read(D/'masks.json')
    data={}
    for k,kind in selected.items():

        old=previous(k)
        new=old.copy()
        used=[]
        for f,r in plan.items():
            if r['key']!=k:continue
            dst=crop(new,r['rect'],4)
            src=crop(old,r['rect'],4)
            assert np.array_equal(dst,src)
            dst[:]=restore_cell(src,result(f,r),result(f,r,True) if f in masks else None,kind)
            assert not changed(dst,src)[:4].any() and not changed(dst,src)[-4:].any()
            assert not changed(dst,src)[:,:4].any() and not changed(dst,src)[:,-4:].any()
            used.append(r['child'])
        if not changed(old,new).any():continue
        kpath=P/f'{k}.rgba'
        kpath.write_bytes(new[::-1].tobytes())
        a=old[:,:,3]
        b=new[:,:,3]
        assert np.array_equal(a>=128,b>=128)
        assert np.array_equal(a==0,b==0) and np.array_equal(a==255,b==255)
        if kind=='overlay':assert np.array_equal(a,b)
        diff=cv.absdiff(old,new)
        v=recipes[k]
        data[k]=dict(kind=kind,cells=used,bank=v['banks'],names=v['names'],original=[v['width'],v['height']],
                     physical=[new.shape[1],new.shape[0]],sha256=digest(kpath),baseline=v['sha256'],
                     changed=int(changed(old,new).sum()),alpha_max=int(diff[:,:,3].max()),
                     alpha_bias=round(float(b.mean()-a.mean()),4),alpha_half_match=True,alpha_endpoints=True,
                     rgb_mae=round(float(diff[:,:,:3][a>=128].mean()),3),)
    assert len(data)==120
    save(D/'changed.json',data)
    print('replacements',len(data),flush=True)

