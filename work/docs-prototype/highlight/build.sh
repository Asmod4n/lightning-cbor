# Puts Shiki, its grammar of C++ and the two default themes of Visual Studio Code into one file. It runs in a
# container without a network, with esbuild of the distribution, after fetch.sh.
set -e
cd "$(dirname "$0")"
esbuild highlight.js --bundle --minify --format=esm --legal-comments=inline --outfile=../vendor/highlight.js
