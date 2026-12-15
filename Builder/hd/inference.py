"""Verified local x4plus inference. All intermediate data stays in the private HD cache."""
import hashlib,json,os,shutil,subprocess,sys,tempfile,time
from pathlib import Path
import numpy as np
from PIL import Image

V=Path(os.environ['HD_MODEL'])
backend=os.environ['HD_BACKEND']
net=None
counts={'vulkan':0,'cpu':0,'reused':0}
def digest(p):
    with p.open('rb') as h:return hashlib.file_digest(h,'sha256').hexdigest()
def check():
    for name,h in [
        ('models/realesrgan-x4plus.bin','713ee713b0353afaa27976f0563a64a5043bd70b9bd8936c2e26e25ebcdbcddf'),
        ('models/realesrgan-x4plus.param','35330ececcea33b6c397a72548e788d5d53becee4734c50b7fada36e89f10a86'),
        ('realesrgan-ncnn-vulkan.exe','07e49f7cbb4ede01ae4dd4c399d3a7e5846e3d2085c3128eff881e55cb7b1a0c')]:
        if digest(V/name)!=h:raise ValueError('Model or executable changed: '+name)

def cpu(image,tile):
    # Same x4plus weights, with FP32 arithmetic. Keep ten input pixels around every tile.
    global net
    import ncnn
    if net is None:
        net=ncnn.Net()
        net.opt.use_vulkan_compute=False
        net.opt.num_threads=max(1,min(8,(os.cpu_count() or 2)//2))
        net.opt.use_fp16_storage=False
        net.opt.use_fp16_arithmetic=False
        model=V/'models/realesrgan-x4plus'
        if net.load_param(str(model)+'.param') or net.load_model(str(model)+'.bin'):
            raise RuntimeError('CPU model initialization failed')
    w,h=image.size
    data=np.pad(np.asarray(image.convert('RGB')),((10,10),(10,10),(0,0)),mode='reflect')
    out=np.empty((4*h,4*w,3),'u1')
    for y in range(0,h,tile):
        for x in range(0,w,tile):
            a,b=min(h-y,tile),min(w-x,tile)
            part=np.ascontiguousarray(data[y:y+a+20,x:x+b+20].transpose(2,0,1),dtype='f4')
            part*=np.float32(1/255)
            ex=net.create_extractor()
            if ex.input('data',ncnn.Mat(part)):raise RuntimeError('ncnn input failed')
            rc,pred=ex.extract('output')
            if rc:raise RuntimeError('ncnn inference failed')
            block=np.asarray(pred)[:,40:-40,40:-40].transpose(1,2,0)
            if not np.isfinite(block).all():raise ValueError('nonfinite inference')
            out[4*y:4*(y+a),4*x:4*(x+b)]=np.clip(block*255+.5,0,255).astype('u1')
    return Image.fromarray(out)

def run(src,dest,tile=384):
    global backend
    dest.mkdir(parents=True,exist_ok=True)
    items=sorted(src.glob('*.png'))
    def valid(p):
        result=dest/p.name
        stamp=result.with_suffix('.sha256')
        return result.exists() and stamp.exists() and stamp.read_text()==digest(p)+digest(result)
    def commit(p,image,engine):
        with Image.open(p) as im:
            if image.size!=tuple(4*n for n in im.size):raise ValueError('Failed x4 dimension check')
        out=dest/p.name
        image.convert('RGB').save(out.with_suffix('.part'),'PNG',compress_level=1)
        out.with_suffix('.part').replace(out)
        out.with_suffix('.sha256').write_text(digest(p)+digest(out))
        counts[engine]+=1
    pending=[p for p in items if not valid(p)]
    counts['reused']+=len(items)-len(pending)
    if not pending:return
    if backend!='cpu' and os.name=='nt':
        import ctypes
        try:
            ctypes.WinDLL('vulkan-1.dll',winmode=0x800)
        except OSError:
            print('Vulkan loader unavailable. Switching to ncnn CPU.',flush=True)
            backend='cpu'
    print('INFER',dest.parent.name,dest.name,len(pending),'tile',tile,flush=True)
    for start in range(0,len(pending),96):
        batch=pending[start:start+96]
        if backend!='cpu':
            with tempfile.TemporaryDirectory(dir=dest.parent) as folder:
                i=Path(folder)/'in';o=Path(folder)/'out'
                i.mkdir();o.mkdir()
                for p in batch:shutil.copyfile(p,i/p.name)
                cmd=[V/'realesrgan-ncnn-vulkan.exe','-i',i,'-o',o,'-m',V/'models','-n','realesrgan-x4plus',
                     '-s','4','-g','0','-j','1:1:1','-f','png']
                if tile:cmd.extend(['-t',str(tile)])
                try:
                    proc=subprocess.run(cmd,cwd=folder,capture_output=True,timeout=1800)
                    report=(proc.stdout+proc.stderr).decode('utf8','replace')
                    (dest/'vulkan.log').write_text(report,encoding='utf8')
                    print(report.splitlines()[:1],flush=True)
                    if proc.returncode:raise RuntimeError('Vulkan exit '+str(proc.returncode))
                    for p in batch:
                        with Image.open(o/p.name) as image:commit(p,image,'vulkan')
                except (OSError,RuntimeError,ValueError,subprocess.TimeoutExpired) as e:
                    print('Vulkan unavailable or incomplete:',e,'Switching to ncnn CPU. This can take a long time.',flush=True)
                    backend='cpu'
        if backend=='cpu':
            for p in batch:
                if valid(p):continue
                with Image.open(p) as im:commit(p,cpu(im,tile or 200),'cpu')
                if counts['cpu']%5==0:print('CPU',counts['cpu'],flush=True)
        print('INFERENCE',counts,flush=True)
