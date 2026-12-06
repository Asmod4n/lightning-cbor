# The interop run inside the image: builds the two C++ programs, runs both directions for each partner, and prints
# one table. A partner whose partner.json names no "encode" is a reader only, and "reader_only" holds the reason.
# usage: run.py <repository> <out directory> [<partner>...]
import collections, io, json, os, struct, subprocess, sys

import cbor2

repo, out = sys.argv[1], sys.argv[2]
here = os.path.join(repo, "interop")
wanted = sys.argv[3:]
cases = json.load(open(os.path.join(here, "cases.json")))["cases"]
written_cases = {c["name"]: c for c in cases if c["direction"] == "write"}
read_cases = {c["name"]: c for c in cases if c["direction"] == "read"}
classes = ("the partner cannot represent it", "the partner acts against the RFC", "the library refuses what the RFC allows")
float_formats = {"float16": ">e", "float32": ">f", "float64": ">d", "float": ">d"}
jobs = str(os.cpu_count())
tags_of_typed_arrays = range(64, 88)
tag_of_a_set = "258"
tags_of_bignums = ("2", "3")


def run(command, cwd=None, stdin=None):
    return subprocess.run(command, cwd=cwd, input=stdin, capture_output=True, text=True)


def kind_of(value):
    return next(k for k in value if k != "value") if isinstance(value, dict) else "plain"


def same(expected, got, loses, offsets):
    """Whether the value that a partner decoded is the expected value; what the partner loses weakens the compare."""
    if not isinstance(expected, dict) or not isinstance(got, dict):
        return type(expected) is type(got) and expected == got
    kind, found = kind_of(expected), kind_of(got)
    if kind in ("offset", "offset_inside"):
        if found != "int":
            return False
        if kind == "offset":
            offsets[expected[kind]] = int(got["int"])
        return True
    if kind in float_formats:
        if found not in float_formats or (found != kind and "float_width" not in loses):
            return False
        value = struct.unpack(float_formats[kind], bytes.fromhex(expected[kind]))[0]
        return struct.pack(">d", value) == struct.pack(">d", struct.unpack(float_formats[found], bytes.fromhex(got[found]))[0])
    if kind == "tag" and found == "time" and "tag_1_as_a_time" in loses and expected["tag"] == "1":
        content = expected["value"]
        number = int(content["int"]) if kind_of(content) == "int" else struct.unpack(
            float_formats[kind_of(content)], bytes.fromhex(content[kind_of(content)]))[0]
        return float(got["time"]) == float(number)
    if kind == "tag" and found == "date" and "tag_100_as_a_date" in loses and expected["tag"] == "100":
        return kind_of(expected["value"]) == "int" and expected["value"]["int"] == got["date"]
    if kind == "tag" and "typed_array_as_its_elements" in loses and found in ("typed_array", "array") and int(
            expected["tag"]) in tags_of_typed_arrays and kind_of(expected["value"]) == "bstr":
        numbers = numbers_of_a_typed_array(int(expected["tag"]), bytes.fromhex(expected["value"]["bstr"]))
        if found == "typed_array":
            return got["typed_array"] in numbers["names"] and [float(e) for e in got["elements"]] == [float(n) for n in numbers["values"]]
        return same({"array": numbers["items"]}, got, loses, offsets)
    if kind == "tag" and expected["tag"] == tag_of_a_set and "tag_258_as_a_set" in loses and found == "set":
        return same({"map": [[e, None] for e in expected["value"]["array"]]}, {"map": [[g, None] for g in got["set"]]},
                    dict(loses, map_order=""), offsets)
    if kind == "tag" and expected["tag"] == tag_of_a_set and "tag_258_as_its_array" in loses and found == "array":
        return same(expected["value"], got, loses, offsets)
    if kind == "tag" and expected["tag"] in tags_of_bignums and found == "int" and kind_of(expected["value"]) == "bstr":
        number = int.from_bytes(bytes.fromhex(expected["value"]["bstr"]), "big")
        return int(got["int"]) == (number if expected["tag"] == "2" else -1 - number)
    if kind != found:
        return False
    if kind == "array":
        return len(expected[kind]) == len(got[kind]) and all(same(e, g, loses, offsets) for e, g in zip(expected[kind], got[kind]))
    if kind == "map":
        pairs, others = expected[kind], list(got[kind])
        if len(pairs) != len(others):
            return False
        if "map_order" not in loses:
            return all(same(ek, gk, loses, offsets) and same(ev, gv, loses, offsets) for (ek, ev), (gk, gv) in zip(pairs, others))
        for ek, ev in pairs:
            match = next((i for i, (gk, gv) in enumerate(others) if same(ek, gk, loses, {}) and same(ev, gv, loses, {})), None)
            if match is None:
                return False
            others.pop(match)
        return True
    if kind == "tag":
        return expected["tag"] == got["tag"] and same(expected["value"], got["value"], loses, offsets)
    return expected[kind] == got[kind]


def numbers_of_a_typed_array(tag, content):
    """The elements of a typed array of RFC 8746 section 2.1: the tag is 0b010_f_s_e_ll, where f says float, s says
    signed, e says little endian, and the element has 2 ** (f + ll) bytes."""
    is_float, is_signed, is_little, ll = tag >> 4 & 1, tag >> 3 & 1, tag >> 2 & 1, tag & 3
    size = 1 << (is_float + ll)
    letter = {2: "e", 4: "f", 8: "d"}[size] if is_float else {1: "b", 2: "h", 4: "i", 8: "q"}[size]
    letter = letter if is_float or is_signed else letter.upper()
    values = [v[0] for v in struct.iter_unpack(("<" if is_little else ">") + letter, content)]
    kind = "Float" if is_float else "Int" if is_signed else "Uint"
    items = [{"float64": struct.pack(">d", v).hex()} if is_float else {"int": str(v)} for v in values]
    return {"values": values, "items": items, "names": ("%s%dArray" % (kind, size * 8), "Big%s%dArray" % (kind, size * 8))}


def the_offsets_point_at_the_members(item, offsets):
    """Reads the item at each offset of a struct of cbor::schema and compares it with dynamic member k, which is one
    of the last items of the array, as many as there are offsets."""
    members = cbor2.loads(item).value
    for k, offset in offsets.items():
        at_the_offset = cbor2.CBORDecoder(io.BytesIO(item[offset:])).decode()
        if cbor2.dumps(at_the_offset) != cbor2.dumps(members[len(members) - len(offsets) + k]):
            return False
    return True


os.makedirs(out, exist_ok=True)
flags = ["g++-16", "-std=c++26", "-freflection", "-O1", "-Wall", "-Wextra", "-Werror", "-DWITH_GMP", "-I" + os.path.join(repo, "include")]
libraries_of_gmp = ["-lgmpxx", "-lgmp"]
builds = [subprocess.Popen(flags + [os.path.join(here, name + ".cpp"), "-o", os.path.join(out, name)] + libraries_of_gmp) for name in ("write", "read")]
if any(b.wait() != 0 for b in builds):
    sys.exit("the C++ programs of the interop run did not build")
written_text = run([os.path.join(out, "write")]).stdout
written = dict(line.split() for line in written_text.splitlines())
failed = written.keys() != written_cases.keys()
if failed:
    print("FAIL: write.cpp and cases.json name different cases:", sorted(written.keys() ^ written_cases.keys()))

partners = sorted(d for d in os.listdir(here) if os.path.exists(os.path.join(here, d, "partner.json")) and (not wanted or d in wanted))
proved = collections.Counter()
rows = []
for partner in partners:
    directory = os.path.join(here, partner)
    work = os.path.join(out, partner)
    os.makedirs(work, exist_ok=True)
    about = json.load(open(os.path.join(directory, "partner.json")))
    listed = {(d["direction"], d["case"]): d for d in about["differences"]}
    if "encode" not in about and not about.get("reader_only"):
        sys.exit("%s: a partner with no encode driver states the reason as reader_only" % partner)
    for d in about["differences"]:
        if d["class"] not in classes or not d.get("reason") or not d.get("source"):
            sys.exit("%s: a difference needs a class of %s, a reason and a source: %s" % (partner, classes, d))
    env = dict(os.environ, INTEROP_WORK=work, INTEROP_JOBS=jobs)
    count = collections.Counter()
    notes = []

    def record(direction, name, passed, note=""):
        global failed
        is_listed = (direction, name) in listed
        if passed and is_listed:
            count["FAILED"] += 1
            notes.append("FAIL %s %s: it is a listed difference and it passed; take it from the list" % (direction, name))
        elif passed:
            count["ok"] += 1
            proved[(direction, name)] += 1
        elif is_listed:
            count["listed difference"] += 1
        else:
            count["FAILED"] += 1
            notes.append("FAIL %s %s: %s" % (direction, name, note))

    if "build" in about:
        built = subprocess.run(about["build"], cwd=directory, env=env, capture_output=True, text=True)
        if built.returncode != 0:
            rows.append((partner, "?", "the build failed", built.stderr[-600:]))
            failed = True
            continue
    version = run(about["version"], cwd=directory).stdout.strip()

    decoded = subprocess.run(about["decode"], cwd=directory, env=env, input=written_text, capture_output=True, text=True)
    lines = dict(line.split(" ", 1) for line in decoded.stdout.splitlines() if " " in line)
    for name, case in written_cases.items():
        got = lines.get(name)
        if got is None:
            record("write", name, False, "the driver printed no line; stderr: " + decoded.stderr[-300:])
        elif got.startswith("error"):
            record("write", name, False, got)
        else:
            offsets = {}
            passed = same(case["value"], json.loads(got), about["loses"], offsets)
            if passed and offsets:
                passed = the_offsets_point_at_the_members(bytes.fromhex(written[name]), offsets)
            record("write", name, passed, "expected %s, the partner read %s" % (json.dumps(case["value"], ensure_ascii=False), got))

    if "encode" in about:
        encoded = subprocess.run(about["encode"] + [os.path.join(here, "cases.json")], cwd=directory, env=env, capture_output=True, text=True)
        items = dict(line.split(" ", 1) for line in encoded.stdout.splitlines() if " " in line)
        given = "".join("%s %s\n" % (n, v) for n, v in items.items() if not v.startswith("cannot"))
        open(os.path.join(work, "encoded.txt"), "w").write(given)
        report = run([os.path.join(out, "read"), os.path.join(work, "encoded.txt")]).stdout.splitlines()
        known = {line.split()[1] for line in report if line.startswith("case ")}
        results = dict(line.split(" ", 1) for line in report if not line.startswith("case "))
        if known != read_cases.keys():
            failed = True
            notes.append("FAIL: read.cpp and cases.json name different cases: %s" % sorted(known ^ read_cases.keys()))
        for name in read_cases:
            if name not in items:
                record("read", name, False, "the driver printed no line; stderr: " + encoded.stderr[-300:])
            elif items[name].startswith("cannot"):
                record("read", name, False, items[name])
            else:
                record("read", name, results.get(name, "").startswith("ok"), "%s; the partner wrote %s" % (results.get(name), items[name]))
    failed = failed or count["FAILED"] != 0
    rows.append((partner, version, "ok %d, listed differences %d, failed %d" % (count["ok"], count["listed difference"], count["FAILED"]),
                 "\n".join(notes)))

print("| partner | version | cases |")
print("|---|---|---|")
for partner, version, result, notes in rows:
    print("| %s | %s | %s |" % (partner, version, result))
for partner, version, result, notes in rows:
    if notes:
        print("\n%s:\n%s" % (partner, notes))
if not wanted:
    unproved = [(c["direction"], c["name"]) for c in cases if proved[(c["direction"], c["name"])] == 0]
    if unproved:
        failed = True
        print("\nFAIL: no partner proved: " + ", ".join("%s %s" % u for u in unproved))
sys.exit(1 if failed else 0)
