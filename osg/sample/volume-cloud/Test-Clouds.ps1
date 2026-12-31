param(
    [Parameter(Mandatory)][string]$Exe,
    [Parameter(Mandatory)][string]$OutputDir
)
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null
function Save-CloudCapture([string]$Name, [string[]]$Options) {
    $file = Join-Path $OutputDir "$Name.ppm"
    & $Exe --size 640 360 --type $id --capture $file @Options | Out-Null
    if ($LASTEXITCODE -ne 0 -or !(Test-Path $file)) { throw "Capture failed for $Name" }
}
$heights = [ordered]@{ cumulus=3; stratus=1.15; cirrus=7.6; congestus=4.35 }
foreach ($id in $heights.Keys) {
    Save-CloudCapture "$id-default" @('--native')
    Save-CloudCapture "$id-low" @('--native','--quality',56)
    Save-CloudCapture "$id-high" @('--native','--quality',160)
    Save-CloudCapture "$id-inside" @('--native','--eye',0,0,$heights[$id],'--pitch',0)
    Save-CloudCapture "$id-above" @('--native','--eye',0,0,($heights[$id]+4),'--pitch',-0.56)
    Save-CloudCapture "$id-sun" @('--native','--yaw',0.45,'--pitch',0.32,'--quality',160)
    Save-CloudCapture "$id-away" @('--native','--yaw',-2.69,'--pitch',0.32,'--quality',56)
    Save-CloudCapture "$id-clear" @('--coverage',0)
    Save-CloudCapture "$id-motion" @('--motion','--frames',12)
    Save-CloudCapture "$id-wind" @('--wind-only','--frames',12)
    Save-CloudCapture "$id-turn" @('--turn-only','--frames',12)
}
# Hold the camera fixed while varying moisture and the direction of light.
$id = 'stratus'
Save-CloudCapture 'stratus-broken' @('--native','--coverage',0.42)
Save-CloudCapture 'stratus-overcast' @('--native','--coverage',0.82)
Save-CloudCapture 'stratus-grazing' @('--eye',0,0,1.75,'--pitch',-0.12,'--sun',0.10)
$hashes = Get-FileHash (Get-ChildItem $OutputDir -Filter '*-clear.ppm').FullName
if (($hashes.Hash | Sort-Object -Unique | Measure-Object).Count -ne 1) { throw 'Clear skies differ' }
foreach ($mode in 'native','temporal') {
    $options = @()
    if ($mode -eq 'native') { $options += '--native' }
    foreach ($case in 'wind','move','fast') {
        $motion = switch ($case) {
            'wind' { '--wind-only','--coverage','0.36' }
            'move' { '--forward','0.65','--coverage','0.36' }
            'fast' { '--forward','3','--coverage','0.40' }
        }
        $file = Join-Path $OutputDir "thin-$mode-$case.ppm"
        & $Exe --type congestus --size 512 288 --pitch 0.32 --frames 36 --capture $file @options @motion | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "Thin cloud capture failed for $mode $case" }
    }
    $file = Join-Path $OutputDir "forward-$mode.ppm"
    & $Exe --size 800 448 --type congestus --pitch 0.18 --forward 3 --frames 48 --capture $file @options | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Forward capture failed for $mode" }
}
& $Exe --size 481 271 --check-modes
if ($LASTEXITCODE -ne 0) { throw 'Mode switch failed' }
& $Exe --size 800 448 --motion --benchmark
exit $LASTEXITCODE
