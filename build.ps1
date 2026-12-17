param([string]$Zig = "$PSScriptRoot\tools\zig-windows-x86_64-0.13.0\zig.exe")
$ErrorActionPreference = 'Stop'
if (!(Test-Path -LiteralPath $Zig)) { throw 'Specify the path to a portable Zig compiler with -Zig.' }
Push-Location $PSScriptRoot
try {
    New-Item -ItemType Directory -Path 'dist','test-output' -Force | Out-Null
    & $Zig cc -target x86-windows-gnu -std=c11 -Wall -Wextra -Werror -O2 -shared src/plugin.c src/sender.c src/EasySpam.def -luser32 -o dist/EasySpam.dll
    if ($LASTEXITCODE -ne 0) { throw 'DLL build failed' }
    & $Zig cc -target x86-windows-gnu -std=c11 -Wall -Wextra -Werror -O2 src/sender.c tests/sender_test.c -o test-output/sender_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Test build failed' }
    & '.\test-output\sender_test.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Sender tests failed' }
    & $Zig cc -target x86-windows-gnu -std=c11 -Wall -Wextra -Werror -O2 tests/host.c tests/host.def -luser32 -o test-output/host_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Host test build failed' }
    $testData = Join-Path "$PSScriptRoot\test-output" ([guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $testData | Out-Null
    & '.\test-output\host_test.exe' "$PSScriptRoot\dist\EasySpam.dll" $testData
    if ($LASTEXITCODE -ne 0) { throw 'DLL host tests failed' }
} finally { Pop-Location }
