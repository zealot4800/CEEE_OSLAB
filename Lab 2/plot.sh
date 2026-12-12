#!/usr/bin/env bash
set -euo pipefail
export LC_ALL=C
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"

cpu=${CPU:-}
if [[ -z $cpu ]]; then
    while read -r key value _; do
        if [[ $key == Cpus_allowed_list: ]]; then
            cpu=${value%%[-,]*}
            break
        fi
    done < /proc/self/status
fi
if [[ ! $cpu =~ ^[0-9]+$ ]]; then
    echo 'Set CPU to one logical CPU number.' >&2
    exit 1
fi
taskset -c "$cpu" true

mkdir -p results
{
    printf 'Benchmark CPU: %s\n' "$cpu"
    uname -sr
    lscpu | sed -n '/^Architecture:\|^CPU(s):\|^Model name:/p'
    printf 'Base page size: %s bytes\n' "$(getconf PAGESIZE)"
    sed -n '/^MemTotal:\|^MemAvailable:\|^SwapTotal:/p' /proc/meminfo
    if [[ -r /sys/kernel/mm/transparent_hugepage/enabled ]]; then
        printf 'System transparent huge pages: %s\n' "$(< /sys/kernel/mm/transparent_hugepage/enabled)"
    fi
    g++ --version | sed -n '1p'
    printf 'Build flags: -std=c++17 -O3 -Wall -Wextra\n'
} > results/hardware.txt

binary=$(mktemp results/.experiment.XXXXXX)
trap 'rm -f -- "$binary"' EXIT
g++ -std=c++17 -O3 -Wall -Wextra experiment.cpp -o "$binary"
taskset -c "$cpu" "./$binary"

gnuplot <<'EOF'
set terminal pngcairo size 1200,770 font 'Liberation Sans,12'
set datafile separator comma
set datafile columnheaders
set datafile missing NaN
set border 3 lc rgb '#475569'
set tics nomirror
set grid ytics lc rgb '#e2e8f0'
set style line 1 lc rgb '#0072b2' lw 2 pt 7
set style line 2 lc rgb '#d55e00' lw 2 pt 5
set style line 3 lc rgb '#009e73' lw 2 pt 9

data = 'results/summary.csv'
array workloads[4] = ['Sequential', 'Random', 'Hotspot', 'Dynamic']
array policies[3] = ['Demand', 'Complete', 'Selective']
set output 'results/density.png'
set multiplot layout 2,2 title 'Runtime minor faults by workload and access density' font ',17'
set xlabel 'Distinct pages accessed'
set ylabel 'Median runtime minor faults'
set xrange [5:105]
set yrange [0:*]
set xtics ('10%%' 10, '25%%' 25, '50%%' 50, '75%%' 75, '100%%' 100)
do for [w=1:4] {
    set title workloads[w]
    if (w == 1) { set key top left }
    if (w != 1) { unset key }
    plot for [p=1:3] data using \
        (strcol("workload") eq workloads[w] && strcol("policy") eq policies[p] && \
         (p != 3 || column("threshold_pct") == 50) ? column("density_pct") : NaN): \
        (column("execution_minor")) with linespoints ls p \
        title (p == 3 ? 'Selective at 50%' : policies[p])
}
unset multiplot

slot(x) = strcol("workload") eq "Hotspot" && column("density_pct") == 25 ? \
    (strcol("policy") eq "Demand" ? 0 : strcol("policy") eq "Complete" ? 1 : \
     1 + column("threshold_pct") / 25) : NaN
set output 'results/tradeoffs.png'
set multiplot layout 2,2 title 'Pre-allocation trade-offs for the hotspot workload at 25% access density' font ',17'
set xlabel 'Policy or selective prediction threshold'
set xrange [-0.55:5.55]
set xtics ('Demand' 0, 'Complete' 1, '25%%' 2, '50%%' 3, '75%%' 4, '100%%' 5)
set style fill solid 0.82 noborder
set key top right

set title 'Minor faults by phase'
set ylabel 'Median minor faults'
set boxwidth 0.30
plot data using (slot(0)-0.16):(column("preparation_minor")) with boxes lc rgb '#d55e00' title 'Preparation', \
     '' using (slot(0)+0.16):(column("execution_minor")) with boxes lc rgb '#0072b2' title 'Execution'

set title 'Resident memory after execution'
set ylabel 'Median resident MiB'
set boxwidth 0.55
plot data using (slot(0)):(column("rss_final_kib")/1024) with boxes lc rgb '#d55e00' title 'Unused', \
     '' using (slot(0)):((column("rss_final_kib")-column("unused_kib"))/1024) \
     with boxes lc rgb '#009e73' title 'Useful'

set title 'Total time including prediction and preparation'
set ylabel 'Time in milliseconds'
plot data using (slot(0)):(column("total_ms")):(column("total_ms_min")):(column("total_ms_max")) \
     with yerrorbars ls 1 title 'Median and min-max'

set title 'Prediction quality'
set ylabel 'Median precision or recall (%)'
set yrange [0:105]
set key bottom right
plot data using (slot(0)>1 ? slot(0) : NaN):(column("precision_pct")) \
     with linespoints ls 3 title 'Precision', \
     '' using (slot(0)>1 ? slot(0) : NaN):(column("recall_pct")) \
     with linespoints ls 1 title 'Recall'
unset multiplot
EOF

printf 'Results and plots written to Lab 2/results/\n'
