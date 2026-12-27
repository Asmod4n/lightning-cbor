# Puts Shiki, its grammar of C++ and the two default themes of Visual Studio Code into one file.
# usage: build.sh <directory with node_modules of shiki 4.8.2 and esbuild>
set -e
here=$(cd "$(dirname "$0")" && pwd)
cp "$here/highlight.js" "$1/highlight.js"
cd "$1"
node_modules/.bin/esbuild highlight.js --bundle --minify --format=esm --legal-comments=inline --outfile="$here/../vendor/highlight.js"
