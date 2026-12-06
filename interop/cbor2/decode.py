# Reads lines "name hex" and prints "name <the value that cbor2 decoded, in the neutral form>" or "name error <text>".
import collections.abc, datetime, json, struct, sys
import cbor2


def neutral(value):
    if value is None or isinstance(value, bool):
        return value
    if isinstance(value, int):
        return {"int": str(value)}
    if isinstance(value, float):
        return {"float": struct.pack(">d", value).hex()}
    if isinstance(value, bytes):
        return {"bstr": value.hex()}
    if isinstance(value, str):
        return {"tstr": value}
    if isinstance(value, (list, tuple)):
        return {"array": [neutral(v) for v in value]}
    if isinstance(value, collections.abc.Mapping):
        return {"map": [[neutral(k), neutral(v)] for k, v in value.items()]}
    if isinstance(value, cbor2.CBORTag):
        return {"tag": str(value.tag), "value": neutral(value.value)}
    if isinstance(value, datetime.datetime):
        return {"time": repr(value.timestamp())}
    if isinstance(value, datetime.date):
        return {"date": str((value - datetime.date(1970, 1, 1)).days)}
    if isinstance(value, (set, frozenset)):
        return {"set": [neutral(e) for e in value]}
    if value is cbor2.undefined:
        return {"undefined": True}
    if isinstance(value, cbor2.CBORSimpleValue):
        return {"simple": value.value}
    return {"unknown": repr(value)}


for line in sys.stdin:
    name, item = line.split()
    try:
        print(name, json.dumps(neutral(cbor2.loads(bytes.fromhex(item))), ensure_ascii=False))
    except Exception as error:
        print(name, "error", repr(error))
