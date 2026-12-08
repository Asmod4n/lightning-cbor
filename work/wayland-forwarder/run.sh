set -u
cd /f
g++-16 -std=c++26 -freflection -O2 -Wall -Wextra $FLAGS -I/w/include -I/w/third_party/simdutf/include forwarder.cpp -o forwarder 2> forwarder.err || { grep -m8 "error" forwarder.err | cut -c1-240; exit 1; }
g++-16 -std=c++23 -O2 -Wall -Wextra frames.cpp -o frames -lwayland-client 2> frames.err || { grep -m8 "error" frames.err | cut -c1-240; exit 1; }
export XDG_RUNTIME_DIR=/tmp/xdg
mkdir -p $XDG_RUNTIME_DIR && chmod 700 $XDG_RUNTIME_DIR
weston --backend=headless --socket=real --idle-time=0 > weston.log 2>&1 &
for i in 1 2 3 4 5 6 7 8 9 10; do [ -S $XDG_RUNTIME_DIR/real ] && break; sleep 0.3; done
[ -S $XDG_RUNTIME_DIR/real ] || { echo "weston did not start"; tail -5 weston.log; exit 1; }
echo "== direct to the compositor"
WAYLAND_DISPLAY=real ./frames 2
echo "== through the two processes"
./forwarder far $XDG_RUNTIME_DIR/link $XDG_RUNTIME_DIR/real 2> far.log &
for i in 1 2 3 4 5 6 7 8 9 10; do [ -S $XDG_RUNTIME_DIR/link ] && break; sleep 0.1; done
./forwarder near $XDG_RUNTIME_DIR/near $XDG_RUNTIME_DIR/link 2> near.log &
for i in 1 2 3 4 5 6 7 8 9 10; do [ -S $XDG_RUNTIME_DIR/near ] && break; sleep 0.1; done
WAYLAND_DISPLAY=near ./frames 2
wait %2 %3
cat near.log far.log
echo "== a client of weston through the two processes"
rm /tmp/xdg/near /tmp/xdg/link
./forwarder far $XDG_RUNTIME_DIR/link $XDG_RUNTIME_DIR/real 2> far.log &
for i in 1 2 3 4 5 6 7 8 9 10; do [ -S $XDG_RUNTIME_DIR/link ] && break; sleep 0.1; done
./forwarder near $XDG_RUNTIME_DIR/near $XDG_RUNTIME_DIR/link 2> near.log &
for i in 1 2 3 4 5 6 7 8 9 10; do [ -S $XDG_RUNTIME_DIR/near ] && break; sleep 0.1; done
WAYLAND_DISPLAY=near timeout 3 weston-simple-shm > simple.log 2>&1; echo "weston-simple-shm ended with $? (124 says: it ran until the timeout)"
head -3 simple.log
wait %4 %5
cat near.log far.log
