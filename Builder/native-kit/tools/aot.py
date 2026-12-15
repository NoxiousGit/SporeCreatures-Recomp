"""Spore ARMv6 adapter for the existing Nitro Kart 3D lowerer. No guest decoder in the APK."""
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from export import *
from concurrent.futures import ProcessPoolExecutor
import collections
sys.path.insert(0,str(N))
check(N/'lower.py','lower')
import lower as L
D=B/'aot'
P=B/'pcode'
SHIFT=11
RAW=check(B/'Spore2','binary').read_bytes()
BASE=0xed000
SIZE=0x4000000-BASE
META=json.loads((B/'inventory/macho.json').read_bytes())
ROM=RAW[:BASE-4096]
class Image:
    # Supply literals to the lowerer, share one external ROM across modules.
    def __len__(self):return len(ROM)
    def __iter__(self):return iter(())
    def __getitem__(self,index):return ROM[index]
class Region(L.Lower):
    def __init__(self,*a,**kw):
        boundaries=kw.pop("stop_calls")
        super().__init__(*a,**kw)
        self.stop_calls=boundaries
        for name,off,size in [('pc',0x5c,4),('TB',0x69,1)]:
            if name not in self.regs:
                node=L.Node('register',off,size,name)
                self.regs[name]=node
                self.slots[None,node]='%extra_'+name
                self.allocations['register',node]=(self.slots[None,node],node)
    def memory(self,op,dest,args,index):
        # ARMv6 packed DAT lengths are not necessarily word-aligned. The
        # emitted memory operation already uses align 1. Keep the range guard.
        self.packed=self.insn.pc in (0x4678c,0x46c9a,)
        super().memory(op,dest,args,index)
        self.packed=False
    def value(self,expr):
        if getattr(self,'packed',False) and expr.startswith('and i1 '):
            return expr.split()[2].rstrip(',')
        return super().value(expr)
    def indirect(self,op,target):
        if target!=self.regs['pc']:raise ValueError((op,target))
        self.emit('br label %done')
    def label(self,pc):
        if pc not in self.code and pc not in self.stop_addresses:
            self.stop_addresses[pc]=self.insn.mode
        return super().label(pc)
def generate(item):
    page,paths,entries=item
    code={}
    for name in paths:
        meta,part=L.parse(P/(name+'.pcode.tsv'))
        if meta[-1]!=0x1a1:raise ValueError(meta)
        for pc,i in part.items():
            if pc>>SHIFT!=page:continue
            if i.code!=RAW[pc-4096:i.next-4096] or pc in code:raise ValueError(hex(pc))
            code[pc]=i
    start=min(code)
    targets=sorted((entries & code.keys())-{start})
    calls={};stops={}
    for pc,i in code.items():
        for op,_,args,_ in i.ops:
            if op not in L.DIRECT or args[0].space!='ram':continue
            t=args[0].address
            if t not in code:
                if op=='CALL':calls[pc]=t
                else:stops[t]=i.mode
    gen=Region((start,start,0,0x1a1),code,readonly=[(4096,Image())],memory_size=SIZE,memory_base=BASE,
       save_vfp=True,fast_memory=True,diagnose_memory=True,compact_rom=True,indexed_rom=True,indexed_ranges=True,
       indexed_dispatch=True,local_ssa=True,return_pc=0x70000000,stop_calls=calls,
       stop_addresses=stops,resume_entries=targets,indirect_entries=[])
    ir=gen.render().replace('@translated',f'@mod_{page:x}')
    ir=f'@guest_ro0 = external global [{len(ROM)} x i8]\n'+ir.partition('\n')[2]
    path=D/f'm{page:x}.ll'
    data=ir.encode('ascii')
    if not path.exists() or path.read_bytes()!=data:path.write_bytes(data)
    return dict(page=page,count=len(code),first=start,entries=[start,*targets],ssa=gen.local_ssa_elided_stores,
       rom=sorted(gen.rom_readers),dispatch='@resume_dispatch_index' in ir,sha256=sha(path))
def scan():
    if not (P/'complete').is_file():raise ValueError('Incomplete SLEIGH export')
    paths=collections.defaultdict(list)
    entries={s['address'] for s in META['code']}
    for targets in json.loads((B/'switches.json').read_bytes()).values():entries.update(targets)
    for line in (P/'ranges.tsv').read_text().splitlines():
        name,a,_,e,_=line.split('\t')
        for page in range(int(a,16)>>SHIFT,((int(e,16)-1)>>SHIFT)+1):paths[page].append(name)
        for row in (P/(name+'.pcode.tsv')).read_bytes().splitlines():
            if row.startswith(b'insn'):
                _,pc,mode,raw,_=row.split(b'\t');pc=int(pc,16);n=pc+len(raw)//2
                if pc>>SHIFT!=n>>SHIFT: entries.add(n)
            elif row.startswith((b'op\tCALL\t',b'op\tCALLIND\t',b'op\tBRANCH\t',b'op\tCBRANCH\t')):
                if row.startswith(b'op\tCALL'):entries.add(n)
                arg=row.split(b'\t')[3]
                if arg.startswith(b'ram:'):entries.add(int(arg.split(b':')[1],16))
    return [(p,files,{x for x in entries if x>>SHIFT==p}) for p,files in paths.items()]
def headers(rows):
    init=META['initializers']
    bindings=META['bindings']
    with (B/'map.h').open('w') as h:
        print('typedef int (*Page)(uint32_t*);',file=h)
        for r in rows:print(f"extern int mod_{r['page']:x}(uint32_t*);",file=h)
        print('static const Page pages[512]={',file=h)
        for r in rows: print(f"[{r['page']}]=mod_{r['page']:x},",file=h)
        print('};\nstatic const uint32_t initializers[]={'+','.join(map(str,init))+'};',file=h)
        symbols=[s for s in sorted(bindings,key=lambda x:x['address']) if s['kind']=='stub']
        if any(s['address']!=0xddea8+12*i or not s['name'].isidentifier() for i,s in enumerate(symbols)):
            raise ValueError('Unexpected import layout')
        print('enum GuestImport {',file=h)
        for i,s in enumerate(symbols):print("    stub%s=%d,"%(s['name'],i),file=h)
        print("};",file=h)
        print('static const char *const stubs[]={',file=h)
        for s in sorted(bindings,key=lambda x:x['address']):
            if s['kind']=='stub': print(json.dumps(s['name'])+',',file=h)
        print('};\nstatic const struct {uint32_t slot,add;const char*name;} bindings[]={',file=h)
        for s in bindings:
            if s['kind'] in ('external','nonlazy'):print('{%d,%d,%s},'%(s['address'],s.get('addend',0),json.dumps(s['name'])),file=h)
        print('};',file=h)
def compile_one(pair):
    r,target=pair
    p=D/('m%x.ll'%r['page'])
    folder=D/target
    folder.mkdir(exist_ok=True)
    obj=folder/(p.stem+'.o')
    if sha(p)!=r['sha256']:raise ValueError('IR changed')
    stamp=obj.with_suffix('.sha256')
    if not (obj.is_file() and stamp.is_file() and stamp.read_text()==r['sha256']+sha(obj)):
        pending=obj.with_suffix('.pending')
        subprocess.run([NDK/'clang.exe','--target='+target,'-O1',*(['-fPIC'] if 'android' in target else []),'-Wno-override-module','-c',p,'-o',pending],check=True)
        pending.replace(obj)
        stamp.write_text(r['sha256']+sha(obj))
    return obj
if __name__=='__main__':
    D.mkdir(exist_ok=True)
    with ProcessPoolExecutor(min(7,os.cpu_count() or 2)) as pool:
        if '--compile' not in sys.argv:
            tasks=scan()
            jobs=[(p,pool.submit(generate,(p,paths,ent))) for p,paths,ent in tasks]
            rows=[];errors=[]
            for page,future in jobs:
                try:rows.append(future.result())
                except Exception as e:
                    print(hex(page<<SHIFT),str(e),flush=True);errors.append(page)
            if errors:raise ValueError(f'{len(errors)} failed pages')
            rows.sort(key=lambda x:x['page'])
            headers(rows)
            (D/'index.json').write_text(json.dumps(rows))
            print(len(rows),'modules',sum(r['count'] for r in rows),'instructions',sum(r['ssa'] for r in rows),'elided',flush=True)
        else:rows=json.loads((D/'index.json').read_bytes())
        for target in sys.argv[1:] or [M['target']]:
            if target.startswith('--'):continue
            for i,obj in enumerate(pool.map(compile_one,[(r,target) for r in rows])):
                if i%50==0:print(i,target,flush=True)


