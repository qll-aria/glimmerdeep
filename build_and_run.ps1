# 《萤渊》GLIMMERDEEP 一键校验 + 离线编译 + 安装启动到 RP6
$ErrorActionPreference = "Stop"

$env:JAVA_HOME = "C:\Users\26776\AppData\Local\Programs\corretto-jdk17\jdk17.0.21_1"
$env:ANDROID_HOME = "C:\Users\26776\AppData\Local\Android\Sdk"
$gradle = "C:\Users\26776\.gradle\wrapper\dists\gradle-8.9-bin\3656jfpew3efkpc25sobd9a90\gradle-8.9\bin\gradle.bat"
$adb = "$env:ANDROID_HOME\platform-tools\adb.exe"

Write-Host "[1/3] Validating 18 Story Rooms + Trial Cliff with Strict Physics BFS..." -ForegroundColor Cyan
python "$PSScriptRoot\tools\level_tool.py" --strict-gates
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "[2/3] Building C++17 NDK + OpenGL ES 3.0 APK (offline)..." -ForegroundColor Cyan
Push-Location $PSScriptRoot
& $gradle assembleDebug --offline
Pop-Location

Write-Host "[3/3] Installing & launching on RP6..." -ForegroundColor Cyan
& $adb install -r "$PSScriptRoot\app\build\outputs\apk\debug\app-debug.apk"
& $adb shell am force-stop com.rp6.glimmerdeep
& $adb shell am start -n com.rp6.glimmerdeep/.MainActivity
Write-Host "Done! Glimmerdeep is now running on RP6." -ForegroundColor Green
