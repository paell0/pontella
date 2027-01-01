# Run after build-installer.cmd, using its clean package directory for runtime dependencies.
param(
    [Parameter(Mandatory)][string]$Build,
    [Parameter(Mandatory)][string]$Package,
    [Parameter(Mandatory)][string]$Output
)
$ErrorActionPreference = 'Stop'
$project = Get-Content "$PSScriptRoot/../CMakeLists.txt" -Raw
if ($project -notmatch 'project\(pontella VERSION ([0-9.]+)') { throw 'Missing version' }
$name = "Pontella-$($Matches[1])-Windows-x64-portable"
$target = Join-Path (New-Item -ItemType Directory -Force -Path $Output).FullName "$name.zip"
$exe = Get-Item -LiteralPath "$Build/pontella-portable.exe"
$runtime = (Resolve-Path -LiteralPath $Package).Path
# Only ship runtime binaries and license texts. Never archive a used profile.
$files = @(Get-ChildItem -LiteralPath $runtime -File -Filter '*.dll' |
    Where-Object Name -ne 'pontella-camara.dll')
foreach ($dir in 'platforms','generic','imageformats','networkinformation','styles','tls','licencias') {
    $filter = if ($dir -eq 'licencias') { '*.txt' } else { '*.dll' }
    $files += Get-ChildItem -LiteralPath "$runtime/$dir" -File -Filter $filter
}
foreach ($needed in 'platforms/qwindows.dll','tls/qopensslbackend.dll','Qt6Core.dll','licencias/GPL-3.0.txt') {
    if (!(Test-Path -LiteralPath "$runtime/$needed" -PathType Leaf)) { throw "Missing $needed" }
}
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [IO.Compression.ZipFile]::Open($target, 'Create')
try {
    function Add-PortableFile([string]$path, [string]$entry) {
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $path, "Pontella/$entry")
    }
    Add-PortableFile $exe.FullName 'Pontella.exe'
    Add-PortableFile "$PSScriptRoot/portable.txt" 'README.txt'
    foreach ($file in $files) {
        Add-PortableFile $file.FullName $file.FullName.Substring($runtime.Length + 1).Replace('\','/')
    }
} finally {
    $zip.Dispose()
}
Write-Output $target
