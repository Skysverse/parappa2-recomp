<#
Builds parappa2.exe from your own disc image.
  .\build.ps1                 uses the only .iso in this folder
  .\build.ps1 -Iso D:\p2.iso  uses that image
The image is only read. Extracted files and generated code stay in .\extracted and .\generated.
#>
param([string]$Iso, [switch]$Fast)
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot
function Find-Tool([string]$Name, [string[]]$Extra, [string]$Hint) {
  $c = Get-Command $Name -ErrorAction SilentlyContinue | Select-Object -First 1
  if ($c) { return $c.Source }
  foreach ($p in $Extra) { if (Test-Path -LiteralPath $p) { return $p } }
  throw "$Name was not found. Install it with: $Hint"
}
$python = Find-Tool 'python' @() 'winget install Python.Python.3.12'
$clang  = Find-Tool 'clang++' @("$env:ProgramFiles\LLVM\bin\clang++.exe") 'winget install LLVM.LLVM'
$env:PATH = (Split-Path $clang) + ';' + $env:PATH   # CMake also needs the linker and resource compiler that sit next to clang
$cmake  = Find-Tool 'cmake' @("$env:ProgramFiles\CMake\bin\cmake.exe") 'winget install Kitware.CMake'
$ninja  = Find-Tool 'ninja' @() 'winget install Ninja-build.Ninja'
if (-not $Iso) {
  $found = @(Get-ChildItem -LiteralPath $PSScriptRoot -Filter *.iso)
  if ($found.Count -ne 1) { throw 'Pass the disc image: .\build.ps1 -Iso "C:\path\to\PaRappa the Rapper 2 (USA).iso"' }
  $Iso = $found[0].FullName
}
$Iso = (Resolve-Path -LiteralPath $Iso).Path
function Invoke-Step([string]$What, [scriptblock]$Do) { Write-Host "== $What"; & $Do; if ($LASTEXITCODE -ne 0) { throw "$What failed" } }
Invoke-Step 'Reading program files from the disc image' { & $python -I tools/iso_extract.py $Iso extracted SCUS_971.67 MDL/ IRX/ | Out-Null }
$hash = (Get-FileHash -LiteralPath 'extracted\SCUS_971.67' -Algorithm SHA256).Hash
if ($hash -ne 'F5ED5F7A76D998B28AB0E9AEE4567D3AFC144B2253D42BDB19461FAD66A37A6E') { throw "This is not the supported release (USA, SCUS-97167). Program hash: $hash" }
Invoke-Step 'Recompiling the main program' { & $python recomp/ee_recomp.py extracted generated }
Invoke-Step 'Recompiling the sound modules' { & $python recomp/iop_recomp.py extracted generated }
Invoke-Step 'Recompiling the geometry program' { & $python recomp/vu_recomp.py extracted generated }
$dir = 'build-release'; $lto = 'ON'; $prof = (Join-Path $PSScriptRoot 'tools\parappa2.profdata').Replace('\', '/'); if ($Fast) { $dir = 'build'; $lto = 'OFF'; $prof = '' }
Invoke-Step 'Configuring' { & $cmake -G Ninja -B $dir "-DCMAKE_MAKE_PROGRAM=$ninja" "-DCMAKE_CXX_COMPILER=$clang" -DCMAKE_BUILD_TYPE=Release "-DPR2_LTO=$lto" "-DPR2_PROFILE=$prof" | Out-Null }
Invoke-Step 'Compiling' { & $cmake --build $dir }
New-Item -ItemType Directory -Force -Path dist | Out-Null
Copy-Item -LiteralPath "$dir\parappa2.exe" -Destination dist\parappa2.exe -Force
Write-Host "Done: $PSScriptRoot\dist\parappa2.exe"
