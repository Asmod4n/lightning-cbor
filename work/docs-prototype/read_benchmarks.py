# usage: read_benchmarks.py <directory of rows.py> <result of g++> <result of clang++>
# Writes the tables of the page of the benchmarks as initializers of C++.
import json
import sys

sys.path.insert(0, sys.argv[1])
import rows

results = [json.load(open(name)) for name in sys.argv[2:4]]
others = [("Glaze", "glaze"), ("jsoncons", "jsoncons"), ("nlohmann/json", "nlohmann")]
noise = []


def ours(kind, name):
    return f"{kind}::{name}", True, f"{kind}_{{}}_{name}"


def theirs(name):
    return [(label, False, f"{key}_{{}}_{name}") for label, key in others]


tables = [
    ("read", "Read the whole struct", "The reference is structs::decode.", "structs_{}_decode",
     [ours("schema", "unverified_decode"), ours("schema", "decode"), ours("structs", "decode"), *theirs("decode")]),
    ("write", "Write the whole struct", "The reference is structs::encode.", "structs_{}_encode",
     [ours("schema", "encode"), ours("structs", "encode"), *theirs("encode")]),
    ("one", "Read one member",
     "The reference is structs::decode of the whole struct. The member of the numbers is the time in the middle. "
     "The member of the texts is the last text of the message.", "structs_{}_decode",
     [ours("schema", "unverified_at_path"), ours("schema", "at_path"), ours("structs", "at_path"), ours("structs", "decode")]),
    ("change", "Change one number in a message", "The reference is schema::encode, which writes the whole struct again.",
     "schema_{}_encode", [ours("schema", "replace_at_path"), ours("schema", "encode")]),
    ("end", "Find the end of a message", "The reference is structs::decode of the same message.", "structs_{}_decode",
     [("doc_end", True, "structs_{}_doc_end"), ours("structs", "decode")]),
]


def cell(result, base, row):
    found = next(iter(rows.table(result, base, [row]).values()), {}).get(row)
    if not found:
        return "–"
    noise.append(found["noise_percent"])
    return f'{found["ratio"]:.2f}' if found["ratio"] < 10 else f'{found["ratio"]:.0f}'


def quoted(text):
    return json.dumps(text, ensure_ascii=False)


print("std::vector<table>{")
for name, title, note, base, lines in tables:
    print(f"{{{quoted(name)}, {quoted(title)}, {quoted(note)}, {{")
    for label, is_ours, key in lines:
        cells = [cell(r, base.format(s), key.format(s)) for s in ("sample", "sensor") for r in results]
        print(f'  {{{quoted(label)}, {str(is_ours).lower()}, {{{", ".join(map(quoted, cells))}}}}},')
    print("}},")
print("},")
first = results[0]
starts = first["rounds"] * 3
method = [
    f'The code is commit {first["commit_a"]["id"][:7]}, built with g++ 16.2 and clang++ 23.1, both with '
    f'-O2 -march=x86-64-v4. The machine is a virtual machine on an {first["cpu"]["model"].replace("(R)", "")}.',
    "One thread ran with real-time priority, and nothing else ran on the machine.",
    "Each function works on 100 messages. They stay in the first cache of the processor, so the times of the memory do not count.",
    f"Every number is the median of {starts} runs, and each run has the functions in a new random order.",
    f"Three identical copies of the program ran in turn. Their results differ by {sorted(noise)[len(noise) // 2]:.1f} % in the middle case "
    f"and by {max(noise):.1f} % at most. A smaller difference between two functions says nothing.",
    "Every library ran with its defaults. With the defaults, lightning-cbor does not check that a text is UTF-8.",
    "Glaze 9.1.0, jsoncons 1.5.0 and nlohmann/json 3.11.3 read and write the same values. A dash means that the library was not built "
    "with that compiler.",
]
print("std::vector<std::string>{" + ",\n".join(map(quoted, method)) + "}")
