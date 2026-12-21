#!/bin/sh
# Regenerate the checked-in desktop assets on macOS with librsvg and ImageMagick.
set -eu
cd "$(dirname "$0")"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
icons="$work/Kadrio.iconset"
mkdir "$icons"
for size in 16 32 128 256 512; do
    rsvg-convert -w "$size" kadrio.svg -o "$icons/icon_${size}x${size}.png"
    rsvg-convert -w "$((2 * size))" kadrio.svg -o "$icons/icon_${size}x${size}@2x.png"
done
cp "$icons/icon_512x512.png" kadrio.png
iconutil -c icns "$icons" -o Kadrio.icns
magick kadrio.png -define icon:auto-resize=256,128,64,48,32,24,16 kadrio.ico
