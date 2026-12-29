# PowerShell 7 in an x64 VS 2022 developer shell. Test-only Python packages live under build.
$ErrorActionPreference = "Stop"
$src = (Resolve-Path "$PSScriptRoot/..").Path
if (!$env:QTDIR) {
    $env:QTDIR = "C:\Qt\Qt5.13.0\5.13.0\msvc2017_64"
}
$oldPath = $env:Path
$oldPythonPath = $env:PYTHONPATH
$oldPlatform = $env:QT_QPA_PLATFORM
$env:Path = "$env:QTDIR\bin;$oldPath"
$env:PYTHONPATH = "$src/build/testpython"
$env:QT_QPA_PLATFORM = "offscreen"
New-Item -ItemType Directory -Force -Path "$src/build/tests" | Out-Null
Push-Location "$src/build/tests"
try {
    if (!(Test-Path "$env:PYTHONPATH/asyncssh")) {
        python -m pip install --target "$env:PYTHONPATH" --only-binary=:all: asyncssh==2.25.0
        if ($LASTEXITCODE) { throw "Installing the loopback server failed" }
    }
    qmake.exe "$PSScriptRoot/integration.pro" CONFIG+=release
    if ($LASTEXITCODE) { throw "qmake failed" }
    nmake.exe /nologo
    if ($LASTEXITCODE) { throw "Compiling the integration tests failed" }
    Set-Location $PSScriptRoot
    & "$src/build/tests/bin/zeroXtermTests.exe"
    if ($LASTEXITCODE) { throw "QtTest failed" }
}
finally {
    Pop-Location
    $env:Path = $oldPath
    $env:PYTHONPATH = $oldPythonPath
    $env:QT_QPA_PLATFORM = $oldPlatform
}
