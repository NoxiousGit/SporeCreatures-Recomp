"""Windows worker. The shell owns cancellation, tool verification, locking and signing identity."""
import hashlib, json, os, shutil, subprocess, sys
from pathlib import Path

def sha(p):
    with p.open('rb') as f:
        return hashlib.file_digest(f,'sha256').hexdigest()

def report(i):
    print(f"PHASE\t{i}",flush=True)

def main():
    report(1)
    kit=Path(sys.argv[1]).resolve().parent
    source=Path(sys.argv[2])
    result=Path(sys.argv[3])
    recipe=json.loads((kit/'recipe.json').read_bytes())
    if sha(source)!=recipe['ipa']: raise ValueError("IPA changed")
    inputs={p.relative_to(kit).as_posix():sha(p) for p in sorted(kit.rglob('*')) if p.is_file()}
    tools=Path(os.environ['SPORE_BUILDER_CHECKPOINTS']).parent/'tools'
    # Optional graphics tools must not invalidate a verified Android compilation.
    required=('build-tools-36.0.0','ghidra-12.2','jdk25','ndk-r29-arm64',
              'pillow-12.3.0-cp313','platform-36.1','python-3.13.15')
    versions={name:sha(tools/name/'.files-sha256') for name in required}
    fingerprint=hashlib.sha256(json.dumps([inputs,versions],sort_keys=True).encode()).hexdigest()
    root=Path(os.environ['SPORE_BUILDER_CHECKPOINTS'])/fingerprint[:16]
    build=root/'build'
    build.mkdir(parents=True,exist_ok=True)
    for name,digest in inputs.items():
        dst=root/name
        dst.parent.mkdir(exist_ok=True,parents=True)
        shutil.copyfile(kit/name,dst)
        if sha(dst)!=digest: raise ValueError("Source changed: "+name)
    ipa=root/'input.ipa'
    shutil.copyfile(source,ipa)
    try:
        if sha(ipa)!=recipe['ipa']: raise ValueError("Staged IPA mismatch")
        def execute(stage,*args):
            print('RUN',stage,flush=True)
            subprocess.run([sys.executable,'-I','-B','-X','utf8',root/'tools'/(stage+'.py'),*args],cwd=root,check=True)
        def checkpoint(stage,files,*args):
            stamp=build/(stage+'.json')
            def inventory():
                paths=list(files())
                if not paths or any(not p.is_file() for p in paths): return None
                return {p.relative_to(build).as_posix():sha(p) for p in paths}
            if stamp.exists():
                try:
                    old=json.loads(stamp.read_bytes())
                    if old and old==inventory():
                        print("REUSE",stage, len(old),flush=True)
                        return
                except (OSError,ValueError,KeyError):
                    pass
            stamp.unlink(missing_ok=True)
            execute(stage,*args)
            data=inventory()
            if not data: raise ValueError("Missing output: "+stage)
            pending=stamp.with_suffix('.tmp')
            pending.write_text(json.dumps(data,sort_keys=True))
            pending.replace(stamp)
        def exported():
            for p in ['Spore2','objc.h','inventory/macho.json','switches.json','pcode/complete','pcode/ranges.tsv']:
                yield build/p
            for line in (build/'pcode/ranges.tsv').read_text().splitlines():
                yield build/'pcode'/(line.split()[0]+'.pcode.tsv')
        def modules():
            yield build/'map.h'
            index=build/'aot/index.json'
            yield index
            for item in json.loads(index.read_bytes()):
                stem='m%x'%item['page']
                yield build/'aot'/(stem+'.ll')
                yield build/'aot'/recipe['target']/(stem+'.o')
        report(2)
        checkpoint('export',exported)
        report(3)
        checkpoint('aot',modules,recipe['target'])
        report(4)
        rows=json.loads((build/'aot/index.json').read_bytes())
        print("MODULES",len(rows),"INSNS",sum(r['count'] for r in rows),flush=True)
        report(5)
        checkpoint('link',lambda:[build/'libspore.so'])
        report(6)
        execute('package')
        apk=build/'SporeCreatures-Android.apk'
        result.mkdir()
        shutil.copyfile(apk,result/apk.name)
        receipt=dict(version='1.0',input=recipe['ipa'],target=recipe['target'],kit=fingerprint,
                     modules=len(rows),objects=sha(build/'aot.json'),library=sha(build/'libspore.so'),
                     apk=sha(apk),dependencies=versions)
        (result/'native-receipt.json').write_text(json.dumps(receipt,indent=2))
    finally:
        ipa.unlink(missing_ok=True)

if __name__=='__main__':
    main()
