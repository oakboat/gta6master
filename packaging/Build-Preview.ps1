[CmdletBinding()]
param([string]$Root = (Join-Path $PSScriptRoot 'Preview3-x64'), [string]$TrainerAnterior = 'F:\Games\GTAVI-Master-ES\trainer')
$ErrorActionPreference = 'Stop'
function Invoke-Checked {
    param([string]$Program, [string[]]$Arguments)
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "Error $LASTEXITCODE al ejecutar $Program" }
}
if (Get-Process -Name victory,gta6master,gta6master-cli,leonida,leonida_sm -ErrorAction SilentlyContinue) { throw 'Cierra los trainers y el juego antes de compilar.' }
if (Test-Path -LiteralPath $Root) { throw "La carpeta $Root ya existe. Usa otro directorio con -Root; no se sobrescribe nada." }
$VSWhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (!(Test-Path -LiteralPath $VSWhere)) { throw 'No se encuentra Visual Studio Installer. Se requiere Visual Studio 2022 con Desarrollo para el escritorio con C++.' }
$VS = @(& $VSWhere -latest -products '*' -version '[17.0,18.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath) | Select-Object -First 1
if (!$VS) { throw 'No se encuentra Visual Studio 2022 con las herramientas C++ x64.' }
$CMake = Join-Path $VS 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
if (!(Test-Path -LiteralPath $CMake)) { $CMake = (Get-Command cmake.exe -ErrorAction Stop).Source }
Invoke-Checked $CMake @('--version')
$Root = [IO.Path]::GetFullPath($Root)
$Source = Split-Path -Parent $PSScriptRoot
$Build = Join-Path $Root 'build'
$Install = Join-Path $Root 'trainer'
New-Item -ItemType Directory -Path $Root | Out-Null
if (Test-Path -LiteralPath $TrainerAnterior -PathType Container) {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $backup = Join-Path $Root 'trainer-anterior.zip'
    [IO.Compression.ZipFile]::CreateFromDirectory($TrainerAnterior,$backup)
    $zip = [IO.Compression.ZipFile]::OpenRead($backup)
    try {
        foreach ($file in Get-ChildItem -LiteralPath $TrainerAnterior -Recurse -File -Force) {
            $name = $file.FullName.Substring((Get-Item -LiteralPath $TrainerAnterior).FullName.TrimEnd('\').Length+1)
            $entry = $zip.GetEntry($name.Replace('\','/'))
            if (!$entry) { $entry = $zip.GetEntry($name) }
            if (!$entry) { throw "Falta $name en la copia" }
            $stream = $entry.Open()
            try { $hash = (Get-FileHash -InputStream $stream).Hash } finally { $stream.Dispose() }
            if ($hash -ne (Get-FileHash -LiteralPath $file.FullName).Hash) { throw "Copia distinta: $name" }
        }
    } finally { $zip.Dispose() }
}
Write-Host '===== CONFIGURANDO COMPILACION X64 =====' -ForegroundColor Cyan
Invoke-Checked $CMake @('-S',$Source,'-B',$Build,'-G','Visual Studio 17 2022','-A','x64','-DBUILD_TESTING=OFF',"-DCMAKE_GENERATOR_INSTANCE=$VS")
Write-Host '===== COMPILANDO RELEASE =====' -ForegroundColor Cyan
Invoke-Checked $CMake @('--build',$Build,'--config','Release','--parallel','8')
Invoke-Checked $CMake @('--install',$Build,'--config','Release','--prefix',$Install)
$Files = @('gta6master.exe','gta6master.dll','gta6master-cli.exe')
foreach ($File in $Files) {
    if (!(Test-Path -LiteralPath (Join-Path $Install $File) -PathType Leaf)) { throw "Falta el fichero $File" }
}
Get-FileHash -LiteralPath @($Files | ForEach-Object {Join-Path $Install $_}) -Algorithm SHA256 | Format-Table -AutoSize
Write-Host "`nCOMPILACION E INSTALACION COMPLETADAS: $Install" -ForegroundColor Green
Write-Host 'Abre el nuevo gta6master.exe cuando el juego este en modo historia.'
Write-Host 'Selecciona Language / Idioma > Espanol (Espana).'
Write-Host 'La version anterior permanece intacta. Esta compilacion no incluye pruebas de juego.'
