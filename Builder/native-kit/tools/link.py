import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from export import *
target=M["target"]
d=B/'aot'/target
rows=json.loads((B/'aot/index.json').read_bytes())
objects=[d/('m%x.o'%r['page']) for r in rows]
args=B/('arm64.rsp')
args.write_text('\n'.join('"'+x.as_posix()+'"' for x in objects))
cc=[NDK/'clang.exe','--target='+target,'-std=c11','-O1','-Ibuild','native/runtime.c','-Werror=implicit-function-declaration']
out=B/'libspore.so'
subprocess.run([*cc,'-shared','-fPIC','-fvisibility=hidden','-Wl,-z,defs,-z,max-page-size=16384,-soname,libspore.so','-Wl,--exclude-libs,ALL','-Wl,--version-script=native/public.map','-Wl,--strip-all','@'+str(args),'-laaudio','-lGLESv1_CM','-lEGL','-landroid','-llog','-lz','-lm','-o',out],check=True,cwd=R)
print(sha(out),out.name)

