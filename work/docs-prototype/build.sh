# runs in localhost/bundler, the image of the compilers with esbuild; /docs is the prototype
set -e
cd /docs
mkdir -p out/site out/man3 out/bin out/lines
# /library is a checkout of the library, which is only read
export C="-I/library/include -isystem /library/third_party/pfr/include -Imustache_include"
clang++-23 -std=c++26 $C -fsyntax-only -Wdocumentation -Wno-undefined-internal -Xclang -ast-dump=json -Xclang -ast-dump-filter=cbor src/documented.hpp > out/ast.json 2> out/comments.log
# clang++-23 says of a second declaration of a template that it is no template, and it reads \tparam all the same
if grep 'warning:\|error:' out/comments.log | grep -v 'tparam.*not attached to a template'; then exit 1; fi
python3 -I read_comments.py out/ast.json src/documented.hpp > out/functions.inc
cp src/sensor.hpp out/sensor.declaration
cat src/sensor.hpp - src/tag.hpp <<< '' > out/sensor_with_a_tag.declaration
ids=$(basename -s .inc examples/*.inc)
g++-16 -std=c++26 -freflection -O0 $C -c /library/src/edn.cpp -o out/bin/edn.o
one_example() {
	head -n -1 examples/$1.inc > out/lines/$1.lines
	tail -n 1 examples/$1.inc > out/lines/$1.last
	case $1 in schema.*) tag=-DHAS_A_TAG ;; *) tag= ;; esac
	g++-16 -std=c++26 -freflection -O0 -Wno-unused-result $C -DLINES="\"../out/lines/$1.lines\"" -DLAST="\"../out/lines/$1.last\"" $tag src/example.cpp out/bin/edn.o -o out/bin/$1
}
export -f one_example
(echo "$ids" | xargs -P 2 -I{} bash -ec 'one_example {}') &
g++-16 -std=c++26 -freflection -O1 -Wall -Wextra $C src/native.cpp /library/src/edn.cpp -o out/bin/native &
clang++-23 --target=wasm32-wasip1 -mexec-model=reactor -std=c++26 -Oz -DNDEBUG -fwasm-exceptions -mllvm -wasm-use-legacy-eh=false -Isrc/of_the_module $C src/wasm.cpp /library/src/edn.cpp -o out/named.wasm -L/usr/lib/wasm32-wasi/eh -lunwind -Wl,--gc-sections &
wait
llvm-nm-23 --print-size --demangle out/named.wasm > out/named.txt
llvm-strip-23 -o out/site/interpreter.wasm out/named.wasm
for e in $ids; do
	out/bin/$e > out/$e.printed
	out/bin/native printed < examples/$e.inc > out/$e.interpreted
	out/bin/native messages < examples/$e.inc > out/$e.messages
	cmp out/$e.printed out/$e.interpreted && echo "$e: compiler and interpreter give the same value"
done
grep at_path examples/structs.at_path.inc | tr -d '\n' > out/one_value.declaration
node highlight/write_words.mjs examples out
small_css() { cat "$@" | esbuild --loader=css --minify --target=esnext | tr -d '\n'; }
small_css site/style.css out/colours.css > out/style.css
small_css site/man.css > out/man.css
small_css site/tables.css > out/tables.css
python3 -I read_benchmarks.py benchmarks benchmarks/gxx.json benchmarks/clang.json > out/benchmarks.inc
small_css site/editor.css out/all_colours.css > out/editor.css
g++-16 -std=c++26 -freflection -O1 $C src/write_pages.cpp -o out/bin/write_pages
out/bin/write_pages out examples "$1" "$2" man
for m in out/man3/*; do
	mandoc -T lint -W warning "$m" || true
	mandoc -T utf8 -O width=80 "$m" > "$m.wide"
	# mandoc cuts a column with "x" to nothing when the terminal is narrow
	sed "s/^lbx /lb /" "$m" | mandoc -T utf8 -O width=44 > "$m.narrow"
done
mkdir -p out/screens
mv out/man3/*.wide out/man3/*.narrow out/screens/
out/bin/write_pages out examples "$1" "$2" web
cp out/editor.css out/editor.txt
esbuild site/site.js --bundle --external:highlight.js --format=esm --minify --target=esnext --outfile=out/site/site.js --log-level=warning
cp vendor/highlight.js out/site/
