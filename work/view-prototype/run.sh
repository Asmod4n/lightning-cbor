# usage: run.sh <rounds> <seconds for each compiler> <min time>
cd /home/user/lightning-cbor
export ROWS_IN_RANDOM_ORDER=true ROUNDS=$1 ROUND_SECONDS=$2 STEADY_PAIRS=99 MIN_TIME=$3
export OTHERS_DIR=/tmp/claude-0/s/179525844690/scratchpad/flat/others RESULTS_DIR=/tmp/claude-0/s/179525844690/scratchpad/flat/results
# the usual flags, and a warning of g++ inside the header of FlatBuffers is no error
export FLAGS="-std=c++26 -O2 -march=x86-64-v4 -falign-functions=64 -falign-loops=64 -fPIE -DNDEBUG -pipe -Wno-error=null-dereference"
bench/real_time.sh bench/function.sh HEAD HEAD flat
echo "exit $?"
