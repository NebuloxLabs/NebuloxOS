$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$systemSubst=Join-Path $env:SystemRoot 'System32\subst.exe'
if(Get-PSDrive -Name W -ErrorAction SilentlyContinue){throw 'Drive W: is already in use'}
if((& $systemSubst) -match '^W:'){throw 'Drive W: is already mapped'}
& $systemSubst 'W:' $root
if($LASTEXITCODE){throw 'Could not create workspace drive alias'}
try {
    if(!(Test-Path -LiteralPath 'W:\scripts\build-sdl2-b.sh')){throw 'Wrong drive alias target'}
    $env:PATH="W:\sdk\msys2\usr\bin;$env:SystemRoot\System32;$env:SystemRoot"
    foreach($v in 'BASH_ENV','ENV','MSYS2_PATH_TYPE','GIT_DIR','GIT_WORK_TREE'){
        Remove-Item -LiteralPath "Env:$v" -ErrorAction SilentlyContinue
    }
    Push-Location -LiteralPath 'W:\'
    try {
        $log=Join-Path $root 'evidence\SDL2-BUILD.log'
        $timer=[Diagnostics.Stopwatch]::StartNew()
        & 'W:\sdk\msys2\usr\bin\bash.exe' --noprofile --norc '/w/scripts/build-sdl2-b.sh' *> $log
        $code=$LASTEXITCODE
        $timer.Stop()
        "ElapsedSeconds=$($timer.Elapsed.TotalSeconds)" | Add-Content -LiteralPath $log
        Get-Content -LiteralPath $log -Tail 35
        if($code){throw "SDL2 build failed with exit code $code"}
    } finally {Pop-Location}
} finally {
    & $systemSubst 'W:' /d
    if($LASTEXITCODE){throw 'Could not release workspace drive alias'}
}
