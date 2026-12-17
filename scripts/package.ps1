[CmdletBinding()]
param(
    [string]$QtDir = 'E:\Qt\5.15.2\msvc2019_64',
    [string]$BuildDir = (Join-Path $PSScriptRoot '..\build'),
    [ValidateSet('Release', 'Debug')]
    [string]$Config = 'Release',
    [string]$Version = '1.0.0',
    # 可显式指定 VC++ 运行库目录（...\x64\Microsoft.VC143.CRT）。
    # 留空时从最新安装的 Visual Studio 的 VC\Redist\MSVC 中自动查找 x64 CRT。
    [string]$CrtDir = '',
    [switch]$SkipZip
)

$ErrorActionPreference = 'Stop'

$projectDir = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$buildDirResolved = Resolve-Path -LiteralPath $BuildDir -ErrorAction SilentlyContinue
if (-not $buildDirResolved) {
    throw "构建目录不存在：$BuildDir。请先按 README 运行 CMake 配置和构建。"
}
$buildDirResolved = $buildDirResolved.Path

$builtExe = Join-Path $buildDirResolved "bin\$Config\QResTray.exe"
if (-not (Test-Path -LiteralPath $builtExe)) {
    throw "未找到 $builtExe。请先构建 $Config 配置。"
}
if (-not (Test-Path -LiteralPath $QtDir)) {
    throw "Qt 目录不存在：$QtDir"
}
$QtDir = (Resolve-Path -LiteralPath $QtDir).Path
$windeployqt = Join-Path $QtDir 'bin\windeployqt.exe'
if (-not (Test-Path -LiteralPath $windeployqt)) {
    throw "未找到 windeployqt.exe：$windeployqt"
}

# 查找 Visual Studio，用于定位可随程序目录一起分发的 VC++ 运行库 DLL。
# 不能只依赖目标机器预装 VC++ Redistributable，否则绿色包在干净机器上会缺少 DLL。
$vsWhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vsPath = ''
if (Test-Path -LiteralPath $vsWhere) {
    $vsPath = (& $vsWhere -latest -products * -property installationPath 2>$null | Select-Object -First 1)
    if ($vsPath) { $vsPath = $vsPath.Trim() }
}

if ([string]::IsNullOrWhiteSpace($CrtDir)) {
    $redistRoots = @()
    if ($vsPath) { $redistRoots += (Join-Path $vsPath 'VC\Redist\MSVC') }
    if ($env:VCToolsRedistDir) { $redistRoots += $env:VCToolsRedistDir }

    foreach ($root in ($redistRoots | Select-Object -Unique)) {
        if (-not (Test-Path -LiteralPath $root)) { continue }
        $crtCandidate = Get-ChildItem -LiteralPath $root -Recurse -Filter 'vcruntime140.dll' -File -ErrorAction SilentlyContinue |
            Where-Object {
                $_.Directory.Name -match '^Microsoft\.VC\d+\.CRT$' -and
                $_.Directory.Parent.Name -eq 'x64' -and
                $_.FullName -notmatch '\\onecore\\|\\debug_nonredist\\'
            } |
            Sort-Object LastWriteTime -Descending |
            Select-Object -First 1
        if ($crtCandidate) {
            $CrtDir = $crtCandidate.DirectoryName
            break
        }
    }
}
if (-not $CrtDir -or -not (Test-Path -LiteralPath $CrtDir)) {
    throw "找不到 x64 VC++ 运行库目录。请安装 MSVC 的「C++ 生成工具/可再发行组件」，或通过 -CrtDir 指定 Microsoft.VC*.CRT 目录。"
}
$CrtDir = (Resolve-Path -LiteralPath $CrtDir).Path

$distDir = Join-Path $projectDir 'dist'
$stageDir = Join-Path $distDir 'QResTray'
New-Item -ItemType Directory -Path $distDir -Force | Out-Null

# 只允许清理由本脚本管理的 dist\QResTray，避免变量误指其他目录时误删文件。
if (Test-Path -LiteralPath $stageDir) {
    $stageResolved = (Resolve-Path -LiteralPath $stageDir).Path
    if (-not $stageResolved.StartsWith($distDir + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase) -or
        (Split-Path -Leaf $stageResolved) -ne 'QResTray') {
        throw "拒绝清理非预期目录：$stageResolved"
    }
    Remove-Item -LiteralPath $stageResolved -Recurse -Force
}
New-Item -ItemType Directory -Path $stageDir -Force | Out-Null

$stageExe = Join-Path $stageDir 'QResTray.exe'
Copy-Item -LiteralPath $builtExe -Destination $stageExe

# windeployqt 负责复制 Qt DLL、平台插件、样式插件、图片格式插件。
# - 不复制 Qt 的 d3dcompiler / 软件 OpenGL（Widgets 程序不需要，可明显减小体积）；
# - 不依赖它复制翻译和 VC++ 运行库，下面显式放入，保证绿色目录自包含；
# - windeployqt 在未加载 VS 开发环境时会打印 VCINSTALLDIR 警告，不影响退出码。
Write-Host 'Deploying Qt runtime with windeployqt...'
$oldErrorActionPreference = $ErrorActionPreference
$ErrorActionPreference = 'Continue'
$deployOutput = & $windeployqt $stageExe --release --no-translations --no-system-d3d-compiler --no-opengl-sw --no-compiler-runtime 2>&1
$deployExitCode = $LASTEXITCODE
$ErrorActionPreference = $oldErrorActionPreference
if ($deployExitCode -ne 0) {
    $deployOutput | ForEach-Object { Write-Host $_ }
    throw "windeployqt 失败，退出码 $deployExitCode"
}

# Qt 自带控件的中文翻译（输入框右键菜单、标准按钮等）。
$qtTranslations = Join-Path $QtDir 'translations\qt_zh_CN.qm'
if (Test-Path -LiteralPath $qtTranslations) {
    New-Item -ItemType Directory -Path (Join-Path $stageDir 'translations') -Force | Out-Null
    Copy-Item -LiteralPath $qtTranslations -Destination (Join-Path $stageDir 'translations\qt_zh_CN.qm')
} else {
    Write-Warning "未找到 $qtTranslations；Qt 自带文字将回退为英文，程序自定义界面仍是中文。"
}

# 应用本地 VC++ 运行库（x64），使没有预装 VC++ Redistributable 的机器也可直接运行。
$crtFiles = Get-ChildItem -LiteralPath $CrtDir -Filter '*.dll' -File
if (-not $crtFiles) { throw "VC++ 运行库目录中没有 DLL：$CrtDir" }
foreach ($file in $crtFiles) {
    Copy-Item -LiteralPath $file.FullName -Destination (Join-Path $stageDir $file.Name) -Force
}

# 随包附带双语说明文档与第三方许可，不附带 qres-presets.json（首次启动时由用户桌面自动采集恢复点）。
foreach ($doc in @('README.md', 'README.en.md', 'LICENSE', 'LICENSE-QRES.txt', 'THIRD_PARTY_NOTICES.md')) {
    $docPath = Join-Path $projectDir $doc
    if (Test-Path -LiteralPath $docPath) {
        Copy-Item -LiteralPath $docPath -Destination (Join-Path $stageDir $doc)
    }
}
$licenseSource = Join-Path $projectDir 'licenses'
if (Test-Path -LiteralPath $licenseSource) {
    Copy-Item -LiteralPath $licenseSource -Destination (Join-Path $stageDir 'licenses') -Recurse -Force
}
$docsSource = Join-Path $projectDir 'docs'
if (Test-Path -LiteralPath $docsSource) {
    Copy-Item -LiteralPath $docsSource -Destination (Join-Path $stageDir 'docs') -Recurse -Force
}
$unexpectedConfig = Join-Path $stageDir 'qres-presets.json'
if (Test-Path -LiteralPath $unexpectedConfig) { Remove-Item -LiteralPath $unexpectedConfig -Force }

# 打包后自检：关键文件必须存在，防止发布一个启动才发现缺 DLL 的包。
$requiredFiles = @(
    'QResTray.exe',
    'Qt5Core.dll',
    'Qt5Gui.dll',
    'Qt5Widgets.dll',
    'platforms\qwindows.dll',
    'styles\qwindowsvistastyle.dll',
    'imageformats\qico.dll',
    'msvcp140.dll',
    'vcruntime140.dll',
    'translations\qt_zh_CN.qm'
)
foreach ($relative in $requiredFiles) {
    if (-not (Test-Path -LiteralPath (Join-Path $stageDir $relative))) {
        throw "绿色包自检失败，缺少必要文件：$relative"
    }
}

$zipPath = Join-Path $distDir "QResTray-$Version-win64-portable.zip"
if (-not $SkipZip) {
    if (Test-Path -LiteralPath $zipPath) { Remove-Item -LiteralPath $zipPath -Force }
    Compress-Archive -Path $stageDir -DestinationPath $zipPath -CompressionLevel Optimal
    if (-not (Test-Path -LiteralPath $zipPath)) { throw "压缩包创建失败：$zipPath" }
}

$stageBytes = (Get-ChildItem -LiteralPath $stageDir -Recurse -File | Measure-Object -Property Length -Sum).Sum
Write-Host ''
Write-Host "绿色目录：$stageDir"
Write-Host ("目录大小：{0:N1} MB" -f ($stageBytes / 1MB))
if (-not $SkipZip) {
    $zipBytes = (Get-Item -LiteralPath $zipPath).Length
    Write-Host ("压缩包：  $zipPath（{0:N1} MB）" -f ($zipBytes / 1MB))
}
Write-Host "Qt：      $QtDir"
Write-Host "VC++ CRT：$CrtDir"
Write-Host ''
Write-Host '顶层文件：'
Get-ChildItem -LiteralPath $stageDir | Sort-Object Name | ForEach-Object {
    if ($_.PSIsContainer) { "  {0}/" -f $_.Name } else { "  {0}" -f $_.Name }
}
