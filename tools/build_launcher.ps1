param([switch]$Testing, [switch]$StageOnly, [string]$StageDirectory)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$source = Join-Path $root 'launcher'
$cache = Join-Path $root 'out/launcher'
$framework = Join-Path $env:WINDIR 'Microsoft.NET/Framework64/v4.0.30319'
$compiler = Join-Path $framework 'csc.exe'
if (!(Test-Path -LiteralPath $compiler)) { throw 'Install the .NET Framework 4.8 Windows compiler.' }
$stage = $cache
if ($StageDirectory) {
    $stage = [IO.Path]::GetFullPath($StageDirectory)
    $StageOnly = $true
}
[void][IO.Directory]::CreateDirectory($stage)
$output = Join-Path $(if ($StageOnly) { $stage } else { $root }) 'Crackdown Launcher.exe'
$argsList = @('/nologo','/platform:x64','/optimize+','/warnaserror+',"/win32manifest:$source/app.manifest")
$icon = Join-Path $cache 'Agency-release.ico'
$png = Join-Path $cache 'Agency-release.png'
if ($StageDirectory -and (!(Test-Path -LiteralPath $icon) -or !(Test-Path -LiteralPath $png))) {
    $python = Join-Path $env:LOCALAPPDATA 'Programs/Python/Python312/python.exe'
    if (!(Test-Path -LiteralPath $python)) { $python = 'python.exe' }
    & $python -B "$root/tools/prepare_launcher_icon.py"
    if ($LASTEXITCODE) { throw 'Could not prepare the launcher icon.' }
}
if (Test-Path -LiteralPath $icon -PathType Leaf) {
    if ((Get-FileHash -LiteralPath $icon).Hash -ne '790E4036FA5BC611A695D11F9A719E6D2D69EE4DF56CB4528EC730052F809331') {
        throw 'Unexpected launcher icon.'
    }
    $argsList += "/win32icon:$icon"
    $argsList += '/define:LAUNCHER_ICON'
}
foreach ($assembly in 'System','System.Core','System.Xaml','WPF/PresentationFramework','WPF/PresentationCore','WPF/WindowsBase') {
    $argsList += "/reference:$framework/$assembly.dll"
}
$files = @("$source/Launcher.cs","$source/Runtime.cs","$source/Title.cs")
$shortcutArgs = $argsList
$argsList += "/reference:$framework/System.Drawing.dll"
$argsList += "/resource:$source/MainWindow.xaml,PacificCity.MainWindow"
if ($Testing) {
    $output = Join-Path $stage 'LauncherTests.exe'
    $argsList += @('/target:exe','/define:LAUNCHER_TESTING','/main:PacificCity.LauncherTests')
    $files += @("$root/tools/test_launcher_runtime.cs","$root/tools/test_launcher.cs")
} else { $argsList += '/target:winexe' }
# The Framework compiler treats a forward slash in a source path as a switch.
$files = @($files | ForEach-Object { [IO.Path]::GetFullPath($_) })
& $compiler @argsList "/out:$output" @files
if ($LASTEXITCODE) { throw "Launcher compilation failed with exit code $LASTEXITCODE." }
$output
if ($StageDirectory -and !$Testing) {
    $shortcut = Join-Path $stage 'Play Crackdown.exe'
    & $compiler @shortcutArgs '/target:winexe' "/out:$shortcut" "$source\Play.cs" "$source\Runtime.cs"
    if ($LASTEXITCODE) { throw "Play shortcut compilation failed with exit code $LASTEXITCODE." }
    $shortcut
}
