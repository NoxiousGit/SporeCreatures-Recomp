"""Asset-free source verification. Run before compiling the Windows executable."""
import ast,hashlib,json,subprocess
from pathlib import Path
import xml.etree.ElementTree as ET

tracked=subprocess.check_output(['git','ls-files','-z']).decode().split('\0')[:-1]
assert 'Builder/native-kit/recipe.json' in tracked
for name in tracked:
    p=Path(name)
    assert p.suffix in {'.cs','.py','.java','.c','.inc','.map','.properties','.xml','.manifest','.json','.md','.txt','.ps1','.yml'} or name in ('.gitignore','.gitattributes'), name
    assert not {'.private','build','out','portable-cache'}.intersection(p.parts)
    text=p.read_text('utf-8-sig')
    assert '\0' not in text and ('-----BEGIN '+'PRIVATE KEY') not in text,name
    if p.suffix=='.py': ast.parse(text)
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
