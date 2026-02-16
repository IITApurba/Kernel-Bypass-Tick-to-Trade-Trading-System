#!/usr/bin/env sh
# Optional host tuning for Linux (run as root). Reserves 2 MiB huge pages and
# switches the chosen CPUs to the performance governor.
# Usage: sudo scripts/setup_linux.sh [pages] [cpu ...]
set -eu
pages="${1:-1024}"
[ "$#" -gt 0 ] && shift
echo "$pages" > /proc/sys/vm/nr_hugepages
for cpu in "$@"; do
    governor="/sys/devices/system/cpu/cpu$cpu/cpufreq/scaling_governor"
    [ -w "$governor" ] && echo performance > "$governor"
done
grep -i hugepages /proc/meminfo
echo "For isolation, add to the kernel command line: isolcpus=<list> nohz_full=<list> rcu_nocbs=<list>"
