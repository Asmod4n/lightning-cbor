# usage: in_place.sh <rounds> <seconds for each compiler> <min time>
# The reads that copy nothing, each compiler alone; the bench file stands in the tree only while the run lasts.
S=/tmp/claude-0/s/179525844690/scratchpad/flat
mkdir -p $S/in_place
podman run --rm localhost/compiler true
cd /home/user/lightning-cbor
export ROWS='^sum_' ROWS_IN_RANDOM_ORDER=true ROUNDS=$1 ROUND_SECONDS=$2 STEADY_PAIRS=99 MIN_TIME=$3
export OTHERS_DIR=$S/others RESULTS_DIR=$S/in_place
cp $S/in_place.cpp bench/function/in_place.cpp
for c in gxx:g++-16 clang:clang++-23; do
	COMPILERS=$c bench/real_time.sh bench/function.sh HEAD HEAD in_place
	echo "exit $?"
done
rm bench/function/in_place.cpp
