"""Asset-free source verification. Run before compiling the Windows executable."""
import ast,hashlib,json,subprocess
from pathlib import Path
import xml.etree.ElementTree as ET

tracked=subprocess.check_output(['git','ls-files','-z']).decode().split('\0')[:-1]
assert 'Builder/native-kit/recipe.json' in tracked
for name in tracked:
    p=Path(name)
    assert p.suffix in {'.cs','.py','.java','.c','.inc','.map','.properties','.xml','.manifest','.json','.md','.txt','.ps1','.yml'} or name in ('.gitignore','.gitattributes','LICENSE') or p.name == 'LICENSE', name
    assert not {'.private','build','out','portable-cache'}.intersection(p.parts)
    text=p.read_text('utf-8-sig')
    assert '\0' not in text and ('-----BEGIN '+'PRIVATE KEY') not in text,name
    if p.suffix=='.py': ast.parse(text)
inference_tree=ast.parse(Path("Builder/hd/inference.py").read_text(encoding="utf8"))
assert not any(isinstance(n,ast.Constant) and n.value=="-g" for n in ast.walk(inference_tree)), "Allow the upstream default GPU selection"
modules={'archive','cells','inference','pack','seams','terrain','textures'}
assert {n for n in tracked if n.startswith('Builder/hd/')}=={'Builder/hd/'+n+'.py' for n in modules}
assert 'Copyright (c) 2026 NoxiousGit' in Path('LICENSE').read_text(encoding='utf8')
import re
pins=Path('docs/DEPENDENCIES.md').read_text(encoding='utf8')
profiles=''.join(Path(p).read_text(encoding='utf-8-sig') for p in ('Builder/DependencyProfiles.cs','Builder/portable/ToolCache.cs'))
hashes=re.findall(r'\b[0-9a-f]{64}\b',pins)
assert len(set(hashes))==12 and all(h in profiles for h in hashes)
k=Path('Builder/native-kit')
m=json.loads((k/'recipe.json').read_bytes())
for key,source in [('lower','lower.py'),('exporter','ExportObjectPcode.java')]:
    assert hashlib.sha256((k/'tools'/source).read_bytes()).hexdigest()==m[key]
assert m['ipa'] in (k/'android/ipa.properties').read_text()
assert m['ipa'] in Path('Builder/Core.cs').read_text(encoding='utf8')
a=ET.parse(k/'android/AndroidManifest.xml').getroot()
assert a.get('package')=='org.sporecreatures.recomp'
assert a.get('{http://schemas.android.com/apk/res/android}versionName')==m['version']=='1.0'
assert not a.findall('uses-permission')
assert len(a.findall('application/activity'))==1
print(len(tracked),'tracked source and notice files checked')
