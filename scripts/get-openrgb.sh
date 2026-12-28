#!/bin/sh
# Downloads the OpenRGB source the plugin is built against.
#
# The plugin must be built against the same OpenRGB version you run, because it
# uses OpenRGB's classes directly. The default is the commit of Fedora's
# openrgb-1.0~rc2 package (20260126git74cbdcc). Give another commit or tag as
# the first argument to match your OpenRGB.
#
#   scripts/get-openrgb.sh [commit] [directory]
set -eu
ref="${1:-74cbdcce55711f57b3ca4439d3136f5bb7068db7}"
dir="${2:-$(dirname "$0")/../third_party/OpenRGB}"
if [ -f "$dir/OpenRGBPluginInterface.h" ]; then
    echo "Already there: $dir"
    exit 0
fi
mkdir -p "$dir"
archive="https://gitlab.com/CalcProgrammer1/OpenRGB/-/archive/$ref/OpenRGB-$ref.tar.gz"
echo "Downloading OpenRGB $ref"
curl -fL "$archive" | tar xz --strip-components=1 -C "$dir"
echo "OpenRGB source: $dir"
