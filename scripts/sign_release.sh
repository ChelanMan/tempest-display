#!/bin/sh
# Makes update.txt, the signed file that displays read to find a new version.
# Usage: sign_release.sh <version> <firmware.bin> <private key.pem>  > update.txt
set -eu
line="tempest-display $1 $(wc -c < "$2" | tr -d ' ') $(sha256sum "$2" | cut -d' ' -f1)"
echo "$line"
printf '%s' "$line" | openssl dgst -sha256 -sign "$3" | openssl base64 -A
echo
