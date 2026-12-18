# 提出物に入れる Compiled が最新かを確認する。何も変更しない。
# 変換とコンパイルはゲームの起動時に行われるので、原本やシェーダーのほうが新しければ中断する。
$ErrorActionPreference = 'Stop'

$project = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..\DirectXGame')).Path
$assets = Join-Path $project 'Assets'
$compiled = Join-Path $project 'Compiled'

# 中身をそのまま変換する素材
$rawExtensions = @('.mp3', '.wav', '.ttf', '.otf', '.ttc')
$imageExtensions = @('.png', '.jpg', '.jpeg', '.bmp', '.dds', '.cubetexture')
$otherImageExtensions = @('.tga', '.tif', '.tiff', '.hdr', '.exr')
$modelExtensions = @('.fbx', '.obj', '.gltf', '.glb')

# 変換済みファイルの更新日時は、原本に合わせてある
function Test-UpToDate([string]$path, [datetime]$time) {
    return (Test-Path -LiteralPath $path -PathType Leaf) -and (Get-Item -LiteralPath $path -Force).LastWriteTimeUtc -eq $time
}

# キャッシュの .bin に記録された、ソースと #include したファイルの更新日時が今と同じか(形式は ShaderCache.cpp)
function Test-Cache([string]$basePath) {
    $binPath = $basePath + '.bin'
    $csoPath = $basePath + '.cso'
    if (-not (Test-Path -LiteralPath $binPath -PathType Leaf) -or -not (Test-Path -LiteralPath $csoPath -PathType Leaf)) { return $false }

    $reader = New-Object System.IO.BinaryReader([System.IO.File]::OpenRead($binPath))
    try {
        # 値はすべて「型(1バイト)、サイズ(4バイト)、中身」の順に並ぶ
        $read = { [void]$reader.ReadByte(); , $reader.ReadBytes($reader.ReadInt32()) }
        [void]$reader.ReadByte()                                  # ファイル形式のバージョン
        $version = [BitConverter]::ToUInt32((& $read), 0)
        if ($version -ne 1) { throw "シェーダーのキャッシュの形式が変わっています。RemoveShaderSource.ps1 も直してください。" }
        [void](& $read)                                           # シェーダーの種類
        if ((Get-Item -LiteralPath $csoPath).Length -ne [BitConverter]::ToUInt64((& $read), 0)) { return $false }
        $count = [BitConverter]::ToUInt32((& $read), 0)
        for ($i = 0; $i -lt $count; $i++) {
            $path = Join-Path $project ([System.Text.Encoding]::Default.GetString((& $read)))
            $time = [BitConverter]::ToInt64((& $read), 0)
            if (-not (Test-Path -LiteralPath $path -PathType Leaf) -or
                (Get-Item -LiteralPath $path).LastWriteTimeUtc.ToFileTimeUtc() -ne $time) { return $false }
        }
        return $true
    } finally {
        $reader.Dispose()
    }
}

$files = @(Get-ChildItem -LiteralPath $assets -File -Recurse -Force)
$outdated = New-Object System.Collections.ArrayList

foreach ($file in $files) {
    $extension = $file.Extension.ToLowerInvariant()
    $encoded = $compiled + $file.FullName.Substring($assets.Length) + '.dat'
    if ($rawExtensions -contains $extension) {
        if (-not (Test-Path -LiteralPath $encoded -PathType Leaf)) { [void]$outdated.Add($file.Name) }
    } elseif ($imageExtensions -contains $extension) {
        if (-not (Test-UpToDate $encoded $file.LastWriteTimeUtc)) { [void]$outdated.Add($file.Name) }
    } elseif ($extension -eq '.hlsl') {
        $name = $file.FullName.Substring($assets.Length + '\Shader\'.Length)
        if (-not (Test-Cache (Join-Path $compiled ('Shader\Optimized\' + ($name -replace '\.hlsl$', ''))))) {
            [void]$outdated.Add($name.Replace('\', '/'))
        }
    }
}

# モデルはフォルダ単位で変換される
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

if ($outdated.Count -gt 0) {
    throw "Compiled が最新ではありません。Release で一度起動してからやり直してください。シェーダーの場合は、コンパイルエラーになっていないかログも確認してください: $($outdated -join ', ')"
}

Write-Host 'Compiled は最新です。'
