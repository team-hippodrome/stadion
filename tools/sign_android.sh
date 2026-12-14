#!/usr/bin/env bash
# Sign an unsigned Gradle release APK and reject a key that would break installed updates.
set -euo pipefail

signer="$ANDROID_HOME/build-tools/36.0.0/apksigner"
keystore=$(mktemp)
trap 'rm -f "$keystore"' EXIT
printf '%s' "$ANDROID_KEYSTORE_BASE64" | base64 --decode > "$keystore"
unset ANDROID_KEYSTORE_BASE64
"$signer" sign --ks "$keystore" --ks-key-alias stadion --ks-pass env:ANDROID_KEYSTORE_PASSWORD \
    --v4-signing-enabled false --out "$2" "$1"
unset ANDROID_KEYSTORE_PASSWORD
certificate=9aa8f5ab0ce33df9ebd041c9b078ea5a4b90f515f4fdd7948741bfd74c9e7da2
"$signer" verify --print-certs "$2" | grep -Fx "Signer #1 certificate SHA-256 digest: $certificate"
