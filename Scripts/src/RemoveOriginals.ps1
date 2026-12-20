# 提出用フォルダから素材の原本(音声・画像・モデル)を削除する。ゲームは変換済みの Compiled/**/*.dat を読む。
# 変換はゲームの起動時に行われるので、変換されていない、または変換後に変更された素材があれば中断する。
param([Parameter(Mandatory)][string]$SubmitDirectory)
$ErrorActionPreference = 'Stop'

$assets = (Resolve-Path -LiteralPath (Join-Path $SubmitDirectory 'Assets')).Path
$compiled = (Resolve-Path -LiteralPath (Join-Path $SubmitDirectory 'Compiled')).Path

$audioExtensions = @('.mp3', '.wav')
$imageExtensions = @('.png', '.jpg', '.jpeg', '.bmp', '.dds', '.cubetexture')
$otherImageExtensions = @('.tga', '.tif', '.tiff', '.hdr', '.exr')
$modelExtensions = @('.fbx', '.obj', '.gltf', '.glb')

$files = @(Get-ChildItem -LiteralPath $assets -File -Recurse -Force)
$originals = New-Object System.Collections.ArrayList
$outdated = New-Object System.Collections.ArrayList

# 変換済みファイルの更新日時は、原本に合わせてある
function Test-UpToDate([string]$path, [datetime]$time) {
    return (Test-Path -LiteralPath $path -PathType Leaf) -and (Get-Item -LiteralPath $path -Force).LastWriteTimeUtc -eq $time
}

foreach ($file in $files) {
    $extension = $file.Extension.ToLowerInvariant()
    $encoded = $compiled + $file.FullName.Substring($assets.Length) + '.dat'
    if ($audioExtensions -contains $extension) {
        [void]$originals.Add($file)
        if (-not (Test-Path -LiteralPath $encoded -PathType Leaf)) { [void]$outdated.Add($file.Name) }
    } elseif ($imageExtensions -contains $extension) {
        [void]$originals.Add($file)
        if (-not (Test-UpToDate $encoded $file.LastWriteTimeUtc)) { [void]$outdated.Add($file.Name) }
    } elseif ($otherImageExtensions -contains $extension) {
        [void]$originals.Add($file)
    }
}

# モデルはフォルダ単位。.mtl や .bin もモデルの一部なので、画像とライセンス以外をまとめて削除する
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
    foreach ($member in $members) {
        if (@('.mtl', '.bin') + $modelExtensions -contains $member.Extension.ToLowerInvariant()) { [void]$originals.Add($member) }
    }
}

if ($outdated.Count -gt 0) {
    throw "変換されていない素材があります。ゲームを一度起動してからやり直してください: $($outdated -join ', ')"
}

$originals | Remove-Item -Force

# 以前の形式で保存された、そのまま開ける画像も含めない
Get-ChildItem -LiteralPath $compiled -File -Recurse -Force -Filter '*.dds' | Remove-Item -Force

Write-Host "素材の原本を $($originals.Count) 件削除しました。"
