# Builds the little Android app with the tools of the Android SDK alone: nothing is downloaded.
# -Mine puts the address of this computer into the copy, so that nothing has to be typed. Such a copy is for you only.
param([switch]$Mine, [string]$Out = "$PSScriptRoot\..\dist", [string]$Key = "$env:USERPROFILE\.barq\phone.keystore")
$ErrorActionPreference = 'Stop'
$sdk = if ($env:ANDROID_HOME) { $env:ANDROID_HOME } else { "$env:LOCALAPPDATA\Android\Sdk" }
$tools = (Get-ChildItem "$sdk\build-tools" | Sort-Object { [version]$_.Name } | Select-Object -Last 1).FullName
$jar = "$sdk\platforms\android-35\android.jar"
$env:JAVA_HOME = if (Test-Path 'C:\Program Files\Android\Android Studio\jbr') { 'C:\Program Files\Android\Android Studio\jbr' } else { $env:JAVA_HOME }
$java = "$env:JAVA_HOME\bin"
function Run { $exe, $rest = $args; $ErrorActionPreference = 'Continue'; & $exe @rest 2>&1 | ForEach-Object { "$_" }; if ($LASTEXITCODE) { throw "$exe failed" } }

$t = Join-Path ([IO.Path]::GetTempPath()) "barq-phone-$PID"
New-Item -ItemType Directory -Force "$t\classes", "$t\assets", "$t\gen", $Out | Out-Null
try {
    if ($Mine) {
        $n = Get-NetAdapter -Physical | Where-Object { $_.Status -eq 'Up' -and $_.MediaType -eq '802.3' } | Select-Object -First 1
        if (!$n) { throw 'no cable: this computer can not be woken' }
        $ip = (Get-NetIPAddress -InterfaceIndex $n.ifIndex -AddressFamily IPv4 | Select-Object -First 1).IPAddress
        [IO.File]::WriteAllText("$t\assets\pc.txt", ($n.MacAddress -replace '-', ':') + "`n$ip`n")
    }
    Run "$tools\aapt2.exe" compile --dir "$PSScriptRoot\res" -o "$t\res.zip"
    Run "$tools\aapt2.exe" link -o "$t\a.apk" -I $jar --manifest "$PSScriptRoot\AndroidManifest.xml" --java "$t\gen" -A "$t\assets" "$t\res.zip"
    Run "$java\javac.exe" -nowarn '-Xlint:-options' -encoding UTF-8 --release 8 -classpath $jar -d "$t\classes" (Get-ChildItem "$PSScriptRoot\src", "$t\gen" -Recurse -Filter *.java).FullName
    Run "$java\java.exe" -cp "$tools\lib\d8.jar" com.android.tools.r8.D8 --release --min-api 26 --lib $jar --output $t (Get-ChildItem "$t\classes" -Recurse -Filter *.class).FullName
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $z = [IO.Compression.ZipFile]::Open("$t\a.apk", 'Update'); [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($z, "$t\classes.dex", 'classes.dex'); $z.Dispose()
    Run "$tools\zipalign.exe" -f 4 "$t\a.apk" "$t\b.apk"
    if (!(Test-Path $Key)) { # Android takes an update only with the same key: keep this file
        New-Item -ItemType Directory -Force (Split-Path $Key) | Out-Null
        Run "$java\keytool.exe" -genkeypair -keystore $Key -storepass barq-phone -alias barq -keyalg RSA -keysize 3072 -validity 10950 -dname 'CN=Barq'
    }
    $apk = Join-Path $Out $(if ($Mine) { 'Barq-Phone-mine.apk' } else { 'Barq-Phone.apk' })
    Run "$java\java.exe" -jar "$tools\lib\apksigner.jar" sign --v4-signing-enabled false --ks $Key --ks-pass pass:barq-phone --out $apk "$t\b.apk"
    Run "$java\java.exe" -jar "$tools\lib\apksigner.jar" verify $apk
    '{0:n0} KB  {1}' -f ((Get-Item $apk).Length / 1KB), $apk
} finally { Remove-Item -Recurse -Force $t }
