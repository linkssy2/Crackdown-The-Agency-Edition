@echo off
setlocal EnableExtensions DisableDelayedExpansion
set "status=1"
set "target=Crackdown Windows"
set "package=Crackdown-The-Agency-Edition-0.1.10-Windows.zip"
set "url=https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.10/%package%"
set "sha=966fdc20807974800ab6447d7b7df7b24126975d3a31bde3d79ee90d32fce678"
set "bin=%SystemRoot%\System32"
pushd "%~dp0" || exit /b 1
if exist "%target%" (
    echo Keeping the existing "%target%". Run this installer in a fresh folder.
    goto finish
)

rem Use a new directory on this volume. REN refuses to replace an existing folder.
set "work=.agency-install.%RANDOM%-%RANDOM%-%RANDOM%"
mkdir "%work%" || goto finish
if exist "%package%" (
    copy /b "%package%" "%work%\package.zip" >nul || goto failed
) else (
    echo Downloading Crackdown: The Agency Edition 0.1.10 for Windows...
    "%bin%\curl.exe" -q --fail --location --proto "=https" --proto-redir "=https" --output "%work%\package.zip" "%url%" || (
        "%bin%\curl.exe" -q --fail --location --proto "=https" --proto-redir "=https" --output "%work%\package.zip" "https://gitlab.com/linkssy4/crackdown-the-agency-edition/-/raw/release-assets/v0.1.10/%package%?inline=false" || goto failed
    )
)
"%bin%\certutil.exe" -hashfile "%work%\package.zip" SHA256 >"%work%\checksum.txt" || goto failed
"%bin%\findstr.exe" /I /X /L "%sha%" "%work%\checksum.txt" >nul || (
    echo The SHA-256 checksum for "%package%" does not match. Check the download.
    goto failed
)
echo Extracting verified package...
"%bin%\tar.exe" -xf "%work%\package.zip" --strip-components 1 -C "%work%" || goto failed
if not exist "%work%\Crackdown Launcher.exe" goto failed
if not exist "%work%\assets\SETUP.txt" goto failed
del "%work%\package.zip" "%work%\checksum.txt" || goto failed
ren "%work%" "%target%" || goto failed
echo Installed in "%CD%\%target%".
echo Put your Xbox 360 ISO or extracted disc and Title Update 6 in "%target%\assets".
echo Open "%target%\Crackdown Launcher.exe" and choose Install, then Prepare files.
set "status=0"
goto finish

:failed
if exist "%work%\package.zip" del "%work%\package.zip"
if exist "%work%\checksum.txt" del "%work%\checksum.txt"
rd "%work%" 2>nul
if exist "%work%" echo Partial extraction kept in "%work%".

:finish
popd
if not "%status%"=="0" echo For manual setup, see docs\INSTALL.md or https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/latest
if not defined CI pause
exit /b %status%
