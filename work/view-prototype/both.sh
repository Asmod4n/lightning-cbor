# usage: both.sh <rounds> <seconds for each compiler> <min time>
# The FlatBuffers run with each compiler alone; the bench file stands in the tree only while the run lasts.
S=/tmp/claude-0/s/179525844690/scratchpad/flat
# the first container makes the control group whose real-time budget bench/real_time.sh sets
podman run --rm localhost/compiler true
export ROWS='^(schema|flat)_sensor_(unverified_)?(decode|views|owning|one_view)'
cp $S/flat.cpp /home/user/lightning-cbor/bench/function/flat.cpp
for c in gxx:g++-16 clang:clang++-23; do
	COMPILERS=$c bash $S/run.sh "$@"
done
rm /home/user/lightning-cbor/bench/function/flat.cpp
