# lightning-cbor

The state of this repository is the file `state.sql` on the branch `state`.
It holds the goals, the decisions of the owner, the facts, the lessons and
the tasks. A session reads it before any work.

```
git fetch origin state:state
python3 <(git show state:state.py) in-force
python3 <(git show state:state.py) read "SELECT key, text FROM decision WHERE topic = 'wire and types'"
python3 <(git show state:state.py) write "commit message" <<< "SQL statements"
git push origin state
```

- The tables are `goal`, `decision`, `lesson`, `fact` and `task`. A session
  asks them by topic.
- Only `state.py` writes `state.sql`.
- The branches are `main`, `state` and `dev`. The work stands on `dev`.
- A session pushes `state` after each change, and `dev` when the tests are
  green.
- This file is the only Markdown file of the repository.
- `images/update.sh` builds the images of the compilers; `interop/image.sh` builds the image of the other libraries.
- `.claude/settings.json` names the guards: checks that stop a session at the moment of a known mistake.
