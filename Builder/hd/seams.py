"""Final complementary pass with corner-aware wall and transition seams."""
import cv2 as cv, numpy as np, json
from PIL import Image
from cells import source,clean,rectangles,grey,weight,smooth,gauss,read,save,sha,digest,image,crop,recipes,B,previous,D as Q
import inference
D=B/'seams'
P=D/'result'
S=Q/'result'
for d in [P,D/'input',D/'output']:d.mkdir(parents=True,exist_ok=True)
prev=read(Q/'changed.json')
manifest={k:prev.get(k,v)['sha256'] for k,v in recipes.items()}
tiles={v['banks'][-1].split('texpack')[0]+'-'+v['names'][-1]:k for k,v in recipes.items() if v['family']=='terrain'}
names={k:n for n,k in tiles.items()}
def old(k):
    if k not in prev:return previous(k)
    v=recipes[k]
    assert digest(S/(k+'.rgba'))==manifest[k]
    return image(S/(k+'.rgba'),4*v['width'],4*v['height'])
def infer():
    plan={}
    for k,item in prev.items():
        if item['kind'] not in ('rock','tree','bush','brush','overlay','gourds'):continue
        im=source(k)
        for child,r in rectangles(k).items():
            if child not in item['cells']:continue
            a=crop(im,r,1)
            pix=clean(a)
            # Complementary orientation to the 2.2 forward inference. No internal tile division.
            rgb=np.rot90(pix)
            pad=cv.copyMakeBorder(rgb,24,24,24,24,cv.BORDER_REFLECT_101)
            f=f'{k}-{child}'
            Image.fromarray(pad).save(D/'input'/(f+'.png'))
            plan[f]=dict(k=k,r=r,child=child)
    save(D/'plan.json',plan)
    inference.run(D/'input',D/'output')

def rms(a,n=49):
    return np.sqrt(np.maximum(1,cv.blur(a*a,(n,n))))
def detail(a,radius):
    return a-gauss(a,radius)
updates={}
def commit(k,pic,method):
    before=old(k)
    assert pic.shape==before.shape and np.array_equal(pic[:,:,3],before[:,:,3])
    if np.array_equal(pic,before):return

    payload=pic[::-1].tobytes()
    (P/(k+'.rgba')).write_bytes(payload)
    updates[k]=dict(name=names.get(k,recipes[k]['names'][0]),method=method,baseline=manifest[k],sha256=sha(payload),
                    shape=list(pic.shape),rgb_delta=round(float(cv.absdiff(before,pic)[:,:,:3].mean()),3),alpha='identical')
def u8(a):return np.clip(np.rint(a),0,255).astype('u1')
def transitions():
    for n,k in tiles.items():
        if n[:6]=='zone1-' or n[:6]=='zone4-' or n[:9]=='frontend-':
            if n[-2:] not in ('a2','b2','c2','d2'):continue
            p=old(k)
            g=grey(p[:,:,:3].astype('f4'))
            high=detail(g,1.35)
            band=detail(g,4)-high
            # Protect the outermost texels shared by the complete family.
            gain=.62 if n.startswith('zone4') else .47
            diff=np.clip(gain*high+.29*band,-17,17)*weight(p)
            p[:,:,:3]=u8(p[:,:,:3]+diff[:,:,None])
            commit(k,p,'sand')
    for key,side in [('z4h2mr',0),('z6h2mr',0),('z3h2mr',1),('z1h2mr',0),('z1d2mr',1)]:
        k=tiles['maproom-'+key]
        p=old(k)
        axis=0 if 'z1' in key else 1
        a=old(tiles['maproom-a2'])[:,:,:3].astype('f4')
        x=p[:,:,:3].astype('f4')
        q=np.arange(1024,dtype='f4')/1023
        if side:q=1-q
        q=q[:,None] if axis==0 else q[None,:]
        # Reconstruct the authored material field. Retain coastlines and dune contours.
        if key.startswith(('z4','z1')):
            tint=cv.blur(x[:,:,0]-x[:,:,2],(31,31))
            mat=1-smooth((tint+1)/95)
        elif key.startswith('z3'):
            mat=1-smooth((cv.blur(x[:,:,1]-x[:,:,2],(31,31))-8)/48)
        else:mat=1-smooth((q-.25)/.28)
        m=np.maximum(1-smooth((q-.09)/.18),mat*(1-smooth((q-.28)/.38)))
        # Use the actual seamless grey material as the dominant side, with irregular transition.
        # Compensate attenuation of independent grain fields during the cross-fade.
        blend=m*(1-.16*smooth((q-.09)/.27))
        out=x+(a-x)*blend[:,:,None]
        high=detail(grey(out),2.2)
        norm=np.clip(14.65/rms(high),.6,1.9)
        sand=1.52 if key.startswith('z4') else 1.33 if key.startswith('z1') else 1
        fixed=out+np.clip(high*((norm-1)*m+(sand-1)*(1-m)),-19,19)[:,:,None]
        # Across materials, keep the outer texels shared with adjoining tiles.
        # Along the material, close the periodic seam on the corrected signal.
        sideweight=smooth((np.minimum(q,1-q)*1023-2)/7)
        fixed=x+(fixed-x)*sideweight[:,:,None]
        strip=fixed.swapaxes(0,1-axis)
        mid=(strip[0]+strip[-1])*.5
        for z in (strip,strip[::-1]):
            z[:3]+=(mid-z[0])*np.array([1,.32,.06],dtype='f4')[:,None,None]
        p[:,:,:3]=u8(fixed)

        commit(k,p,'material')
def scenery():
    plan=read(D/'plan.json')
    walls={}
    for k in sorted({r['k'] for r in plan.values()}):
        p=old(k)
        kind=prev[k]['kind']
        for f,r in plan.items():
            if r['k']!=k:continue
            im=crop(p,r['r'],4)
            n=np.rot90(np.asarray(Image.open(D/'output'/(f+'.png')).convert('RGB'))[96:-96,96:-96],-1).astype('f4')
            x=im[:,:,:3].astype('f4')
            assert n.shape==x.shape
            g=grey(x)
            fresh=detail(grey(n),2.3)
            b=detail(g,1.3)
            # Only high frequencies from complementary inference. No extra sharpen on active edges.
            gain={'rock':1.1,'overlay':.71}.get(kind,.50)
            local=np.clip(1.42-rms(b,15)*.065,.20,1)
            mask=smooth((im[:,:,3].astype('f4')-14)/145)*weight(im)
            diff=np.clip((.64*fresh+.49*b+.34*(detail(g,4.2)-b))*gain*local,-25,25)
            im[:,:,:3]=u8(x+(diff*mask)[:,:,None])
        if k in names and names[k].endswith('1'):
            walls[names[k]]=p
        else:commit(k,p,'model')
    for group in ('maproom','zone1','zone3','zone4','zone6'):
        g=group+'-g1'
        p=old(tiles[g])
        x=p[:,:,:3].astype('f4')
        p[:,:,:3]=u8(x+np.clip(detail(grey(x),1.8)*.85,-21,21)[:,:,None])
        walls[g]=p
        family=[n for n in walls if n.startswith(group+'-')]
        # Match like edges by corner coverage, using a full-resolution donor for each side.
        for axis in (0,1):
            strips={}
            for n in family:
                a=walls[n].swapaxes(0,axis)
                for side,b in enumerate((a,a[::-1])):
                    label=tuple((b[0,[0,-1],3]>127).tolist())
                    if not any(label):continue
                    strips.setdefault(label,[[],[]])[side].append((n,b[:44]))
            for label,(front,back) in strips.items():
                if not front or not back:continue
                u,v=[next((z for name,z in items if name==g),items[0][1]).copy() for items in (front,back)]
                mid=(u[0,:,:3].astype('f4')+v[0,:,:3])*.5
                for ref,items in ((u,front),(v,back)):
                    tar=ref[:,:,:3].astype('f4')
                    tar[:4]+=(mid-tar[0])[None,:,:]*np.array([1,.52,.21,.08],dtype='f4')[:,None,None]
                    for name,b in items:
                        t=1-smooth(np.arange(44,dtype='f4')[:,None]/44)
                        w=t*smooth((np.minimum(b[:,:,3],ref[:,:,3]).astype('f4')-65)/155)
                        x=b[:,:,:3].astype('f4')
                        b[:,:,:3]=u8(x+(tar-x)*w[:,:,None])
        for n in family:commit(tiles[n],walls[n],'connected')
def process():
    transitions()
    scenery()
    save(D/'changed.json',updates)
    print('updates',len(updates))
