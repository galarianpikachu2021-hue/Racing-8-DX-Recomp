#!/usr/bin/env bash
# Builds more-than-ctgp.zip next to this script: bash plugins/more-than-ctgp/build-zip.sh
cd "$(dirname "$0")" && rm -f more-than-ctgp.zip && zip -qr more-than-ctgp.zip plugin.json tabs icon.png && echo "$PWD/more-than-ctgp.zip"
