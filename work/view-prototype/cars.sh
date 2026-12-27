# The car sales block of dev with today's code, cbor::schema and FlatBuffers only, each compiler alone.
S=/tmp/claude-0/s/179525844690/scratchpad/flat
mkdir -p $S/others/carsales $S/cars
cp /home/user/asmod4n/mbedded-cbor/bench/cars.json $S/others/carsales/
podman run --rm localhost/compiler true
cd /home/user/lightning-cbor
export ROWS='^(schema|flatbuffers)_(write|one_member|one_member_unverified|one_member_verified|every_member.*)$'
export ROWS_IN_RANDOM_ORDER=true ROUNDS=60 ROUND_SECONDS=80 STEADY_PAIRS=99 MIN_TIME=0.03s
export OTHERS_DIR=$S/others RESULTS_DIR=$S/cars
for c in gxx:g++-16 clang:clang++-23; do
	COMPILERS=$c bench/real_time.sh bench/function.sh HEAD HEAD carsales
	echo "exit $?"
done
