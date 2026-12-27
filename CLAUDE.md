# lightning-cbor

A header-only C++ library that reads and writes CBOR into plain C++ types.

A session starts with these three commands, and reads nothing else before them:

```
echo guard 2>/dev/null
git fetch origin state:state
python3 <(git show state:state.py) in-force
```

- If a guard stops the first command, the guards run. The goals and the start then already stand in the context,
  from the hook of the start.
- If the first command prints `guard`, the guards of `.claude/settings.json` do not run. The session tells the owner
  at once. The guards run only in a session that was started on this repository alone.
- The third command prints the goals, where the work stands, and the essence of each topic.
- The state is the file `state.sql` on the branch `state`. Its tables are `goal`, `decision`, `fact`, `lesson` and
  `task`. A session reads a topic when its work needs it:
  `python3 <(git show state:state.py) read "SELECT text FROM decision WHERE topic = 'wire and types'"`
- A session writes the state with `python3 <(git show state:state.py) write "commit message" <<< "SQL statements"` and
  then `git push origin state`. Only `state.py` writes `state.sql`.
- Files of open work that are no part of the library stand in `work/` of the branch `state`:
  `git show state:work/CONTENTS.txt`.
- The branches are `main`, `state` and `dev`. The work stands on `dev`. A session pushes `state` after each change,
  and `dev` when the tests are green.
- This file, README.md and SECURITY.md are the only Markdown files of the repository.
- `images/update.sh` builds the images of the compilers; `interop/image.sh` builds the image of the other libraries.
