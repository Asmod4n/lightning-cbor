# Writes each case of direction "read" with cbor2 in its default configuration: "name hex", or "name cannot <reason>".
import json, struct, sys
import cbor2


class Cannot(Exception):
    pass


def native(value):
    if value is None or isinstance(value, bool):
        return value
    (kind, content), = [(k, v) for k, v in value.items() if k != "value"]
    if kind == "int":
        return int(content)
    if kind in ("float16", "float32", "float64"):
        return struct.unpack({"float16": ">e", "float32": ">f", "float64": ">d"}[kind], bytes.fromhex(content))[0]
    if kind == "bstr":
        return bytes.fromhex(content)
    if kind == "tstr":
        return content
    if kind == "array":
        return [native(v) for v in content]
    if kind == "map":
        keys = [json.dumps(k, sort_keys=True) for k, _ in content]
        if len(set(keys)) != len(keys):
            raise Cannot("a dict holds each key once")
        return {native(k): native(v) for k, v in content}
    if kind == "tag":
        return cbor2.CBORTag(int(content), native(value["value"]))
    if kind == "undefined":
        return cbor2.undefined
    if kind == "simple":
        return cbor2.CBORSimpleValue(content)
    raise Cannot("no form for " + kind)


for case in json.load(open(sys.argv[1]))["cases"]:
    if case["direction"] != "read":
        continue
    try:
        print(case["name"], cbor2.dumps(native(case["value"])).hex())
    except Cannot as reason:
        print(case["name"], "cannot", reason)
