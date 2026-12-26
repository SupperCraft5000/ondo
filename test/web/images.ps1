# Makes the pictures in docs/img from scene.html with Microsoft Edge (Windows). Needs ffmpeg and a run of build.ps1.
#   pwsh -NoProfile -File test/web/images.ps1
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot/../..").Path
$target = (New-Item -ItemType Directory -Force "$root/docs/img").FullName
$seiten = @{ cover = 'p_cover'; ring = 'p_ring'; playing = 'p_bars'; clock = 'a_uhr'; menu = '4_menue'; wifi = 'e_netze' }
foreach ($n in $seiten.Keys) { ffmpeg -v error -y -i "$root/build/ui_$($seiten[$n]).ppm" -vf 'scale=iw*2:ih*2:flags=lanczos' "$root/build/d_$n.png"; if ($LASTEXITCODE) { throw 'Run build.ps1 first' } }
Copy-Item "$root/build/d_cover.png" "$target/screen-cover.png"      # for the project page
Copy-Item "$root/build/d_ring.png" "$target/screen-ring.png"
Copy-Item "$root/build/d_playing.png" "$target/screen-bars.png"
$tmp = Join-Path ([IO.Path]::GetTempPath()) "ondo_$PID"
New-Item -ItemType Directory $tmp | Out-Null
$edge = "${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe"
$mock = Start-Process pwsh -ArgumentList '-NoProfile', '-File', "`"$PSScriptRoot/mock.ps1`"", '-Port', 8099 -PassThru -WindowStyle Hidden
try {
    Start-Sleep 2
    foreach ($k in 'hero', 'home', 'network', 'display') {
        Start-Process $edge -Wait -ArgumentList '--headless=new', '--disable-gpu', '--hide-scrollbars', '--lang=en-US', '--accept-lang=en-US',
            "--user-data-dir=`"$tmp\edge`"", '--window-size=1920,1080', '--virtual-time-budget=6000', "--screenshot=`"$tmp\$k.png`"", "http://localhost:8099/scene?k=$k"
        ffmpeg -v error -y -i "$tmp/$k.png" -vf 'crop=1920:1080:0:0,scale=1600:900:flags=lanczos' -q:v 3 "$target/$k.jpg"
        Write-Host "$k.jpg"
    }
} finally {
    Stop-Process -Id $mock.Id
    Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
}
