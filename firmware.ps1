# Downloads and checks the community firmware. Pinned, so that nothing else ever gets installed
# (MD5 of the file as on SourceForge: eee9fe620a381d60f289b2a7ab0cde75).
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$fw = @{
    Name   = 'baby_9.0.2_r17164'
    Sha256 = '465c81c258d8fb9058d8f6581887c7ab3eb666a506a1957bbe49bcc6837555dd'
    Url    = 'https://sourceforge.net/projects/lmsclients/files/squeezeos/baby_9.0.2_r17164.zip/download'
}

function Get-Text($Eintrag) {
    $r = [IO.StreamReader]::new($Eintrag.Open())
    try { $r.ReadToEnd() } finally { $r.Dispose() }
}

# Checks the ZIP and the contents of the image, returns the path of the image
function Get-Abbild([string]$Zip, [string]$Hardware, [int]$Revision) {
    $sha = (Get-FileHash -LiteralPath $Zip -Algorithm SHA256).Hash
    if ($sha -ne $fw.Sha256) { throw "Wrong checksum of $Zip. Delete the file and try again" }
    $bin = Join-Path (Split-Path $Zip) "$($fw.Name).bin"
    $aussen = [IO.Compression.ZipFile]::OpenRead($Zip)
    try {
        $e = @($aussen.Entries | Where-Object Name -like '*.bin')
        if ($e.Count -ne 1) { throw 'The ZIP does not contain exactly one image' }
        [IO.Compression.ZipFileExtensions]::ExtractToFile($e[0], $bin, $true)
    } finally { $aussen.Dispose() }

    $innen = [IO.Compression.ZipFile]::OpenRead($bin)
    try {
        $teile = @{}
        foreach ($e in $innen.Entries) { $teile[$e.Name] = $e }
        foreach ($n in 'board.version', 'upgrade.md5', 'root.cramfs') { if (-not $teile[$n]) { throw "The image lacks $n" } }
        # The updater in the radio does the same check again
        $passt = [regex]::Matches((Get-Text $teile['board.version']), '(\w+):(\d+)') |
            Where-Object { $Hardware -match [regex]::Escape($_.Groups[1].Value) -and [int]$_.Groups[2].Value -eq $Revision }
        if (-not $passt) { throw "The image is not for this radio ($Hardware, revision $Revision)" }
        $summen = @{}
        foreach ($m in [regex]::Matches((Get-Text $teile['upgrade.md5']), '([0-9a-fA-F]{32})\s+\*?(\S+)')) {
            $summen[$m.Groups[2].Value] = $m.Groups[1].Value
        }
        $kern = @($innen.Entries | Where-Object Name -match '^z?Image')
        if ($kern.Count -ne 1) { throw 'The image does not contain exactly one kernel' }
        foreach ($e in $kern[0], $teile['root.cramfs']) {
            $s = $e.Open()
            try { $ist = (Get-FileHash -InputStream $s -Algorithm MD5).Hash } finally { $s.Dispose() }
            if ($ist -ne $summen[$e.Name]) { throw "$($e.Name) in the image is damaged" }
        }
    } finally { $innen.Dispose() }
    $bin
}

# Downloads the ZIP if it is missing and returns its path
function Get-FirmwareZip {
    $ordner = Join-Path $PSScriptRoot 'toolchain\firmware'
    New-Item -ItemType Directory -Force $ordner | Out-Null
    $zip = Join-Path $ordner "$($fw.Name).zip"
    if (-not (Test-Path $zip)) {
        Write-Host 'Downloading the community firmware from SourceForge (16 MB, may take a few minutes) ...'
        curl.exe -fL --retry 5 -C - -o "$zip.teil" $fw.Url | Out-Host
        if ($LASTEXITCODE) { throw 'Download failed. Just start again, it continues where it stopped' }
        Move-Item -Force "$zip.teil" $zip
    }
    $zip
}

# Splits the checked image into kernel, root file system and version text
function Get-FirmwareTeile([string]$Ordner) {
    New-Item -ItemType Directory -Force $Ordner | Out-Null
    $bin = Get-Abbild (Get-FirmwareZip) 'Baby Board' 4
    $innen = [IO.Compression.ZipFile]::OpenRead($bin)
    try {
        $erg = @{}
        foreach ($t in @('Kern', '^z?Image'), @('Wurzel', '^root\.cramfs$'), @('Version', '^jive\.version$')) {
            $e = @($innen.Entries | Where-Object Name -match $t[1])
            if ($e.Count -ne 1) { throw "The image lacks $($t[0])" }
            $erg[$t[0]] = Join-Path $Ordner $t[0].ToLower()
            [IO.Compression.ZipFileExtensions]::ExtractToFile($e[0], $erg[$t[0]], $true)
        }
        $erg
    } finally { $innen.Dispose() }
}
