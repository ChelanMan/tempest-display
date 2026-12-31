#!/bin/sh
# Fails if any version of any file in this repo holds a private key.
set -eu
cd "$(dirname "$0")/.."
words="PRIVATE"" KEY"
if git log --all -p --format= -G"BEGIN [A-Z ]*$words" | grep -q "^+.*BEGIN [A-Z ]*$words"; then echo "A private key was committed. Remove it, and replace that key: it is no longer secret."; exit 1; fi
for f in main/update_key.pem main/update_key_spare.pem; do openssl pkey -pubin -in "$f" -noout; done
echo "No private keys found"
