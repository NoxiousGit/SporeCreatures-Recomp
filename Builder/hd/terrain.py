import re
"""Reconstruct the opaque terrain families and material transitions."""
import cv2 as cv, numpy as np, json
from PIL import Image
from textures import D,sha
import inference
T=D.parent/'terrain'
P=T/'result'
P.mkdir(exist_ok=True,parents=True)
recipes=json.loads((D/'review/recipes.json').read_bytes())
def dump(name,data):
    (T/name).write_text(json.dumps(data,indent=2,sort_keys=True))
def identify(v):
    return v['banks'][-1].split('texpack')[0]+'-'+v['names'][-1]
tiles={identify(v):k for k,v in recipes.items() if v['family']=='terrain'}
opaque={k for name,k in tiles.items() if re.fullmatch(
    r'(maproom-(?:[ab]2|g1|z[1346]h2mr|z1d2mr)|zone[1346]-(?:[abcd]2|g1)|frontend-[abcd]2|zone1-w[123]|zone6-[hl]2)',name)}
assert len(opaque)==37
def raw(k):
    data=(D/'raw'/f'{k}.256.256.rgba').read_bytes()
    assert sha(data)==recipes[k]['source_rgba_sha256']
    return np.frombuffer(data,'u1').reshape(256,256,4)[::-1].copy()
def infer():
    src=T/'input'
    dst=T/'inference'
    src.mkdir(exist_ok=True)
    dst.mkdir(exist_ok=True)
    for key in sorted(opaque):
        im=raw(key)
        assert im[:,:,3].min()==255
        padded=cv.copyMakeBorder(im[:,:,:3],32,32,32,32,cv.BORDER_WRAP)
        Image.fromarray(padded[::-1]).save(src/(key+'.png'))
    inference.run(src,dst)

def baseline(key):
    p=D/'restored'/f'{key}.rgba'
    assert sha(p.read_bytes())==recipes[key]['sha256']
    return np.fromfile(p,'u1').reshape(1024,1024,4)[::-1,:,:3].astype('f4')

def grey(a):
    return cv.cvtColor(np.ascontiguousarray(a),cv.COLOR_RGB2GRAY)

def rms(x):
    return np.sqrt(cv.boxFilter(x*x,-1,(41,41)))

def grain():
    # Borrow the high-frequency component from the sharp central gravel in A2.
    # Fold opposite ends using complementary windows, retaining energy in the overlap.
    a=grey(baseline(tiles['maproom-a2']))[384:896,256:768]
    a=a-cv.GaussianBlur(a,(0,0),2.6)
    a=np.clip(a/np.maximum(rms(a),8),-3,3)
    w=np.sin((np.arange(512,dtype='f4')+.5)*np.pi/512)
    field=a*w[:,None]*w[None,:]
    field=field.reshape(2,256,2,256).sum(axis=(0,2))
    # Mix two staggered phases on the periodic 1024px domain.
    u=np.tile(field,(4,4))
    v=np.roll(u.T,(143,-91),axis=(0,1))
    phase=np.arange(1024,dtype='f4')*2*np.pi/1024
    p=.78+.55*np.sin(phase[None,:]+np.sin(phase[:,None]))+.31*np.cos(phase[:,None]*3)
    micro=u*np.cos(p)+v*np.sin(p)
    return micro/np.maximum(rms(micro),.45)

def field(key,tex,level):
    seed=int(key,16)
    shifted=np.roll(tex,(seed%1024,(seed>>12)%1024),axis=(0,1))
    return shifted*level

def recover(name,key,tex):
    src=raw(key)[:,:,:3].astype('f4')
    x=np.asarray(Image.open(T/'inference'/f'{key}.png').convert('RGB'))[128:-128,128:-128][::-1].astype('f4')
    low=cv.resize(x,(256,256),interpolation=cv.INTER_AREA)
    delta=cv.GaussianBlur(src-low,(5,5),1.3)
    x+=cv.resize(delta,(1024,1024))
    native=grey(src)
    native=cv.resize(np.clip(native-cv.GaussianBlur(native,(5,5),1.1),-40,40),(1024,1024),interpolation=cv.INTER_CUBIC)
    group=name.split('-')[0]
    transition=name.endswith('mr')
    if name.endswith('-g1') or name.endswith('-w1') or name.endswith('-w2'):
        return x
    is_hub=group=='maproom'
    if is_hub:
        # Isolate the authored grey material in the transition colours.
        if name=='maproom-z4h2mr':
            shade=np.clip((146-cv.blur(x[:,:,0]-x[:,:,2],(33,33)))/125,0,1)
        elif transition:
            h=np.clip((118-cv.blur(x[:,:,0]-x[:,:,2],(33,33)))/92,0,1)
            coords=np.arange(1024,dtype='f4')/1023.
            if name=='maproom-z6h2mr': shade=np.clip((.59-coords[None,:])/.18,0,1)
            elif name=='maproom-z3h2mr': shade=np.clip((coords[None,:]-.40)/.22,0,1)
            else: shade=h
        else: shade=1.
        level=3.1+(14.5-3.1)*shade
    else:
        level={'frontend':4.8,'zone1':4.8,'zone3':7.8,'zone4':3.4,'zone6':2.1}[group]
        if name in ('zone6-h2','zone6-l2'):level=8.5
        if name=='zone1-w3':
            level=4.8*np.clip((cv.blur(x[:,:,0]-x[:,:,2],(33,33))+12)/64,0,1)
    g=grey(x)
    present=rms(g-cv.GaussianBlur(g,(0,0),2.2))
    deficit=np.sqrt(np.maximum(0,level**2-present**2))
    # Return the original medium-scale luminance only where the model suppressed it.
    x+=((np.minimum(deficit/14.,1.)*.24)*native+field(key,tex,deficit*1.05))[:,:,None]
    return x

def join(family,axis):
    # Solve one narrow shared profile for every allowable neighbour, including corners.
    # A raised cosine recovers each individual painting beyond 16 HD pixels.
    imgs=[np.swapaxes(im,0,axis) for im in family]
    width=16
    t=np.arange(width,dtype='f4')
    weights=(.5+.5*np.cos(t*np.pi/width))[:,None,None]
    # Take a full-detail donor rather than averaging away the grain.
    front,back=imgs[0][:width].copy(),imgs[0][::-1][:width].copy()
    middle=(front[0]+back[0])*.5
    for z in (front,back):
        z[:3]+=(middle-z[0])*np.array([1,.36,.08],dtype='f4')[:,None,None]
    for im in imgs:
        for cut,ref in ((im[:width],front),(im[:-width-1:-1],back)):
            cut[:]=weights*ref+(1.-weights)*cut

def attach(im,family,axis,opposite):
    strip=np.swapaxes(im,0,axis)
    ref=np.swapaxes(family[0],0,axis)
    if opposite: strip=strip[::-1];ref=ref[::-1]
    weight=(.5+.5*np.cos(np.arange(20,dtype='f4')*np.pi/20))[:,None,None]
    strip[:20]=weight*ref[:20]+(1-weight)*strip[:20]

def bake():
    tex=grain()
    active={n:k for n,k in tiles.items() if k in opaque}
    assert len(active)==37
    images={n:recover(n,k,tex) for n,k in active.items()}
    groups={}
    for group in ('maproom','zone1','zone3','zone4','zone6','frontend'):
        names=[group+'-'+s+'2' for s in ('ab' if group=='maproom' else 'abcd')]
        groups[group]=names
    groups['dust']=['zone6-h2','zone6-l2']
    groups['sea']=['zone1-w1','zone1-w2']
    for names in groups.values():
        for axis in (0,1): join([images[n] for n in names],axis)
    for name,axis,first,last in (
        ('maproom-z4h2mr',1,'maproom','zone4'),
        ('maproom-z3h2mr',1,'zone3','maproom'),
        ('maproom-z6h2mr',1,'maproom','zone6'),
        ('maproom-z1h2mr',0,'maproom','zone1'),
        ('maproom-z1d2mr',0,'zone1','maproom'),
        ('zone1-w3',0,'zone1','sea')):
        im=images[name]
        join([im],1-axis)
        for side,group in enumerate((first,last)):
            attach(im,[images[groups[group][0]]],axis,side)
    for name,key in active.items():
        rgb=np.clip(np.rint(images[name]),0,255).astype('u1')
        out=cv.cvtColor(rgb,cv.COLOR_RGB2RGBA)
        data=out[::-1].tobytes()
        (P/(key+'.rgba')).write_bytes(data)
        recipes[key].update(sha256=sha(data),method='realesrgan-x4plus/full320/terrain21')

    dump('recipes.json',recipes)
    dump('groups.json',groups)
    return recipes


