# Builds Roomy.exe next to this script: one file, with nothing to install beside it.
# Needs Blood 0.0.28, Clang with lld-link, and a Developer PowerShell (Visual Studio C++ tools).
#
# `blood build` can't yet leave out the console window, add an icon or link the C runtime in
# (anomalyco/blood issues 353 and 1470). So Blood writes its LLVM IR and the last step is done here.
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
Set-Location $PSScriptRoot
$ir = Join-Path $PSScriptRoot '.blood/windows-ir'
if (Test-Path $ir) { Remove-Item $ir -Recurse -Force }
blood build roomy.main --release --target x86_64-pc-windows-msvc --emit ir -o $ir
$manifest = Get-Content "$ir/MANIFEST.txt"
function Split-Flags($text) { @($text.Trim() -split '\s+' | ForEach-Object { $_ -replace '=dll$', '=static' }) }
$flags = @()
$jobs = foreach ($line in $manifest) {
    # Each package's C files follow a line with their own flags.
    if ($line -match '^cflags: (.+)') { $irFlags = Split-Flags $Matches[1] }
    elseif ($line -match '^native-cflags: (.+)') { $flags = Split-Flags $Matches[1] }
    elseif ($line -match '^native-src: ([^ ]+) [0-9]') { [pscustomobject]@{ Src = $Matches[1]; Flags = $flags } }
    elseif ($line -match '^([0-9]{4}-[^ ]+\.ll) [0-9]') { [pscustomobject]@{ Src = $Matches[1]; Flags = $irFlags } }
}
New-Item -ItemType Directory "$ir/obj" | Out-Null
$objs = $jobs | ForEach-Object -ThrottleLimit ([Environment]::ProcessorCount) -Parallel {
    $ErrorActionPreference = 'Stop'
    Set-Location $using:ir
    $obj = 'obj/' + ($_.Src -replace '[/\\]', '_') + '.obj'
    $flags = $_.Flags
    & clang -c @flags $_.Src -o $obj 2>&1 | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "clang failed on $($_.Src)" }
    $obj
}
rc /nologo /fo "$ir/roomy.res" icon/roomy.rc
Push-Location $ir
Set-Content objects.rsp ($objs | ForEach-Object { '"' + $_ + '"' })
lld-link /nologo /out:"$PSScriptRoot/Roomy.exe" /subsystem:windows /entry:mainCRTStartup /machine:x64 `
    /stack:8388608 /opt:ref /opt:safeicf /Brepro /manifest:no `
    /nodefaultlib:msvcrt /nodefaultlib:vcruntime /nodefaultlib:ucrt '@objects.rsp' roomy.res `
    libcmt.lib libvcruntime.lib libucrt.lib kernel32.lib synchronization.lib bcrypt.lib ws2_32.lib `
    legacy_stdio_definitions.lib advapi32.lib user32.lib gdi32.lib ole32.lib oleaut32.lib uuid.lib dxguid.lib `
    d3d12.lib dxgi.lib dwrite.lib dcomp.lib dwmapi.lib imm32.lib shell32.lib shlwapi.lib psapi.lib version.lib
Pop-Location
Get-Item Roomy.exe
