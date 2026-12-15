$ErrorActionPreference = 'Stop'
$a = 'Builder/native-kit/android'
$d = New-Item -ItemType Directory -Force -Path ('build/check-' + [guid]::NewGuid().ToString('N'))
$files = Get-ChildItem "$a/*.java","$a/test/*.java" | Where-Object Name -NotIn 'MainActivity.java','HdTestActivity.java','SidePad.java'
& javac --release 11 -encoding UTF-8 -d $d.FullName $files.FullName
if ($LASTEXITCODE) {throw 'javac failed'}
foreach ($test in 'PadTest','LanguageTest','VerifyTilt','VerifyPacks') {
    & java -cp $d.FullName "org.sporecreatures.recomp.$test" $d.FullName
    if ($LASTEXITCODE) {throw $test}
}
