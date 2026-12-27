# runs in the image of the compilers; /docs is the prototype
set -e
cd /docs
mkdir -p out/site out/man3 out/bin
C="-Iinclude -Imustache_include -I/usr/include"
clang++-23 -std=c++26 $C -fsyntax-only -Wdocumentation -Wno-undefined-internal -Xclang -ast-dump=json -Xclang -ast-dump-filter=cbor src/documented.hpp > out/ast.json 2> out/comments.log
# clang++-23 says of a second declaration of a template that it is no template, and it reads \\tparam all the same
if grep 'warning:\|error:' out/comments.log | grep -v 'tparam.*not attached to a template'; then exit 1; fi
python3 -I read_comments.py out/ast.json src/documented.hpp > out/functions.inc
ids=$(basename -s .cpp examples/*.cpp)
g++-16 -std=c++26 -freflection -O0 $C -c src/edn.cpp -o out/bin/edn.o
echo "$ids" | xargs -P 3 -I{} g++-16 -std=c++26 -freflection -O0 $C examples/{}.cpp out/bin/edn.o -o out/bin/{} &
g++-16 -std=c++26 -freflection -O1 -Wall -Wextra $C src/native.cpp src/edn.cpp -o out/bin/native &
clang++-23 --target=wasm32-wasip1 -mexec-model=reactor -std=c++26 -Oz -DNDEBUG -fwasm-exceptions -mllvm -wasm-use-legacy-eh=false $C src/wasm.cpp src/edn.cpp -o out/site/interpreter.wasm -L/usr/lib/wasm32-wasi/eh -lunwind -Wl,--strip-all,--gc-sections &
wait
for e in $ids; do
	out/bin/$e > out/$e.printed
	out/bin/native printed < examples/$e.cpp > out/$e.interpreted
	out/bin/native messages < examples/$e.cpp > out/$e.messages
	cmp out/$e.printed out/$e.interpreted && echo "$e: compiler and interpreter print the same"
done
node highlight/write_words.mjs examples out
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
cp site/style.css site/site.js vendor/highlight.js out/site/
ls -l out/site out/man3
