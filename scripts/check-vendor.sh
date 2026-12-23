#!/bin/sh
# Proves public/vendor/wam-sdk.js is the published package without its source map line.
set -e
cd "$(dirname "$0")/.."; root=$PWD; d=$(mktemp -d); trap 'rm -rf "$d"' EXIT
cd "$d"; npm pack --silent @webaudiomodules/sdk@0.0.12 >/dev/null; tar xzf ./*.tgz
grep -v '^//# sourceMappingURL=' package/dist/index.js | cmp - "$root/public/vendor/wam-sdk.js" && echo "wam-sdk.js matches the published package"
