#!/bin/sh
# Compila Pulso.apk en Ubuntu/Debian. Requisitos:
# apt install aapt apksigner zipalign dalvik-exchange libandroid-23-java default-jdk-headless
set -e
cd "$(dirname "$0")"
J=$(ls /usr/lib/android-sdk/platforms/android-23/android.jar)
rm -rf out; mkdir -p out/c
javac -nowarn -source 8 -target 8 -bootclasspath "$J" -d out/c src/app/pulso/*.java
dalvik-exchange --dex --min-sdk-version=26 --output=out/classes.dex out/c
aapt package -f -M AndroidManifest.xml -S res -A assets -I "$J" -0 arsc -0 bin -F out/u.apk
(cd out && aapt add u.apk classes.dex)
zipalign -f -p 4 out/u.apk out/a.apk
[ -f pulso.keystore ] || keytool -genkeypair -keystore pulso.keystore -alias pulso -storepass pulsodaw -keypass pulsodaw -keyalg RSA -keysize 2048 -validity 10000 -dname CN=Pulso
apksigner sign --ks pulso.keystore --ks-pass pass:pulsodaw --out Pulso.apk out/a.apk
apksigner verify -v Pulso.apk | head -5
