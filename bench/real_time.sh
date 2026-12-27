#!/bin/bash
# usage: bench/real_time.sh <command> [argument...]
# Runs a bench while a container may take real time with no pause, and puts the limits of the machine back after it.
# The kernel stops a real-time process for the rest of each second when its budget is used, and a container has no
# budget at first. The bench reads the time of the clock, so such a stop would stand in the result.
# It needs root and the first version of the control groups. It changes the whole machine as long as it runs.
set -eu
[ $# -ge 1 ] || { echo "usage: $0 <command> [argument...]" >&2; exit 2; }
limit_of_the_machine=/proc/sys/kernel/sched_rt_runtime_us
groups=/sys/fs/cgroup/cpu
no_limit=-1
whole_period=$(cat "$groups/cpu.rt_period_us")
for file in "$limit_of_the_machine" "$groups/cpu.rt_runtime_us" "$groups/libpod_parent/cpu.rt_runtime_us"; do
	[ -w "$file" ] || { echo "cannot write $file; no run was made" >&2; exit 2; }
done
machine_before=$(cat "$limit_of_the_machine")
groups_before=$(cat "$groups/cpu.rt_runtime_us")
put_the_limits_back() {
	echo 0 > "$groups/libpod_parent/cpu.rt_runtime_us"
	echo "$groups_before" > "$groups/cpu.rt_runtime_us"
	echo "$machine_before" > "$limit_of_the_machine"
}
trap put_the_limits_back EXIT
trap 'exit 130' INT TERM
echo "$no_limit" > "$limit_of_the_machine"
echo "$whole_period" > "$groups/cpu.rt_runtime_us"
echo "$whole_period" > "$groups/libpod_parent/cpu.rt_runtime_us"
BENCH_REAL_TIME_BUDGET=$whole_period "$@"
