# Builds the KitKat viewer APK. Usage: .\build.ps1 [output.apk]
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$outApk = if ($args[0]) { $args[0] } else { Join-Path $root 'out\pontella-viewer.apk' }
$cache = if ($env:PONTELLA_CACHE) { $env:PONTELLA_CACHE } else { Join-Path $env:LOCALAPPDATA 'pontella-build' }
$sdk = if ($env:ANDROID_HOME) { $env:ANDROID_HOME } elseif ($env:ANDROID_SDK_ROOT) { $env:ANDROID_SDK_ROOT } else { Join-Path $cache 'android-sdk' }
New-Item -ItemType Directory -Force -Path $cache, (Split-Path $outApk), (Join-Path $root 'out') | Out-Null

function Need-File($url, $dest) {
    if (Test-Path $dest) { return }
    Write-Host "Downloading $url"
    & curl.exe -sSfL --retry 5 -o $dest $url
    if ($LASTEXITCODE) { throw "download failed: $url" }
}

Need-File 'https://repo1.maven.org/maven2/org/conscrypt/conscrypt-android/2.5.2/conscrypt-android-2.5.2.aar' (Join-Path $cache 'conscrypt-android-2.5.2.aar')
Need-File 'https://repo1.maven.org/maven2/org/bouncycastle/bcprov-jdk15on/1.70/bcprov-jdk15on-1.70.jar' (Join-Path $cache 'bcprov-jdk15on-1.70.jar')
Need-File 'https://repo1.maven.org/maven2/org/bouncycastle/bcpkix-jdk15on/1.70/bcpkix-jdk15on-1.70.jar' (Join-Path $cache 'bcpkix-jdk15on-1.70.jar')
Need-File 'https://repo1.maven.org/maven2/org/bouncycastle/bcutil-jdk15on/1.70/bcutil-jdk15on-1.70.jar' (Join-Path $cache 'bcutil-jdk15on-1.70.jar')
$jdkHome = Get-ChildItem (Join-Path $cache 'jdk17') -Directory -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $jdkHome) {
    Need-File 'https://api.adoptium.net/v3/binary/latest/17/ga/windows/x64/jdk/hotspot/normal/eclipse' (Join-Path $cache 'jdk17.zip')
    Expand-Archive (Join-Path $cache 'jdk17.zip') (Join-Path $cache 'jdk17')
    $jdkHome = Get-ChildItem (Join-Path $cache 'jdk17') -Directory | Select-Object -First 1
}
$javac = Join-Path $jdkHome.FullName 'bin\javac.exe'
$java = Join-Path $jdkHome.FullName 'bin\java.exe'

$sdkmanager = Join-Path $sdk 'cmdline-tools\latest\bin\sdkmanager.bat'
if (-not (Test-Path $sdkmanager)) {
    $zip = Join-Path $cache 'android-cmd.zip'
    Need-File 'https://dl.google.com/android/repository/commandlinetools-win-11076708_latest.zip' $zip
    $tmp = Join-Path $cache 'android-cmd'
    if (Test-Path $tmp) { Remove-Item -Recurse -Force $tmp }
    Expand-Archive -Path $zip -DestinationPath $tmp
    New-Item -ItemType Directory -Force -Path (Join-Path $sdk 'cmdline-tools') | Out-Null
    $latest = Join-Path $sdk 'cmdline-tools\latest'
    if (Test-Path $latest) { Remove-Item -Recurse -Force $latest }
    Move-Item (Join-Path $tmp 'cmdline-tools') $latest
}
$env:ANDROID_HOME = $sdk
$yes = Join-Path $cache 'sdk-yes.txt'
if (-not (Test-Path $yes)) {
    1..20 | ForEach-Object { 'y' } | Set-Content $yes
}
Get-Content $yes | & $sdkmanager --sdk_root=$sdk --licenses | Out-Null
& $sdkmanager --sdk_root=$sdk 'platform-tools' 'platforms;android-28' 'build-tools;28.0.3' 'build-tools;34.0.0'
if ($LASTEXITCODE) { throw 'sdkmanager failed' }

$bt = if (Test-Path (Join-Path $sdk 'build-tools\34.0.0\lib\d8.jar')) { Join-Path $sdk 'build-tools\34.0.0' } else { Join-Path $sdk 'build-tools\28.0.3' }
$androidJar = Join-Path $sdk 'platforms\android-28\android.jar'
$work = Join-Path $root 'build'
if (Test-Path $work) { Remove-Item -Recurse -Force $work }
New-Item -ItemType Directory -Force -Path $work, (Join-Path $work 'gen'), (Join-Path $work 'classes'), (Join-Path $work 'dex'), (Join-Path $work 'libs') | Out-Null

Copy-Item (Join-Path $cache 'conscrypt-android-2.5.2.aar') (Join-Path $work 'conscrypt.zip')
Expand-Archive (Join-Path $work 'conscrypt.zip') (Join-Path $work 'conscrypt')
$conscryptJar = Join-Path $work 'conscrypt\classes.jar'
$bcprov = Join-Path $cache 'bcprov-jdk15on-1.70.jar'
$bcpkix = Join-Path $cache 'bcpkix-jdk15on-1.70.jar'
$bcutil = Join-Path $cache 'bcutil-jdk15on-1.70.jar'
$bc = "$bcprov;$bcpkix;$bcutil"

& (Join-Path $bt 'aapt.exe') package -f -m -J (Join-Path $work 'gen') -M (Join-Path $root 'AndroidManifest.xml') -S (Join-Path $root 'res') -I $androidJar
if ($LASTEXITCODE) { throw 'aapt generate failed' }

$src = @(Get-ChildItem (Join-Path $root 'src') -Recurse -Filter *.java | ForEach-Object { $_.FullName })
$src += @(Get-ChildItem (Join-Path $work 'gen') -Recurse -Filter R.java | ForEach-Object { $_.FullName })
& $javac -source 8 -target 8 -encoding UTF-8 -bootclasspath $androidJar -classpath "$conscryptJar;$bc" -d (Join-Path $work 'classes') $src
if ($LASTEXITCODE) { throw 'javac failed' }

$jars = @((Join-Path $work 'classes'), $conscryptJar, $bc)
& $java -Xmx1024M -cp (Join-Path $bt 'lib\d8.jar') com.android.tools.r8.D8 --min-api 19 --lib $androidJar --output (Join-Path $work 'dex') @((Get-ChildItem (Join-Path $work 'classes') -Recurse -Filter *.class | ForEach-Object { $_.FullName }) + $conscryptJar + $bcprov + $bcpkix + $bcutil)
if ($LASTEXITCODE) { throw 'd8 failed' }
if (-not (Test-Path (Join-Path $work 'dex\classes.dex'))) { throw 'd8 produced no classes.dex' }

$unsigned = Join-Path $work 'unsigned.apk'
& (Join-Path $bt 'aapt.exe') package -f -M (Join-Path $root 'AndroidManifest.xml') -S (Join-Path $root 'res') -I $androidJar -F $unsigned
if ($LASTEXITCODE) { throw 'aapt package failed' }

Push-Location (Join-Path $work 'dex')
& (Join-Path $bt 'aapt.exe') add $unsigned classes.dex
if ($LASTEXITCODE) { throw 'aapt add dex failed' }
Pop-Location

$jni = Join-Path $work 'conscrypt\jni'
if (Test-Path $jni) {
    Get-ChildItem $jni -Directory | ForEach-Object {
        $abi = $_.Name
        $so = Join-Path $_.FullName 'libconscrypt_jni.so'
        if (Test-Path $so) {
            $destDir = Join-Path $work "apk\lib\$abi"
            New-Item -ItemType Directory -Force -Path $destDir | Out-Null
            Copy-Item $so (Join-Path $destDir 'libconscrypt_jni.so')
            Push-Location (Join-Path $work 'apk')
            & (Join-Path $bt 'aapt.exe') add $unsigned "lib/$abi/libconscrypt_jni.so"
            if ($LASTEXITCODE) { throw "aapt add $abi failed" }
            Pop-Location
        }
    }
}

$aligned = Join-Path $work 'aligned.apk'
& (Join-Path $bt 'zipalign.exe') -f 4 $unsigned $aligned
if ($LASTEXITCODE) { throw 'zipalign failed' }

$ks = Join-Path $cache 'debug.keystore'
if (-not (Test-Path $ks)) {
    & (Join-Path $jdkHome.FullName 'bin\keytool.exe') -genkeypair -keystore $ks -storepass android -keypass android -alias androiddebugkey -keyalg RSA -keysize 2048 -validity 10000 -dname 'CN=Pontella Debug,O=Pontella,C=ES'
    if ($LASTEXITCODE) { throw 'keytool failed' }
}
& $java -jar (Join-Path $bt 'lib\apksigner.jar') sign --ks $ks --ks-pass pass:android --key-pass pass:android --v1-signing-enabled true --v2-signing-enabled false --v3-signing-enabled false --out $outApk $aligned
if ($LASTEXITCODE) { throw 'apksigner failed' }
Write-Host "Wrote $outApk"
