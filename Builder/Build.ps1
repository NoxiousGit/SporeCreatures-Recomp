$ErrorActionPreference = 'Stop'
$compiler = Join-Path $env:WINDIR 'Microsoft.NET/Framework64/v4.0.30319/csc.exe'
$options = @('/nologo','/target:winexe','/platform:x64','/optimize+','/codepage:65001',
    '/out:SporeCreatures-Recomp-Builder.exe','/win32manifest:Builder.manifest')
$references = @('/reference:System.dll','/reference:System.Core.dll','/reference:System.Drawing.dll','/reference:System.Windows.Forms.dll','/reference:System.Xml.dll','/reference:System.Net.Http.dll','/reference:System.Web.Extensions.dll','/reference:System.IO.Compression.dll','/reference:System.IO.Compression.FileSystem.dll')
$files = @('Core.cs','Game.cs','MainForm.cs','PipelineTools.cs','Program.cs','PortablePipelines.cs','DependencyProfiles.cs','portable/ToolCache.cs','portable/ToolSession.cs') | ForEach-Object { Join-Path $PSScriptRoot $_ }
Push-Location $PSScriptRoot
try {
    & $compiler @options @references @files
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
} finally { Pop-Location }
