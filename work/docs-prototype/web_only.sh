# Writes the pages again without a new build of the examples and of the module.
set -e
cd /docs
grep at_path examples/structs.at_path.inc | tr -d '\n' > out/one_value.declaration
node highlight/write_words.mjs examples out
small_css() { cat "$@" | esbuild --loader=css --minify --target=esnext | tr -d '\n'; }
small_css site/style.css out/colours.css > out/style.css
small_css site/man.css > out/man.css
small_css site/tables.css > out/tables.css
python3 -I read_benchmarks.py benchmarks benchmarks/gxx.json benchmarks/clang.json > out/benchmarks.inc
small_css site/editor.css out/all_colours.css > out/editor.txt
g++-16 -std=c++26 -freflection -O0 -Imustache_include -I/usr/include src/write_pages.cpp -o out/bin/write_pages
out/bin/write_pages out examples "$1" "$2" web
esbuild site/site.js --bundle --external:highlight.js --format=esm --minify --target=esnext --outfile=out/site/site.js --allow-overwrite --log-level=warning
