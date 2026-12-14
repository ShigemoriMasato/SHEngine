# コメント不足箇所スキャナ (CommentScan.py の PowerShell 版)
#
# DirectXGame 以下の自作ソース(externals / Assets を除く)を簡易パースし、
#   - クラスコメントがない class / struct
#   - 関数コメントがない関数宣言
# をMarkdownに出力する。--ranking を付けると「長いのにコメントが少ない関数」の一覧も出力する。
#
# 使い方(Scripts/CommentScan.bat から呼ぶ。どの作業ディレクトリからでも動く):
#     CommentScan.bat                 # 絞り込み済みの MissingClassComments.md / MissingFunctionComments.md をリポジトリルートに出力
#     CommentScan.bat --all           # 絞り込まず全件を出力
#     CommentScan.bat --ranking 50    # 上記に加え、処理コメント候補の上位50件を表示
#
# 絞り込み(既定):
#   - クラス: ヘッダーにあり、外から見えるもの(.cpp 内のローカル型・private な入れ子の型を除く)
#   - 関数  : アクセサ・演算子・ライフサイクル系(Initialize / Update / Draw など)を除き、
#             ヘッダーで public / protected に宣言されていて、override でないもの
#
# 判定ルール:
#   - 宣言の直前の行(連続するコメント行を遡る)か、宣言と同じ行にコメントがあれば「コメントあり」
#   - 「// ====- 判定 -====」のような区切り線コメントだけの場合は「コメントなし」扱い
#   - コンストラクタ / デストラクタ / = default / = delete は対象外
#   - .cpp は、ヘッダーに宣言のない関数(無名名前空間・static のヘルパーなど)のみ対象
#   - 本物のC++パーサーではないので、マクロや複雑なテンプレートでは誤判定がありうる

$ErrorActionPreference = 'Stop'

$Ordinal = [StringComparison]::Ordinal
$NL = [char]10

$KwSkip = @('return', 'using', 'typedef', 'static_assert', 'friend', 'if', 'for', 'while', 'switch', 'case', 'goto', 'delete', 'new', 'throw', 'co_return')
# 字句解析で個別に扱う文字(改行 / " ' ; { } :)。これ以外の文字はまとめてバッファに積む
$Specials = [char[]]@([char]10, [char]'/', [char]'"', [char]"'", [char]';', [char]'{', [char]'}', [char]':')
$AngleParen = [char[]]@([char]'<', [char]'>', [char]'(')

$RxDivider     = [regex]'^\s*//+\s*[=\-#*]{3,}'
$RxWs          = [regex]'\s+'
$RxRaw         = [regex]'\G"([^(]*)\('
$RxClassKw     = [regex]'^(template\s*<.*>\s*)?class\b'
$RxNamespace   = [regex]'\bnamespace\b'
$RxEnum        = [regex]'\benum\b'
$RxClassDecl   = [regex]'^(template\s*<.*>\s*)?(class|struct|union)\s+(?:alignas\([^)]*\)\s*)?(?:__declspec\([^)]*\)\s*)?(\w+)'
$RxAnonClass1  = [regex]'^(template\s*<.*>\s*)?(class|struct|union)\s*$'
$RxAnonClass2  = [regex]'^(class|struct|union)\s*:'
$RxFuncTail    = [regex]'(operator\s*\S+|~?[\w:]+)$'
$RxClassWord   = [regex]'\b(class|struct|union)\b'
$RxMacro       = [regex]'^[A-Z_0-9]+$'
$RxDefaulted   = [regex]'=\s*(delete|default)\s*$'
$RxAccessor    = [regex]'^(Get|Set|Is|Has|Can|Enable|Disable)[A-Z]?'
$RxOverride    = [regex]'\)\s*(const\s*)?(noexcept\s*)?(override|final)\b'
$RxLifecycle   = [regex]'^(Initialize|Finalize|Update|Draw|DrawImGui|Save|Load|Reset|Clear|Release|Create|Begin|End|Execute|Boot)$'


# 連続する空白を1つにまとめ、前後の空白を取る
function Get-Normalized([string]$s) {
    return $RxWs.Replace($s.Trim(), ' ')
}

# s の [a, b) に含まれる改行の数
function Get-NewlineCount([string]$s, [int]$a, [int]$b) {
    $c = 0
    $p = $s.IndexOf($NL, $a)
    while ($p -ge 0 -and $p -lt $b) {
        $c++
        $p = $s.IndexOf($NL, $p + 1)
    }
    return $c
}

function Split-Colons([string]$s) {
    return , $s.Split([string[]]@('::'), [StringSplitOptions]::None)
}

function Test-IsHeader([string]$f) {
    return $f.EndsWith('.h', $Ordinal) -or $f.EndsWith('.hpp', $Ordinal)
}


# 1ファイルを読み、行 / コメント行の集合 / 文の一覧を返す
#   文 = { Kind: 'decl'(; で終わる) / 'open'({ で終わる), Text, S: 開始行, E: 終了行, Sc: その時点のスコープ, Pub: 外から見えるか }
function Read-Source([string]$path) {
    $src = [IO.File]::ReadAllText($path, [Text.Encoding]::UTF8)
    $lines = $src.Split($NL)
    $commentLines = New-Object 'System.Collections.Generic.HashSet[int]'
    $stmts = New-Object 'System.Collections.Generic.List[object]'
    $scope = New-Object 'System.Collections.Generic.List[object]'   # { T: 'ns' / 'class' / 'enum' / 'func' / 'other', N: 名前 }
    $access = New-Object 'System.Collections.Generic.List[string]'  # scope と同じ深さで、その時点のアクセス指定子(class/struct 以外は 'public')
    $sb = New-Object System.Text.StringBuilder
    $bufStart = 0
    $i = 0; $n = $src.Length; $line = 1
    $atLineStart = $true

    while ($i -lt $n) {
        $code = [int]$src[$i]
        if ($code -eq 10) {
            $line++; $atLineStart = $true; [void]$sb.Append(' '); $i++; continue
        }
        if ($atLineStart -and ($code -eq 32 -or $code -eq 9)) {
            $i++; continue
        }
        if ($atLineStart -and $code -eq 35) {
            # プリプロセッサ: 行末まで(\ による継続行も含めて)読み飛ばす
            while ($i -lt $n -and [int]$src[$i] -ne 10) {
                if ([int]$src[$i] -eq 92 -and $i + 1 -lt $n -and [int]$src[$i + 1] -eq 10) {
                    $i += 2; $line++; continue
                }
                $i++
            }
            continue
        }
        $atLineStart = $false
        if ($code -eq 47 -and $i + 1 -lt $n) {
            $next = [int]$src[$i + 1]
            if ($next -eq 47) {
                # // コメント
                [void]$commentLines.Add($line)
                $j = $src.IndexOf($NL, $i)
                $i = if ($j -lt 0) { $n } else { $j }
                continue
            }
            if ($next -eq 42) {
                # /* */ コメント
                $j = $src.IndexOf('*/', $i + 2, $Ordinal)
                $j = if ($j -lt 0) { $n } else { $j + 2 }
                $cnt = Get-NewlineCount $src $i $j
                for ($k = $line; $k -le $line + $cnt; $k++) { [void]$commentLines.Add($k) }
                $line += $cnt
                $i = $j; continue
            }
        }
        if ($code -eq 34 -or $code -eq 39) {
            # 生文字列リテラル R"delim( ... )delim"
            if ($code -eq 34 -and $i -gt 0 -and [int]$src[$i - 1] -eq 82) {
                $m = $RxRaw.Match($src, $i)
                if ($m.Success) {
                    $delim = $m.Groups[1].Value
                    $end = $src.IndexOf(')' + $delim + '"', $i, $Ordinal)
                    $end = if ($end -lt 0) { $n } else { $end + $delim.Length + 2 }
                    $line += Get-NewlineCount $src $i $end
                    [void]$sb.Append('""'); $i = $end; continue
                }
            }
            # 通常の文字列 / 文字リテラルは中身を捨てて "" / '' として積む
            $j = $i + 1
            while ($j -lt $n -and [int]$src[$j] -ne $code) {
                if ([int]$src[$j] -eq 92) { $j++ }
                if ($j -lt $n -and [int]$src[$j] -eq 10) { break }
                $j++
            }
            [void]$sb.Append($src[$i]).Append($src[$i]); $i = $j + 1; continue
        }

        if ($code -eq 59 -or $code -eq 123 -or $code -eq 125 -or $code -eq 58 -or $code -eq 47) {
            if ($bufStart -eq 0) { $bufStart = $line }
        }
        else {
            # 特別扱いしない文字は、次の特別な文字の手前までまとめて積む(1文字ずつ回すと遅いため)
            $k = $src.IndexOfAny($Specials, $i)
            if ($k -lt 0) { $k = $n }
            $chunk = $src.Substring($i, $k - $i)
            if ($bufStart -eq 0 -and $chunk.Trim().Length -gt 0) { $bufStart = $line }
            [void]$sb.Append($chunk)
            $i = $k; continue
        }

        if ($code -eq 59 -or $code -eq 123 -or ($code -eq 125 -and $sb.ToString().Trim().Length -gt 0)) {
            # 文を確定する
            $text = $sb.ToString().Trim()
            $kind = if ($code -eq 123) { 'open' } else { 'decl' }
            $st = if ($code -eq 123) { Get-ScopeType $text $scope } else { $null }
            # 外側のどれか1つでも private なら外からは見えない(protected は派生クラス向けのAPIとして公開扱い)
            $stmts.Add([pscustomobject]@{ Kind = $kind; Text = $text; S = $(if ($bufStart -ne 0) { $bufStart } else { $line }); E = $line; Sc = $scope.ToArray(); Pub = -not $access.Contains('private') })
            [void]$sb.Clear(); $bufStart = 0
            if ($code -eq 123) {
                $scope.Add($st)
                $isClassKw = $RxClassKw.IsMatch((Get-Normalized $text))
                $access.Add($(if ($st.T -ceq 'class' -and $isClassKw) { 'private' } else { 'public' }))
            }
        }
        elseif ($code -eq 125) {
            [void]$sb.Clear(); $bufStart = 0
        }
        if ($code -eq 125) {
            if ($scope.Count -gt 0) {
                $scope.RemoveAt($scope.Count - 1)
                $access.RemoveAt($access.Count - 1)
            }
            $i++; continue
        }
        if ($code -eq 59 -or $code -eq 123) {
            $i++; continue
        }
        if ($code -eq 58 -and $sb.Length -gt 0) {
            $t = $sb.ToString().Trim()
            if ($t -ceq 'public' -or $t -ceq 'private' -or $t -ceq 'protected') {
                if ($access.Count -gt 0) { $access[$access.Count - 1] = $t }
                [void]$sb.Clear(); $bufStart = 0; $i++; continue
            }
        }
        # 演算子としての / や、アクセス指定子でない : はそのまま積む
        [void]$sb.Append($src[$i]); $i++
    }
    return [pscustomobject]@{ Lines = $lines; CommentLines = $commentLines; Stmts = $stmts }
}


# { の直前のテキストから、開くスコープの種類を判定する
function Get-ScopeType([string]$text, $scope) {
    $t = Get-Normalized $text
    $parent = if ($scope.Count -gt 0) { $scope[$scope.Count - 1].T } else { 'ns' }
    if ($parent -cne 'ns' -and $parent -cne 'class') {
        return [pscustomobject]@{ T = 'other'; N = '' }
    }
    if ($RxNamespace.IsMatch($t) -or $t.StartsWith('extern "', $Ordinal)) {
        return [pscustomobject]@{ T = 'ns'; N = '' }
    }
    if ($RxEnum.IsMatch($t)) {
        return [pscustomobject]@{ T = 'enum'; N = '' }
    }
    $m = $RxClassDecl.Match($t)
    if ($m.Success -and -not $t.Split(':')[0].Contains('(') -and -not $t.Contains('=')) {
        return [pscustomobject]@{ T = 'class'; N = $m.Groups[3].Value }
    }
    if ($t.Split('(')[0].Contains('=') -or $t.EndsWith('=', $Ordinal)) {
        return [pscustomobject]@{ T = 'other'; N = '' }
    }
    if ($t.Contains('(')) {
        return [pscustomobject]@{ T = 'func'; N = '' }
    }
    if ($RxAnonClass1.IsMatch($t) -or $RxAnonClass2.IsMatch($t)) {
        return [pscustomobject]@{ T = 'class'; N = '<anonymous>' }
    }
    return [pscustomobject]@{ T = 'other'; N = '' }
}


# 宣言テキストから関数名と、( より前の部分を取り出す
function Get-FuncName([string]$t) {
    $t = Get-Normalized $t
    $depth = 0
    $p = $t.IndexOfAny($AngleParen)
    while ($p -ge 0) {
        $ch = [int]$t[$p]
        if ($ch -eq 60) {
            $depth++
        }
        elseif ($ch -eq 62) {
            $depth = [Math]::Max(0, $depth - 1)
        }
        elseif ($depth -eq 0) {
            $head = $t.Substring(0, $p).TrimEnd()
            $m = $RxFuncTail.Match($head)
            if (-not $m.Success) {
                return [pscustomobject]@{ Name = $null; Head = $head }
            }
            return [pscustomobject]@{ Name = $m.Groups[1].Value; Head = $head }
        }
        $p = $t.IndexOfAny($AngleParen, $p + 1)
    }
    return [pscustomobject]@{ Name = $null; Head = $t }
}


function Test-HasDoc($lines, $commentLines, [int]$start, [int]$end) {
    for ($k = $start; $k -le $end; $k++) {
        if ($commentLines.Contains($k) -and -not $RxDivider.IsMatch($lines[$k - 1])) { return $true }
    }
    $k = $start - 1
    while ($k -ge 1 -and $lines[$k - 1].Trim().StartsWith('#', $Ordinal)) { $k-- }
    while ($k -ge 1 -and $commentLines.Contains($k)) {
        if (-not $RxDivider.IsMatch($lines[$k - 1])) { return $true }
        $k--
    }
    return $false
}


function Get-SourceFiles([string]$root) {
    $files = New-Object 'System.Collections.Generic.List[string]'
    $walk = {
        param([string]$dir, [string]$rel)
        foreach ($fp in [IO.Directory]::GetFiles($dir)) {
            $f = [IO.Path]::GetFileName($fp)
            if ($f.EndsWith('.h', $Ordinal) -or $f.EndsWith('.hpp', $Ordinal) -or $f.EndsWith('.cpp', $Ordinal)) {
                $files.Add($rel + '/' + $f)
            }
        }
        foreach ($dp in [IO.Directory]::GetDirectories($dir)) {
            $d = [IO.Path]::GetFileName($dp)
            if ($rel -ceq 'DirectXGame' -and ($d -ceq 'externals' -or $d -ceq 'Assets')) { continue }
            & $walk $dp ($rel + '/' + $d)
        }
    }
    $base = Join-Path $root 'DirectXGame'
    if (-not (Test-Path -LiteralPath $base -PathType Container)) {
        throw "DirectXGame フォルダが見つかりません: $base"
    }
    & $walk $base 'DirectXGame'
    $arr = $files.ToArray()
    [Array]::Sort($arr, [StringComparer]::Ordinal)
    return , $arr
}


function Invoke-Analyze([string]$root, [string[]]$files) {
    $headerFuncNames = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::Ordinal)
    $resultsClass = New-Object 'System.Collections.Generic.List[object]'
    $resultsFunc = New-Object 'System.Collections.Generic.List[object]'
    $funcBodies = New-Object 'System.Collections.Generic.List[object]'

    $parsed = @{}
    foreach ($f in $files) {
        $parsed[$f] = Read-Source (Join-Path $root $f)
    }

    foreach ($f in $files) {
        if (Test-IsHeader $f) {
            foreach ($st in $parsed[$f].Stmts) {
                if ($st.Text.Contains('(')) {
                    $nm = (Get-FuncName $st.Text).Name
                    if ($nm) { [void]$headerFuncNames.Add((Split-Colons $nm)[-1]) }
                }
            }
        }
    }

    foreach ($f in $files) {
        $p = $parsed[$f]
        $lines = $p.Lines; $cl = $p.CommentLines; $stmts = $p.Stmts
        $isH = Test-IsHeader $f
        for ($idx = 0; $idx -lt $stmts.Count; $idx++) {
            $stmt = $stmts[$idx]
            $kind = $stmt.Kind; $text = $stmt.Text; $s = $stmt.S; $e = $stmt.E; $sc = $stmt.Sc
            # 関数の中や enum の中は見ない
            $inside = $false
            foreach ($x in $sc) { if ($x.T -cne 'ns' -and $x.T -cne 'class') { $inside = $true; break } }
            if ($inside) { continue }
            $t = Get-Normalized $text
            if (-not $t) { continue }
            $clsStack = @($sc | Where-Object { $_.T -ceq 'class' } | ForEach-Object { $_.N })
            $enclosing = if ($clsStack.Count -gt 0) { $clsStack[-1] } else { $null }
            # class
            if ($kind -ceq 'open') {
                $st = Get-ScopeType $text $sc
                if ($st.T -ceq 'class') {
                    $kw = if (-not $t.StartsWith('template', $Ordinal)) { $t.Split(' ')[0] } else { $RxClassWord.Match($t).Groups[1].Value }
                    $resultsClass.Add([pscustomobject]@{
                        File = $f; Line = $s; Name = (($clsStack + @($st.N)) -join '::'); Kw = $kw
                        Doc = (Test-HasDoc $lines $cl $s $s); Header = $isH; Public = $stmt.Pub
                    })
                    continue
                }
            }
            $skip = $false
            foreach ($kwd in $KwSkip) { if ($t.StartsWith($kwd, $Ordinal)) { $skip = $true; break } }
            if ($skip -or -not $t.Contains('(')) { continue }
            if ($kind -ceq 'open' -and (Get-ScopeType $text $sc).T -cne 'func') { continue }
            $fn = Get-FuncName $t
            $nm = $fn.Name; $head = $fn.Head
            if (-not $nm) { continue }
            $parts = Split-Colons $nm
            $base = $parts[-1]
            if ($RxMacro.IsMatch($base)) { continue }  # マクロ
            # int a = f( のような初期化付きの変数
            if ($head.Contains('=') -and -not $nm.StartsWith('operator', $Ordinal)) { continue }
            if (-not $head.Replace($nm, '').Trim() -and $null -eq $enclosing -and -not $nm.Contains('::')) {
                # 名前空間スコープで戻り値の型がない -> たぶんマクロ呼び出し
                continue
            }
            $isCtor = $base.StartsWith('~', $Ordinal) -or ($enclosing -and $base -ceq $enclosing) -or ($nm.Contains('::') -and $parts[-2] -ceq $base)
            $defaulted = $RxDefaulted.IsMatch($t)
            $isDef = $kind -ceq 'open'
            # 関数本体の範囲: 同じ深さの次の文の手前の行まで
            if ($isDef) {
                $endLine = $lines.Count
                for ($j = $idx + 1; $j -lt $stmts.Count; $j++) {
                    if ($stmts[$j].Sc.Count -le $sc.Count) { $endLine = $stmts[$j].S - 1; break }
                }
                $funcBodies.Add([pscustomobject]@{
                    File = $f; Line = $s; End = $endLine
                    Name = $(if ($null -eq $enclosing) { $nm } else { $enclosing + '::' + $nm })
                    Code = 0; Cmt = 0; MaxInd = 0; Score = 0.0; Idx = $funcBodies.Count
                })
            }
            if ($isCtor -or $defaulted) { continue }
            if (-not $isH) {
                if ($nm.Contains('::')) { continue }  # メンバ関数の定義。コメントはヘッダー側にある
                if ($headerFuncNames.Contains($base) -or $base -ceq 'main') { continue }
            }
            $qual = if ($null -eq $enclosing -or $nm.Contains('::')) { $nm } else { $enclosing + '::' + $nm }
            $accessor = $RxAccessor.IsMatch($base) -and (($isDef -and ($e - $s) -le 2) -or -not $isDef)
            $resultsFunc.Add([pscustomobject]@{
                File = $f; Line = $s; Name = $qual; Accessor = $accessor
                Doc = (Test-HasDoc $lines $cl $s $e); Header = $isH; Public = $stmt.Pub
                Override = $RxOverride.IsMatch($t)
            })
        }
    }

    # 関数本体の行数・コメント数・最大インデント
    foreach ($b in $funcBodies) {
        $p = $parsed[$b.File]
        $lines = $p.Lines; $cl = $p.CommentLines
        $code = 0; $cmt = 0; $maxInd = 0
        for ($k = $b.Line; $k -le $b.End; $k++) {
            $ln = $lines[$k - 1]
            $trimmed = $ln.Trim()
            if (-not $trimmed) { continue }
            if ($cl.Contains($k) -and ($trimmed.StartsWith('//', $Ordinal) -or $trimmed.StartsWith('/*', $Ordinal) -or $trimmed.StartsWith('*', $Ordinal))) {
                $cmt++
            }
            else {
                $code++
                if ($cl.Contains($k)) { $cmt++ }
                $ind = $ln.Length - $ln.TrimStart([char]9).Length
                if ($ind -gt $maxInd) { $maxInd = $ind }
            }
        }
        $b.Code = $code; $b.Cmt = $cmt; $b.MaxInd = $maxInd
    }

    return [pscustomobject]@{ Files = $files; Classes = $resultsClass; Funcs = $resultsFunc; Bodies = $funcBodies }
}


# ---------------------------------------------------------------------------------
# Markdown出力
# ---------------------------------------------------------------------------------

function Get-FuncRank($fn) {
    $base = (Split-Colons $fn.Name)[-1]
    if ($fn.Accessor -or $base.StartsWith('operator', $Ordinal)) { return 2 }
    if ($RxLifecycle.IsMatch($base)) { return 1 }
    return 0
}

function Get-Link([string]$f, $line) {
    return '[{0}:{1}]({2}#L{1})' -f $f.Split([char[]]'/', 2)[1], $line, $f
}

function Get-Area([string]$f) {
    $parts = $f.Split('/')
    if ($parts.Count -gt 3) { return $parts[1] + '/' + $parts[2] }
    return $parts[1]
}

# 挿入順を保ったまま key ごとにまとめる
function Group-Ordered($items, [scriptblock]$keyOf) {
    $out = New-Object System.Collections.Specialized.OrderedDictionary ([StringComparer]::Ordinal)
    foreach ($it in $items) {
        $key = & $keyOf $it
        if (-not $out.Contains($key)) { $out.Add($key, (New-Object 'System.Collections.Generic.List[object]')) }
        $out[$key].Add($it)
    }
    return , $out
}

function Get-SortedKeys($dict) {
    $keys = [string[]]@($dict.Keys)
    [Array]::Sort($keys, [StringComparer]::Ordinal)
    return , $keys
}

# 絞り込み(既定)で残す条件
function Test-TargetClass($c) {
    # .cpp 内のローカル型と、private な入れ子の型は外から使われないので除く
    return $c.Header -and $c.Public
}

function Test-TargetFunc($f) {
    # 優先度「高」のうち、ヘッダーで公開されていて、override でないもの
    # (override は基底クラスのコメントで足りる)
    return (Get-FuncRank $f) -eq 0 -and $f.Header -and $f.Public -and -not $f.Override
}

function Write-Utf8([string]$path, $lines) {
    [IO.File]::WriteAllText($path, ($lines -join "`n"), (New-Object System.Text.UTF8Encoding($false)))
}

function Write-ClassMd([string]$path, $classes, [bool]$filtered) {
    $miss = @($classes | Where-Object { -not $_.Doc })
    $target = @(if ($filtered) { $miss | Where-Object { Test-TargetClass $_ } } else { $miss })
    $L = New-Object 'System.Collections.Generic.List[string]'
    $L.Add('# クラスコメントがない場所'); $L.Add('')
    $L.Add(('`Scripts/CommentScan.bat` で自動抽出。対象 class/struct {0} 件中 **{1} 件** にコメントなし。' -f $classes.Count, $miss.Count)); $L.Add('')
    if ($filtered) {
        $inHeader = @($miss | Where-Object { $_.Header })
        $L.Add('| 絞り込み | 件数 |'); $L.Add('|---|---|')
        $L.Add(('| コメントなし | {0} |' -f $miss.Count))
        $L.Add(('| ↳ ヘッダーにあるもの(.cpp 内のローカル型を除く) | {0} |' -f $inHeader.Count))
        $L.Add(('| ↳ 外から見えるもの(private な入れ子の型を除く) | **{0}** |' -f $target.Count)); $L.Add('')
        $L.Add('- データをまとめるだけの小さな struct は、メンバ名で意味が通じるなら後回しでよい')
        $L.Add('- 除外したものも含めた全件は `Scripts/CommentScan.bat --all` で出力できる'); $L.Add('')
    }
    else {
        $L.Add('- ネストした型(`Outer::Inner`)や .cpp 内のローカル struct も含む'); $L.Add('')
    }
    $byArea = Group-Ordered $target { param($c) Get-Area $c.File }
    foreach ($area in (Get-SortedKeys $byArea)) {
        $L.Add(('## {0} ({1})' -f $area, $byArea[$area].Count)); $L.Add(''); $L.Add('| 型 | 種類 | 場所 |'); $L.Add('|---|---|---|')
        foreach ($c in $byArea[$area]) {
            $L.Add(('| `{0}` | {1} | {2} |' -f $c.Name, $c.Kw, (Get-Link $c.File $c.Line)))
        }
        $L.Add('')
    }
    Write-Utf8 $path $L
}

function Add-FuncList($L, $items) {
    $byFile = Group-Ordered $items { param($x) $x.File }
    foreach ($f in $byFile.Keys) {
        $L.Add(('### {0}' -f $f.Split([char[]]'/', 2)[1]))
        $L.Add('')
        foreach ($it in $byFile[$f]) {
            $L.Add(('- `{0}` — [L{1}]({2}#L{1})' -f $it.Name, $it.Line, $f))
        }
        $L.Add('')
    }
}

function Write-FuncMd([string]$path, $funcs, [bool]$filtered) {
    $miss = @($funcs | Where-Object { -not $_.Doc })
    $L = New-Object 'System.Collections.Generic.List[string]'
    $L.Add('# 関数コメントがない場所'); $L.Add('')
    $L.Add(('`Scripts/CommentScan.bat` で自動抽出。対象関数 {0} 件中 **{1} 件** にコメントなし。' -f $funcs.Count, $miss.Count)); $L.Add('')
    $L.Add('- コンストラクタ / デストラクタ / `= default` / `= delete` は対象外'); $L.Add('')
    if ($filtered) {
        $high = @($miss | Where-Object { (Get-FuncRank $_) -eq 0 })
        $inHeader = @($high | Where-Object { $_.Header })
        $public = @($inHeader | Where-Object { $_.Public })
        $target = @($public | Where-Object { -not $_.Override })
        $L.Add('| 絞り込み | 件数 |'); $L.Add('|---|---|')
        $L.Add(('| コメントなし | {0} |' -f $miss.Count))
        $L.Add(('| ↳ アクセサ・演算子・ライフサイクル系(Get / Set / operator / Initialize / Update / Draw など)を除く | {0} |' -f $high.Count))
        $L.Add(('| ↳ ヘッダーで宣言されているもの(.cpp 内のヘルパーを除く) | {0} |' -f $inHeader.Count))
        $L.Add(('| ↳ public / protected のもの(private を除く) | {0} |' -f $public.Count))
        $L.Add(('| ↳ override でないもの(基底クラスのコメントで足りる) | **{0}** |' -f $target.Count)); $L.Add('')
        $L.Add('- 除外したものも含めた全件は `Scripts/CommentScan.bat --all` で出力できる'); $L.Add('')
        $byArea = Group-Ordered $target { param($x) Get-Area $x.File }
        $areas = Get-SortedKeys $byArea
        $L.Add('| 場所 | 件数 |'); $L.Add('|---|---|')
        foreach ($area in $areas) { $L.Add(('| {0} | {1} |' -f $area, $byArea[$area].Count)) }
        $L.Add('')
        foreach ($area in $areas) {
            $L.Add(('## {0} ({1})' -f $area, $byArea[$area].Count)); $L.Add('')
            Add-FuncList $L $byArea[$area]
        }
    }
    else {
        $ranks = @(
            , @($miss | Where-Object { (Get-FuncRank $_) -eq 0 })
            , @($miss | Where-Object { (Get-FuncRank $_) -eq 1 })
            , @($miss | Where-Object { (Get-FuncRank $_) -eq 2 })
        )
        $titles = @('優先度 高: 名前だけでは役割・前提が分かりにくいもの',
                    '優先度 中: ライフサイクル系 (Initialize / Update / Draw / Save / Load など)',
                    '優先度 低: アクセサ・演算子 (Get / Set / Is / operator など)')
        $notes = @('', '呼ぶ順番や「毎フレーム呼ぶ」「ImGui内で呼ぶ」などの前提があるものだけ書けば十分。',
                   '基本は不要。単位・座標系・所有権など、型から読み取れない情報があるものだけ書く。')
        $L.Add('| 優先度 | 件数 |'); $L.Add('|---|---|')
        $names = @('高', '中', '低')
        for ($r = 0; $r -lt 3; $r++) { $L.Add(('| {0} | {1} |' -f $names[$r], $ranks[$r].Count)) }
        $L.Add('')
        for ($r = 0; $r -lt 3; $r++) {
            $L.Add(('## {0}' -f $titles[$r])); $L.Add('')
            if ($notes[$r]) { $L.Add($notes[$r]); $L.Add('') }
            Add-FuncList $L $ranks[$r]
        }
    }
    Write-Utf8 $path $L
}

function Show-Ranking($bodies, [int]$top) {
    $b = @($bodies | Where-Object { $_.Code -ge 30 })
    foreach ($x in $b) {
        $x.Score = $x.Code * [Math]::Pow(1.0 / (1 + $x.Cmt), 0.5) + 5 * $x.MaxInd
    }
    # 同点のときは元の並び順を保つ
    $b = @($b | Sort-Object @{ Expression = 'Score'; Descending = $true }, @{ Expression = 'Idx'; Descending = $false })
    Write-Output 'code cmt nest  location  function'
    foreach ($x in ($b | Select-Object -First $top)) {
        Write-Output ('{0,4} {1,3} {2,4}  {3}:{4}-{5}  {6}' -f $x.Code, $x.Cmt, $x.MaxInd, $x.File, $x.Line, $x.End, $x.Name)
    }
}


# ---------------------------------------------------------------------------------
# メイン
# ---------------------------------------------------------------------------------

# このスクリプトは Scripts/src にあるので、2つ上がリポジトリのルート
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$filtered = -not ($args -contains '--all')
$files = Get-SourceFiles $root
$result = Invoke-Analyze $root $files
Write-ClassMd (Join-Path $root 'MissingClassComments.md') $result.Classes $filtered
Write-FuncMd (Join-Path $root 'MissingFunctionComments.md') $result.Funcs $filtered
$mc = @($result.Classes | Where-Object { -not $_.Doc })
$mf = @($result.Funcs | Where-Object { -not $_.Doc })
Write-Output ('{0} files' -f $files.Count)
Write-Output ('class: {0} -> {1} (filtered)' -f $mc.Count, @($mc | Where-Object { Test-TargetClass $_ }).Count)
Write-Output ('func : {0} -> {1} (filtered)' -f $mf.Count, @($mf | Where-Object { Test-TargetFunc $_ }).Count)
$ri = [Array]::IndexOf([object[]]$args, '--ranking')
if ($ri -ge 0) {
    $top = 50
    if ($ri + 1 -lt $args.Count -and $args[$ri + 1] -match '^\d+$') { $top = [int]$args[$ri + 1] }
    Show-Ranking $result.Bodies $top
}
