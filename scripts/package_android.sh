#!/usr/bin/env bash
# Builds dist/Mistlefoe-Android.apk. Needs a JDK (17 or newer) and the Android SDK in ANDROID_HOME;
# Gradle fetches the rest. MISTLEFOE_KEYSTORE and MISTLEFOE_KEYSTORE_PASSWORD sign it with your own key
# (alias mistlefoe). Without them it gets this machine's debug key, which cannot update other builds.
set -euo pipefail
cd "$(dirname "$0")/.."
./scripts/setup.sh
mkdir -p client/android/app/src/main/assets dist
./scripts/notices.sh android > client/android/app/src/main/assets/THIRD_PARTY.txt
(cd client/android && ./gradlew --console=plain assembleRelease)
cp client/android/app/build/outputs/apk/release/app-release.apk dist/Mistlefoe-Android.apk
echo "dist/Mistlefoe-Android.apk"
