#!/bin/bash
# Makes the tools of typed-userland ready for a session. Where they are there and work, it does nothing.
# The program is always /home/user/typed-userland-tools/build/typed-userland, and the clone is /home/user/typed-userland.
# The clone is only read. To take its newest state: git -C /home/user/typed-userland pull, then this script with "again".
set -eu
if [ "${1:-}" != again ] && /home/user/typed-userland-tools/build/typed-userland uname > /tmp/typed-userland.log 2>&1; then
	echo "typed-userland is there"
else
	[ -d /home/user/typed-userland ] || git clone --depth 1 https://github.com/Asmod4n/typed-userland.git /home/user/typed-userland
	podman image exists localhost/typed-userland-build || podman build -t localhost/typed-userland-build /home/user/typed-userland-tools
	podman run --rm --network none -v /home/user/lightning-cbor:/home/user/lightning-cbor:ro,z \
		-v /home/user/typed-userland:/home/user/typed-userland:ro,z \
		-v /home/user/typed-userland-tools:/home/user/typed-userland-tools:z \
		localhost/typed-userland-build bash /home/user/typed-userland-tools/build.sh
	echo "typed-userland is built"
fi
ln -sf /home/user/typed-userland-tools/build/typed-userland /usr/local/bin/typed-userland
ln -sf typed-userland /usr/local/bin/where
ln -sf typed-userland /usr/local/bin/show
ln -sf typed-userland /usr/local/bin/tuql
