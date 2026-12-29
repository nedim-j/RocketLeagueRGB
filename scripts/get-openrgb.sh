#!/bin/sh
# Downloads the OpenRGB source the plugin is built against.
#
# The plugin must be built against the same OpenRGB version you run, because it
# uses OpenRGB's plugin interface (version 5, OpenRGB 1.1). The default is the
# commit of the OpenRGB 1.1 release. Give another commit or tag as the first
# argument to match your OpenRGB.
#
#   scripts/get-openrgb.sh [commit] [directory]
set -eu
ref="${1:-8e16de27858cf2be6af54a33ce003df74cb9fd3e}"
dir="${2:-$(dirname "$0")/../third_party/OpenRGB}"
if [ -f "$dir/.openrgb-ref" ] && [ "$(cat "$dir/.openrgb-ref")" = "$ref" ]; then
    echo "Already there: $dir"
    exit 0
fi
if [ -f "$dir/OpenRGBPluginInterface.h" ]; then
    echo "Replacing the OpenRGB source in $dir with $ref"
    rm -rf "$dir"
elif [ -d "$dir" ] && [ -n "$(ls -A "$dir")" ]; then
    echo "Not empty and not OpenRGB's source, left alone: $dir" >&2
    exit 1
fi
mkdir -p "$dir"
archive="https://gitlab.com/CalcProgrammer1/OpenRGB/-/archive/$ref/OpenRGB-$ref.tar.gz"
echo "Downloading OpenRGB $ref"
curl -fL "$archive" | tar xz --strip-components=1 -C "$dir"
echo "$ref" > "$dir/.openrgb-ref"
echo "OpenRGB source: $dir"
