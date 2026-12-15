"""Assemble an immutable personal archive. ATC is opt-in and retains the RGBA fallback."""
import json,struct,subprocess,zipfile,hashlib,tempfile
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
from PIL import Image
from inference import digest

def sha(data):return hashlib.sha256(data).hexdigest()

def compress(item):
    exe,root,src=item
    dst=root/src.with_suffix('.atc').name
    stamp=dst.with_suffix('.sha256')
    key=digest(src)+digest(exe)
    if stamp.exists() and dst.exists() and stamp.read_text()==key+digest(dst):return dst
    with tempfile.TemporaryDirectory(dir=root) as f:
        png=Path(f)/'in.png'
        ktx=Path(f)/'out.ktx'
        im=Image.frombytes('RGBA',(1024,1024),src.read_bytes())
        assert im.getchannel('A').getextrema()==(255,255)
        im.save(png,compress_level=1)
        proc=subprocess.run([exe,'-fd','ATC_RGBA_Interpolated','-Quality','1.0','-NumThreads','1','-nomipmap',png,ktx],
                             cwd=f,capture_output=True,timeout=180)
        if proc.returncode:raise RuntimeError('ATC conversion failed: '+proc.stdout[-400:].decode(errors='replace'))
        buf=ktx.read_bytes()
        assert buf[:12]==b'\xabKTX 11\xbb\r\n\x1a\n'
        fields=struct.unpack_from('<13I',buf,12)
        assert fields[0]==0x04030201 and fields[4]==0x87ee and fields[6:12]==(1024,1024,0,0,1,1)
        pos=64+fields[-1]
        data=buf[pos+4:]
        assert len(data)==struct.unpack_from('<I',buf,pos)[0]==1024*1024
        # ATC interpolated alpha uses two endpoints and sixteen 3-bit indices.
        for off in range(0,len(data),16):
            a,b=data[off:off+2]
            bits=int.from_bytes(data[off+2:off+8],'little')
            allowed={0} if a==255 else set()
            if b==255:allowed.add(1)
            if a<=b:allowed.add(7)
            if a==b==255:allowed.update(range(2,6))
            if any(((bits>>(3*i))&7) not in allowed for i in range(16)):
                raise ValueError('ATC changed opaque alpha')
        dst.write_bytes(data)
        stamp.write_text(key+digest(dst))
        return dst

def assemble(target,inventory,atc):
    import textures,terrain,cells,seams
    table={k:(64,64,2,4) for k,r in inventory.items() if any(n.startswith('player_pattern') for n in r['names'])}
    assert len(table)==17
    def binary():
        return struct.pack('<4sI',b'SCH2',len(table))+b''.join(struct.pack('<Q4I',int(k,16),*v) for k,v in sorted(table.items()))
    settings=binary()
    paths={n:textures.OUT/n for n in ('icon.png','logo.png')}
    updated=json.loads((seams.D/'changed.json').read_bytes())
    recipes=json.loads((terrain.T/'recipes.json').read_bytes())
    assert len(recipes)==394
    for k,r in sorted(recipes.items()):
        folder=seams.P if k in updated else cells.P if k in seams.prev else terrain.P if k in terrain.opaque else textures.OUT
        path=folder/(k+'.rgba')
        w,h=r['width'],r['height']
        assert path.stat().st_size==w*h*64 and digest(path)==updated.get(k,seams.prev.get(k,r))['sha256']
        table[k]=(w,h,4,1)
        paths[path.name]=path
    assert len(table)==395
    if atc:
        root=target.parent/'atc'
        root.mkdir(exist_ok=True)
        work=[(Path(atc)/'compressonatorcli.exe',root,paths[k+'.rgba']) for k in sorted(terrain.opaque)]
        with ThreadPoolExecutor(3) as pool:
            for path in pool.map(compress,work):
                paths[path.name]=path
                table[path.stem]=(256,256,4,3)
    files=[]
    meta={'settings.bin':settings,'index.bin':binary()}
    manifest=dict(engineAbi='SCH2',files=files,game='org.sporecreatures.recomp',name='SporeCreatures-HD',scope='private',version='1.0')
    temp=target.with_suffix('.pending')
    with zipfile.ZipFile(temp,'w',allowZip64=False) as z:
        def emit(n,b):
            z.writestr(zipfile.ZipInfo(n,(2026,12,15,0,0,0)),b,8,compresslevel=2)
        for n in sorted(paths.keys()|meta.keys()):
            data=meta[n] if n in meta else paths[n].read_bytes()
            row=dict(path=n,size=len(data),sha256=sha(data),license='CC0-1.0' if n=='settings.bin' else 'personal-local')
            if n.endswith(('.rgba','.atc')):
                row.update(selector=n[:16],scale=4,format='RGBA8' if n.endswith('.rgba') else 'ATC_RGBA_Interpolated')
            files.append(row)
            emit(n,data)
        raw=json.dumps(manifest,sort_keys=True,indent=2).encode()
        emit('manifest.json',raw)
    with zipfile.ZipFile(temp) as z:
        assert z.namelist()==[r['path'] for r in files]+['manifest.json']
        assert z.read('manifest.json')==raw
        for row in files:assert sha(z.read(row['path']))==row['sha256']
    temp.replace(target)
    return dict(members=len(files),atc=37 if atc else 0,manifest=sha(raw),bytes=target.stat().st_size)
