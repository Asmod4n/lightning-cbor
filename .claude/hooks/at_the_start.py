# Runs when a session starts. It fetches the branch that holds the state and says where the state and the images are.
# Its output stands in the context of the session.
import os, subprocess, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import guard

fetched = subprocess.run(("git", "-C", guard.repository, "fetch", "-q", "origin", "state:state"), capture_output=True, text=True)
print("The state of this repository is state.sql on the branch state. " +
      ("The branch was fetched now." if fetched.returncode == 0 else "The fetch of the branch failed: " + fetched.stderr.strip()))
print("Read it before any work: python3 <(git show state:state.py) in-force")
print("The goals of the owner:")
print("\n".join(guard.the_goals()))
week = 7 * 24 * 3600
for image in ("compiler", "floor", "interop"):
    created = subprocess.run(("podman", "image", "inspect", "--format", "{{.Created.Unix}}", "localhost/%s:latest" % image),
                             capture_output=True, text=True)
    if created.returncode != 0:
        print("The image %s is missing: images/update.sh builds compiler and floor, interop/image.sh builds interop." % image)
