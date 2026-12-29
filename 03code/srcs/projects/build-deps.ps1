# Run with PowerShell 7 from an x64 Native Tools Command Prompt for VS 2022.
$ErrorActionPreference = "Stop"
$root = (Resolve-Path "$PSScriptRoot/../..").Path
$out = "$root/thirdparty"
$build = "$root/srcs/build/deps"
foreach ($dir in @("$out/include", "$out/lib", "$out/bin", $build)) {
    New-Item -ItemType Directory -Path $dir -Force | Out-Null
}
function Invoke-BuildTool {
    param([string]$Tool, [string[]]$Options)
    & $Tool @Options
    if ($LASTEXITCODE -ne 0) { throw "$Tool returned $LASTEXITCODE" }
}
function Get-SourceArchive {
    param($Repository, $Tag, $Digest)
    $archive = "$build/$Tag.tar.gz"
    if (!(Test-Path -LiteralPath $archive)) {
        Invoke-BuildTool curl.exe @("-fsSL", "--retry", "2", "https://codeload.github.com/$Repository/tar.gz/refs/tags/$Tag", "-o", $archive)
    }
    if ((Get-FileHash -LiteralPath $archive).Hash -ne $Digest) { throw "SHA-256 mismatch: $archive" }
    Invoke-BuildTool tar.exe @("-xzf", $archive, "-C", $build)
}
Get-SourceArchive "libssh2/libssh2" "libssh2-1.11.1" "82B35C61C78B475647BDC981A183C5B5AB0D979E1CAEE94186E8F9150F2B0D0D"
Get-SourceArchive "neovim/libvterm" "v0.3.3" "0BABE3AB42C354925DADEDE90D352F054AA9C4AE6842EA803A20C9741E172E56"
$ssh = "$build/libssh2-libssh2-1.11.1"
Invoke-BuildTool cmake @("-S",$ssh,"-B","$build/ssh-cng","-G","Visual Studio 17 2022","-A","x64",
    "-DCMAKE_EXPORT_NO_PACKAGE_REGISTRY=ON","-DBUILD_TESTING=OFF","-DBUILD_EXAMPLES=OFF",
    "-DBUILD_STATIC_LIBS=OFF","-DCRYPTO_BACKEND=WinCNG","-DENABLE_ECDSA_WINCNG=ON")
Invoke-BuildTool cmake @("--build","$build/ssh-cng","--config","Release","--parallel","6")
Copy-Item "$ssh/include/*.h" "$out/include/"
Copy-Item "$build/ssh-cng/src/Release/libssh2.lib" "$out/lib/"
Copy-Item "$build/ssh-cng/src/Release/libssh2.dll" "$out/bin/"
Copy-Item "$ssh/COPYING" "$root/srcs/resources/LICENSE-libssh2.txt"
Push-Location "$build/libvterm-0.3.3"
try {
    foreach ($name in @("uk", "DECdrawing")) {
        & perl -CSD tbl2inc_c.pl "src/encoding/$name.tbl" > "src/encoding/$name.inc"
        if ($LASTEXITCODE -ne 0) { throw "Encoding generation failed: $name" }
    }
    Invoke-BuildTool cl.exe @("/nologo","/MD","/O2","/std:c11","/D_CRT_SECURE_NO_WARNINGS","/Iinclude","/c","src\*.c")
    Invoke-BuildTool lib.exe @("/nologo","/out:vterm.lib","*.obj")
    Invoke-BuildTool cl.exe @("/nologo","/MDd","/Z7","/Od","/std:c11","/D_CRT_SECURE_NO_WARNINGS","/Iinclude","/c","src\*.c")
    Invoke-BuildTool lib.exe @("/nologo","/out:vtermd.lib","*.obj")
    Copy-Item "include/*.h" "$out/include/"
    Copy-Item "vterm.lib","vtermd.lib" "$out/lib/"
    Copy-Item "LICENSE" "$root/srcs/resources/LICENSE-libvterm.txt"
}
finally {
    Pop-Location
}
