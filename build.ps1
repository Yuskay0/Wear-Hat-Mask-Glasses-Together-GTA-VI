$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$outDir = Join-Path $root 'dist'
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

$vcvars = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
if (-not (Test-Path $vcvars)) {
    throw "vcvars64.bat not found at $vcvars"
}

$bat = Join-Path $outDir '_build.bat'
@"
call "$vcvars" >nul
cl.exe /nologo /O2 /MT /std:c++20 /W4 /WX- /LD /EHsc "$root\src\hat_mask_combo.cpp" /Fo"$outDir\hat_mask_combo.obj" /Fe"$outDir\hat_mask_combo.asi" /link /DLL user32.lib psapi.lib kernel32.lib
"@ | Set-Content -Path $bat -Encoding ASCII

& cmd.exe /c "`"$bat`""
if ($LASTEXITCODE -ne 0) { throw "Build failed ($LASTEXITCODE)" }

Remove-Item -Force -ErrorAction SilentlyContinue "$outDir\*.obj", "$outDir\*.exp", "$outDir\*.lib", $bat
Copy-Item -Force "$root\hat_mask_combo.toml" "$outDir\hat_mask_combo.toml"
Write-Host "Built $outDir\hat_mask_combo.asi"
