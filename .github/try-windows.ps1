# Uses the finished Roomy.exe on made-up projects, off screen and in a real window.
$ErrorActionPreference = 'Stop'
$env:BLOOD_UI_PREFER_WARP = '1'   # The build machine has no graphics card.
$exe = (Resolve-Path Roomy.exe).Path
New-Item -ItemType Directory -Force shots | Out-Null
$shots = (Resolve-Path shots).Path
$top = 'C:\Sample\Projects'
function Make($path, $mb) {
    New-Item -ItemType Directory -Force (Split-Path "$top\$path") | Out-Null
    fsutil file createnew "$top\$path" ([long]$mb * 1000000) | Out-Null
}
Make 'film\final-cut.mov' 273; Make 'film\raw-01.mov' 178; Make 'film\raw-02.mov' 115
Make 'shop\package.json' 0; Make 'shop\node_modules\next\next.node' 138; Make 'shop\node_modules\three\three.js' 71
Make 'shop\node_modules\typescript\tsc.js' 58; Make 'shop\.next\cache.bin' 101; Make 'shop\public\hero.mov' 78
Make 'engine\Cargo.toml' 0; Make 'engine\target\debug\engine.exe' 220; Make 'engine\target\release\engine.exe' 94; Make 'engine\assets\world.pak' 120
Make 'lab\data\samples.csv' 147; Make 'lab\.venv\pyvenv.cfg' 0; Make 'lab\.venv\lib\torch.dll' 157
Make 'design\poster.psd' 92; Make 'backup\target\family-photos.zip' 94

$problems = @()
# Runs scripts side by side, two at a time, and notes what went wrong instead of stopping.
function Run([string[]]$scripts) {
    $busy = @()
    $wait = [System.Collections.Generic.Queue[string]]::new([string[]]$scripts)
    while ($wait.Count -or $busy.Count) {
        while ($wait.Count -and $busy.Count -lt 2) {
            $steps = $wait.Dequeue()
            $busy += [pscustomobject]@{ Steps = $steps; From = Get-Date; P = Start-Process $exe -ArgumentList "--script $steps" -PassThru -WorkingDirectory $shots }
        }
        Start-Sleep -Milliseconds 200
        $busy = @(foreach ($b in $busy) {
            $sec = ((Get-Date) - $b.From).TotalSeconds
            $b.P.Refresh()
            if (-not $b.P.HasExited -and $sec -lt 80) { $b; continue }
            $note = if ($b.P.HasExited) { "exit $($b.P.ExitCode)" } else { "still running, stopped" }
            Write-Host ("{0:n1}s, {1:n1}s of CPU, {2}: {3}" -f $sec, $b.P.TotalProcessorTime.TotalSeconds, $note, $b.Steps)
            if (-not $b.P.HasExited) { $b.P.Kill() }
            if ($note -ne 'exit 0') { $script:problems += "${note}: $($b.Steps)" }
        })
    }
}
# Drawing takes about a second a frame here, so all but one of these skip the movement.
Run @(
    'start now wait:200 start.png'
    'memory still rest wait:20 memory.png'
    "$top still rest wait:20 rings.png"
    "$top still rest click:379,27 rest wait:20 blocks.png"
    "$top still rest click:519,27 rest wait:20 city.png"
    "$top still rest click:449,27 rest wait:20 bubbles.png"
)

# Tick two folders, review them, and move them to the Recycle Bin.
Run @("$top still rest click:1030,150 rest wait:20 clean.png click:1030,336 click:1030,380 rest wait:20 ticked.png click:1030,562 rest wait:20 review.png click:1030,332 rest wait:20 moved.png")
# Tick any folder in the list, confirm, and move it there too.
Run @("$top still rest wait:20 click:925,197 rest wait:20 picked.png click:1030,150 rest wait:20 confirm.png click:746,448 rest wait:20 tossed.png")
Write-Host "Oddly named programs that really run here: $((Get-Process | Where-Object Name -match '\.exe\d' | ForEach-Object Name) -join ', ')"
$bin = @((New-Object -ComObject Shell.Application).Namespace(10).Items() | ForEach-Object { $_.Name })
Write-Host "In the Recycle Bin: $($bin -join ', ')"
if (Test-Path "$top\engine\target") { $problems += 'engine\target was not moved' }
if (Test-Path "$top\shop\node_modules") { $problems += 'shop\node_modules was not moved' }
if (Test-Path "$top\film") { $problems += 'film was ticked and confirmed, but not moved' }
if ('film' -notin $bin) { $problems += 'film is not in the Recycle Bin' }
if ('target' -notin $bin -or 'node_modules' -notin $bin) { $problems += 'They are gone, but not in the Recycle Bin' }
if (-not (Test-Path "$top\backup\target\family-photos.zip")) { $problems += 'It touched a folder that is not a build' }
if (-not (Test-Path "$top\shop\public\hero.mov")) { $problems += 'It touched a file that is not a build' }

# A real window: does it open, stay open, and rest?
$p = Start-Process $exe -ArgumentList $top -PassThru
Start-Sleep 8
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$area = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
$map = New-Object System.Drawing.Bitmap $area.Width, $area.Height
[System.Drawing.Graphics]::FromImage($map).CopyFromScreen($area.Location, [System.Drawing.Point]::Empty, $area.Size)
$map.Save("$shots\window.png")
$p.Refresh()
if ($p.HasExited) { $problems += "The window closed by itself with exit $($p.ExitCode)" }
else {
$one = $p.TotalProcessorTime; Start-Sleep 5; $p.Refresh()
Write-Host ("Window: '{0}', {1:n0} MB, {2:n1}% of one core while idle" -f $p.MainWindowTitle, ($p.WorkingSet64 / 1MB), (($p.TotalProcessorTime - $one).TotalSeconds / 5 * 100))
[void]$p.CloseMainWindow()
if (-not $p.WaitForExit(10000)) { $p.Kill(); $problems += 'It did not close when asked' } else { Write-Host "Closed with exit $($p.ExitCode)" }
}
$problems | ForEach-Object { Write-Host "PROBLEM: $_" }
if ($problems.Count) { exit 1 }
