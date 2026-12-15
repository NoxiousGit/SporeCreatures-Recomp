"""Build an optional personal SCH2 pack independently of Android compilation."""
import hashlib,json,os,shutil,sys,time
from pathlib import Path

start=time.monotonic()
here=Path(__file__).resolve().parent
deps=['SPORE_BUILDER_PILLOW','HD_NUMPY','HD_OPENCV','HD_NCNN','HD_MODEL']
for name in deps[:-1]:sys.path.insert(0,os.environ[name])
sys.path.insert(0,str(here))
os.environ['OPENBLAS_NUM_THREADS']='1'
os.environ['OPENCV_OPENCL_RUNTIME']='disabled'
import cv2
cv2.setNumThreads(2)
import inference
from inference import digest

def phase(n):
    print('PHASE\t'+str(n),flush=True)
    print('TIME',round(time.monotonic()-start,3),'seconds',flush=True)

def build():
    if not __debug__:raise RuntimeError('Checks must be enabled')
    recipe,source,destination=map(Path,sys.argv[1:4])
    profile=json.loads(recipe.read_bytes())
    phase(1)
    if digest(source)!=profile['ipa']:raise ValueError('Unsupported IPA')
    inference.check()
    identity=[profile['ipa'],inference.backend]
    identity.extend(digest(Path(os.environ[n])/'.files-sha256') for n in deps)
    identity.extend(digest(here/(n+'.py')) for n in ('textures','terrain','cells','seams','inference'))
    cache=Path(os.environ['HD_CACHE'])/hashlib.sha256(''.join(identity).encode()).hexdigest()[:16]
    cache.mkdir(parents=True,exist_ok=True)
    os.environ['HD_WORK']=str(cache)
    destination.mkdir()
    from archive import assemble
    package='SporeCreatures-HD-1.0.zip'
    atc=os.environ.get('HD_ATC')
    key=hashlib.sha256((digest(here/'archive.py')+digest(here/'pack.py')+
                        (digest(Path(atc)/'.files-sha256') if atc else '')).encode()).hexdigest()[:16]
    directory=cache/key
    directory.mkdir(exist_ok=True)
    zipfile=directory/package
    receipt=directory/'hd-receipt.json'
    if receipt.exists() and zipfile.exists():
        try:
            if digest(zipfile)==json.loads(receipt.read_bytes())['sha256']:
                print('REUSE verified pack',json.loads(receipt.read_bytes())['sha256'],flush=True)
                for p in (zipfile,receipt):shutil.copyfile(p,destination/p.name)
                return
        except (ValueError,KeyError):pass
    def stage(name,action,paths):
        stamp=cache/(name+'.json')
        def hashes():
            return {str(p.relative_to(cache)):digest(p) for path in paths for p in
                    (sorted(path.rglob('*')) if path.is_dir() else [path]) if p.is_file()}
        if stamp.exists():
            try:
                previous=json.loads(stamp.read_bytes())
                if previous and previous==hashes():
                    print('REUSE',name,flush=True)
                    return
            except (OSError,ValueError):pass
        stamp.unlink(missing_ok=True)
        action()
        info=hashes()
        if not info:raise ValueError('Incomplete stage '+name)
        stamp.with_suffix('.pending').write_text(json.dumps(info))
        stamp.with_suffix('.pending').replace(stamp)
    import textures as t
    ipa=cache/'input.ipa'
    try:
        def extract():
            shutil.copyfile(source,ipa)
            if digest(ipa)!=profile['ipa']:raise ValueError('Staged input changed')
            t.inventory(ipa)
        stage('extract',extract,[t.D/'raw',t.OUT/'icon.png',t.REVIEW/'inventory.json',t.REVIEW/'cells.json'])
    finally:ipa.unlink(missing_ok=True)
    info,rect=[json.loads((t.REVIEW/x).read_bytes()) for x in ('inventory.json','cells.json')]
    phase(2)
    stage('base',lambda:t.run(info,rect),[t.OUT,t.REVIEW/'recipes.json'])
    phase(3)
    import terrain
    stage('terrain',lambda:(terrain.infer(),terrain.bake()),[terrain.P,terrain.T/'recipes.json'])
    terrain.recipes.update(json.loads((terrain.T/'recipes.json').read_bytes()))
    phase(4)
    import cells
    stage('cells',lambda:(cells.infer(),cells.infer(True),cells.process()),[cells.P,cells.D/'changed.json'])
    phase(5)
    import seams
    stage('seams',lambda:(seams.infer(),seams.process()),[seams.P,seams.D/'changed.json'])
    phase(6)
    report=assemble(zipfile,info,atc)
    report.update(seconds=round(time.monotonic()-start,3),inferences=inference.counts,
                  backend=inference.backend,ipa=profile['ipa'],recipe=cache.name,sha256=digest(zipfile))
    report['reference_zip']=report['sha256']=='2af13028a142ba972fb43ef97be2162d549bfa1dbdb237ba597d08dbe4b594df'
    print('PACK',report,flush=True)
    receipt.write_text(json.dumps(report,indent=2))
    for p in (zipfile,receipt):shutil.copyfile(p,destination/p.name)
if __name__=='__main__':
    build()
