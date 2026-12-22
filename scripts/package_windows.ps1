# Builds dist\Mistlefoe (native client plus its own server) and a zip of it.
# Needs Visual Studio with C++, CMake, Git, Erlang and Elixir. The browser version
# must already be in server\priv\static (scripts/build_web.sh, or a CI artifact).
$ErrorActionPreference = "Stop"
Set-Location "$PSScriptRoot\.."
function Run { & $args[0] $args[1..$args.Length]; if ($LASTEXITCODE) { throw "$($args[0]) failed ($LASTEXITCODE)" } }

$bash = "$env:ProgramFiles\Git\bin\bash.exe"
Run $bash scripts/setup.sh
if (-not (Test-Path server\priv\static\index.html)) { throw "server\priv\static is empty: build the browser version first" }

Push-Location server
$env:MIX_ENV = "prod"
if (Test-Path _build\prod\rel) { Remove-Item -Recurse -Force _build\prod\rel }
Run mix.bat deps.get
Run mix.bat release --overwrite
Remove-Item Env:MIX_ENV
Pop-Location

Run cmake -S . -B build\windows -A x64
Run cmake --build build\windows --config Release --target mistlefoe --parallel

$app = "dist\Mistlefoe"; $zip = "dist\Mistlefoe-Windows-x86_64.zip"
if (Test-Path $app) { Remove-Item -Recurse -Force $app }
if (Test-Path $zip) { Remove-Item $zip }
New-Item -ItemType Directory -Force $app | Out-Null
Copy-Item build\windows\Release\Mistlefoe.exe $app
Copy-Item -Recurse server\_build\prod\rel\mistlefoe "$app\server"

# Erlang needs the Visual C++ runtime. Put it next to it, so players don't have to install it.
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -property installationPath
$crt = Get-ChildItem "$vs\VC\Redist\MSVC\*\x64\Microsoft.VC*.CRT" | Where-Object FullName -NotMatch "onecore|debug" | Select-Object -Last 1
if (-not $crt) { throw "Visual C++ redistributable files not found" }
foreach ($erts in Get-Item "$app\server\erts-*\bin") { Copy-Item "$($crt.FullName)\*.dll" $erts.FullName }

Run $bash -c "./scripts/notices.sh > dist/Mistlefoe/THIRD_PARTY_NOTICES.txt"
Compress-Archive $app $zip
"Built $app"
Get-Item $zip | Select-Object Name, Length
