# Writes index.html: page.html with both modules and the context of the build in it.
# usage: write_the_page.py <page.html> <directory of the build>
import base64
import json
import sys
from pathlib import Path

page, out = Path(sys.argv[1]), Path(sys.argv[2])
build = {
    "commit_a": (out / "a" / "id").read_text().strip(),
    "commit_b": (out / "b" / "id").read_text().strip(),
    "flags": (out / "flags").read_text().strip(),
    "compiler": (out / "compiler").read_text().strip(),
    "module_a": base64.b64encode((out / "a.wasm").read_bytes()).decode(),
    "module_b": base64.b64encode((out / "b.wasm").read_bytes()).decode(),
}
place = "/*BUILD*/null"
text = page.read_text()
if text.count(place) != 1:
    sys.exit(f"{page}: the place for the build is not there exactly once")
(out / "index.html").write_text(text.replace(place, json.dumps(build)))
