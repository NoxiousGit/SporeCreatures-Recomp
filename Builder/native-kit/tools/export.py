"""Use the shared Builder's SLEIGH exporter on bounded ARMv6 instruction islands."""
import hashlib,json,os,shutil,struct,subprocess,sys,zipfile
from pathlib import Path
R=Path(__file__).resolve().parents[1]
B=R/'build'
N=R/'tools'
K=N
T=Path(os.environ['SPORE_BUILDER_JAVA']).parent
M=json.loads((R/'recipe.json').read_bytes())
NDK=Path(os.environ['SPORE_BUILDER_NDK'])/'toolchains/llvm/prebuilt/windows-x86_64/bin'
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def check(path,key):
    if sha(path)!=M[key]:raise ValueError(f'Identity mismatch: {key} {sha(path)}')
    return path
def prepare():
    B.mkdir(exist_ok=True)
    ipa=next((p for p in R.glob('*.ipa') if sha(p)==M['ipa']),None)
    if not ipa:raise ValueError('Missing matching IPA')
    with zipfile.ZipFile(ipa) as z:
        raw=z.read(M['member'])
        if hashlib.sha256(raw).hexdigest()!=M['binary']:raise ValueError('Unexpected Mach-O')
        (B/'Spore2').write_bytes(raw)
    for script,args in [('inventory',['--ipa',ipa]),('objc',[])]:
        subprocess.run([sys.executable,'-B',R/f'tools/{script}.py',*args],check=True,cwd=R)
def plan():
    raw=check(B/'Spore2','binary').read_bytes()
    m=json.loads((B/'inventory/macho.json').read_bytes())
    u=lambda pc:int.from_bytes(raw[pc-4096:pc-4094],'little')
    sign=lambda x,b:x-(1<<b) if x>>(b-1) else x
    pcs={}; switches={}; unknown=[]
    for f in m['code']:
        if f['mode']!='thumb':continue
        a=f['address']; end=a+f['size']; work=[a]
        while work:
            p=work.pop()
            while a<=p<end and p not in pcs:
                v=u(p); pcs[p]=2
                if v>>11==30:
                    w=u(p+2)
                    if w>>11 not in (29,31):
                        unknown.append(hex(p)); break
                    pcs[p]=4
                    t=p+4+sign(v&2047,11)*4096+2*(w&2047)
                    if w>>11==29:t&=~3
                    if t in (0xde1e4,0xde208):break
                    if a<t<end and w>>11==31:work.append(t);break
                    if t in (0xdd068,0xdd080,0xdd098,0xdd0b8):
                        width={0xdd068:1,0xdd080:1,0xdd098:2,0xdd0b8:4}[t]
                        def read(i):
                            k=p+4-4096+i*width
                            return int.from_bytes(raw[k:k+width],'little',signed=i>0 and t!=0xdd068)
                        if read(0)>4096:raise ValueError(hex(p))
                        dest=[p+4+read(i)*(1 if width==4 else 2) for i in range(1,read(0)+2)]
                        if not all(a<=x<end and x%2==0 for x in dest):raise ValueError((hex(p),dest))
                        switches[p]=dest;work.extend(dest);break
                    p+=4;continue
                if 0xd000<=v<0xde00:work.append(p+4+2*sign(v&255,8))
                if v>>11==28:
                    work.append(p+4+2*sign(v&2047,11));break
                if v>>8==0xbd or v&0xff80==0x4700 or v&0xff87 in (0x4687,0x4487):break
                p+=2
    print(len(pcs),'Thumb,',len(switches),'switches; undecoded',unknown[:20],flush=True)
    (B/'switches.json').write_text(json.dumps(switches))
    ranges=[]
    for p,w in sorted(pcs.items()):
        if ranges and ranges[-1][2]==p and p-ranges[-1][0]<65000:ranges[-1][2]=p+w
        else:ranges.append([p,p,p+w])
    ranges.append([0xdd068,0xdd0e8,0xdd0e8])
    return ranges

def export(image,ranges,name):
    work=B/'ghidra'
    work.mkdir(exist_ok=True)
    dst=B/name;dst.mkdir(exist_ok=True)
    script=check(K/'ExportObjectPcode.java','exporter')
    src=script.read_text(encoding='utf8')
    # Avoid recursive disassembly over literal pools and switch tables.
    src=src[:src.index('                var insn =')]+'''                int expected = address.compareTo(thumb) < 0 ? 0 : 1;
                var context = new ghidra.program.model.lang.ProcessorContextImpl(currentProgram.getLanguage());
                
                context.setValue(thumbMode,java.math.BigInteger.valueOf(expected));
                var buffer = new ghidra.program.model.mem.MemoryBufferImpl(currentProgram.getMemory(),address);
                var proto = currentProgram.getLanguage().parse(buffer, context, false);
                var insn = new ghidra.app.util.PseudoInstruction(currentProgram,address,proto,buffer,context);
                if (address.add(insn.getLength()).compareTo(end)>0) throw new IllegalStateException(address.toString());
'''+src[src.index('                out.printf("insn'):]
    (work/script.name).write_text(src)
    spec=dst/'ranges.tsv'
    spec.write_text(''.join(f'r{a:x}\t{a:x}\t{b:x}\t{c:x}\t-\n' for a,b,c in ranges))
    marker=dst/'complete'
    marker.unlink(missing_ok=True)
    cmd=[T/'java.exe','-Xmx1536m','-Djava.awt.headless=true',f'-Duser.home={work}',
         '-Djava.system.class.loader=ghidra.GhidraClassLoader',*[f'-Dapplication.{key}dir={work/key}' for key in ('settings','cache','temp')],
         '-cp',Path(os.environ['SPORE_BUILDER_GHIDRA'])/'Ghidra/Framework/Utility/lib/Utility.jar','ghidra.Ghidra','ghidra.app.util.headless.AnalyzeHeadless',
         work,'Export','-import',image,'-deleteProject','-overwrite','-noanalysis','-max-cpu','2','-scriptPath',work,
         '-postScript',script.name,'--ranges',spec,dst]
    with (dst/'export.log').open('wb') as out:
        subprocess.run(cmd,stdout=out,stderr=subprocess.STDOUT,check=True)
    if not marker.exists():raise RuntimeError(dst/'export.log')
    print(name,'OK',flush=True)
if __name__=='__main__':
    check(N/'lower.py','lower')
    prepare()
    export(B/'Spore2',plan(),'pcode')
