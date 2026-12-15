$ErrorActionPreference = 'Stop'
$a = 'Builder/native-kit/android'
$d = New-Item -ItemType Directory -Force -Path ('build/check-' + [guid]::NewGuid().ToString('N'))
$shell = Join-Path $PSScriptRoot 'Builder/SporeCreatures-Recomp-Builder.exe'
$invalid = Join-Path $d.FullName 'unsupported.ipa'
Set-Content -LiteralPath $invalid -Value 'synthetic input'
foreach ($mode in 'apk','hd') {
    $log = Join-Path $d.FullName ($mode + '.log')
    & $shell --cli $mode $log $invalid $d.FullName | Out-Null
    $code = $LASTEXITCODE
    $lines = Get-Content -Raw -LiteralPath $log
    if ($code -ne 1 -or $lines -notmatch 'IPA SHA-256' -or $lines -match 'CHECK |RESULT |NETWORK_BYTES') {
        throw "Unexpected input validation for $mode"
    }
    Write-Output "Rejected synthetic input before dependency resolution for $mode"
}
$files = Get-ChildItem "$a/*.java","$a/test/*.java" | Where-Object Name -NotIn 'MainActivity.java','HdTestActivity.java','SidePad.java'
& javac --release 11 -encoding UTF-8 -d $d.FullName $files.FullName
if ($LASTEXITCODE) {throw 'javac failed'}
foreach ($test in 'PadTest','LanguageTest','VerifyTilt','VerifyPacks') {
    & java -cp $d.FullName "org.sporecreatures.recomp.$test" $d.FullName
    if ($LASTEXITCODE) {throw $test}
}
