# 提出前に、Assets の素材とシェーダーのソースが Compiled に反映されているかを調べる。提出用フォルダには Compiled だけを入れる。
# 変換はゲームの起動時に行われるので、変換されていない、または変換後に変更されたものがあれば中断する。
param([Parameter(Mandatory)][string]$ProjectDirectory)
$ErrorActionPreference = 'Stop'

$project = (Resolve-Path -LiteralPath $ProjectDirectory).Path
$assets = Join-Path $project 'Assets'
$shaders = Join-Path $project 'Assets\Shader'
$compiled = Join-Path $project 'Compiled'
$shaderCache = Join-Path $compiled 'Shader\Optimized'

$imageExtensions = @('.png', '.jpg', '.jpeg', '.bmp', '.dds', '.cubetexture')
$otherImageExtensions = @('.tga', '.tif', '.tiff', '.hdr', '.exr')
$modelExtensions = @('.fbx', '.obj', '.gltf', '.glb')
# 中身をそのまま変換する素材。更新日時は原本に合わせていないので、変換済みがあるかだけを調べる
$rawExtensions = @('.mp3', '.wav')

$outdated = New-Object System.Collections.ArrayList

# 変換済みファイルの更新日時は、原本に合わせてある
function Test-UpToDate([string]$path, [datetime]$time) {
    return (Test-Path -LiteralPath $path -PathType Leaf) -and (Get-Item -LiteralPath $path -Force).LastWriteTimeUtc -eq $time
}

# ---- 素材(原本が無い環境では調べない) ----
$files = @()
if (Test-Path -LiteralPath $assets) { $files = @(Get-ChildItem -LiteralPath $assets -File -Recurse -Force) }

foreach ($file in $files) {
    $extension = $file.Extension.ToLowerInvariant()
    $relative = $file.FullName.Substring($assets.Length)
    $encoded = $compiled + $relative + '.dat'
    $isRaw = $rawExtensions -contains $extension -or
        $relative -like '\Fonts\*.ttf' -or $relative -like '\Fonts\*.otf' -or
        $relative -eq '\.EngineResource\Fonts\response.txt'
    if ($isRaw) {
        if (-not (Test-Path -LiteralPath $encoded -PathType Leaf)) { [void]$outdated.Add($file.Name) }
    } elseif ($imageExtensions -contains $extension) {
        if (-not (Test-UpToDate $encoded $file.LastWriteTimeUtc)) { [void]$outdated.Add($file.Name) }
    }
}

# モデルはフォルダ単位。.mtl や .bin もモデルの一部なので、画像以外の更新日時をまとめて調べる
$modelDirectories = @($files | Where-Object { $modelExtensions -contains $_.Extension.ToLowerInvariant() } |
    ForEach-Object { $_.DirectoryName } | Sort-Object -Unique)
foreach ($directory in $modelDirectories) {
    $members = @($files | Where-Object {
        $_.DirectoryName -eq $directory -and
        ($imageExtensions + $otherImageExtensions) -notcontains $_.Extension.ToLowerInvariant()
    })
    $newest = ($members | Measure-Object -Property LastWriteTimeUtc -Maximum).Maximum
    if (-not (Test-UpToDate ($compiled + $directory.Substring($assets.Length) + '.model.dat') $newest)) {
        [void]$outdated.Add((Split-Path $directory -Leaf))
    }
}

# ---- シェーダー ----
# BinaryManager の値を1つ読む。型ID(1バイト)、サイズ(4バイト)、値の順に並んでいる
function Read-BinaryValue([System.IO.BinaryReader]$reader) {
    [void]$reader.ReadByte()
    return , $reader.ReadBytes($reader.ReadInt32())
}

# キャッシュを作ったときから、依存ファイルが更新されていないか。ShaderCache::Load と同じ判定をする
$shaderCacheVersion = 2
function Test-ShaderCache([string]$binPath) {
    $reader = New-Object System.IO.BinaryReader([System.IO.File]::OpenRead($binPath))
    try {
        [void]$reader.ReadByte()
        if ([System.BitConverter]::ToUInt32((Read-BinaryValue $reader), 0) -ne $shaderCacheVersion) { return $false }
        [void](Read-BinaryValue $reader)
        $count = [System.BitConverter]::ToUInt32((Read-BinaryValue $reader), 0)
        for ($i = 0; $i -lt $count; $i++) {
            $source = Join-Path $project ([System.Text.Encoding]::UTF8.GetString((Read-BinaryValue $reader)))
            $saved = [System.BitConverter]::ToInt64((Read-BinaryValue $reader), 0)
            if (-not (Test-Path -LiteralPath $source -PathType Leaf)) { return $false }
            if ((Get-Item -LiteralPath $source).LastWriteTimeUtc.ToFileTimeUtc() -ne $saved) { return $false }
        }
        return $true
    } finally {
        $reader.Dispose()
    }
}

$notCompiled = New-Object System.Collections.ArrayList
foreach ($file in Get-ChildItem -LiteralPath $shaders -File -Recurse -Filter '*.hlsl') {
    if ($file.Name -notmatch '\.(VS|PS|CS|MS|AS)\.hlsl$') { continue }
    $relative = $file.FullName.Substring($shaders.Length + 1)
    $cache = Join-Path $shaderCache ($relative -replace '\.hlsl$', '')
    if (-not (Test-Path -LiteralPath "$cache.bin" -PathType Leaf)) {
        [void]$notCompiled.Add($relative)
    } elseif (-not (Test-ShaderCache "$cache.bin")) {
        [void]$outdated.Add($relative)
    }
}

if ($notCompiled.Count -gt 0) {
    # コンパイルエラーのシェーダーはキャッシュが作られない。使っていなければ問題ないので、中断はしない
    Write-Warning "コンパイル結果が無いシェーダーがあります。ゲームで使っている場合は動きません: $($notCompiled -join ', ')"
}
if ($outdated.Count -gt 0) {
    throw "Compiled に反映されていないものがあります。Release でゲームを一度起動してからやり直してください: $($outdated -join ', ')"
}

Write-Host 'Compiled は最新です。'
