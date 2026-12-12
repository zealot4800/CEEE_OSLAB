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

mkdir -p results
cache_kib=()
cache_levels=()
line_bytes=
# Keep GCC from changing the column-wise benchmark into a row-wise traversal.
cxxflags=(-std=c++17 -O3 -fno-loop-interchange -Wall -Wextra)
shopt -s nullglob
{
    printf 'Benchmark CPU: %s\nElement size: 4 bytes\n' "$cpu"
    sed -n '/^MemTotal:/p' /proc/meminfo
    for cache in /sys/devices/system/cpu/cpu"$cpu"/cache/index*; do
        type=$(< "$cache/type")
        [[ $type != Instruction ]] || continue
        level=$(< "$cache/level")
        size=$(< "$cache/size")
        line=$(< "$cache/coherency_line_size")
        shared=$(< "$cache/shared_cpu_list")
        printf 'L%s %-7s %s, %s-byte line, shared by CPUs %s\n' "$level" "$type" "$size" "$line" "$shared"
        case $size in
            *K) cache_kib+=("${size%K}") ;;
            *M) cache_kib+=("$((${size%M} * 1024))") ;;
            *) echo "Unrecognized cache size: $size" >&2; exit 1 ;;
        esac
        cache_levels+=("L$level")
        if [[ $level == 1 ]]; then
            line_bytes=$line
        fi
    done
    printf '\n'
    lscpu
    printf '\n'
    lscpu -C
    printf '\n'
    g++ --version | sed -n '1p'
    printf 'Build flags: %s\n' "${cxxflags[*]}"
} > results/hardware.txt

if [[ -z $line_bytes ]]; then
    echo "Cannot read L1 data-cache information for CPU $cpu." >&2
    exit 1
fi
taskset -c "$cpu" true
binary=$(mktemp results/.experiment.XXXXXX)
trap 'rm -f -- "$binary"' EXIT
g++ "${cxxflags[@]}" experiment.cpp -o "$binary"

benchmark=(taskset -c "$cpu" "./$binary" "$line_bytes" "${cache_kib[@]}")
events=cycles,instructions,cache-references,cache-misses
printf '\nperf hardware counters\n' >> results/hardware.txt
if command -v perf >/dev/null; then
    if probe=$(perf stat -e "$events" -- true 2>&1); then
        perf stat -e "$events" -- "${benchmark[@]}" 2>> results/hardware.txt
    else
        printf '%s\n' "$probe" >> results/hardware.txt
        "${benchmark[@]}"
    fi
else
    printf 'perf is unavailable.\n' >> results/hardware.txt
    "${benchmark[@]}"
fi

gnuplot -e "caches='${cache_kib[*]}'; levels='${cache_levels[*]}'" /dev/stdin <<'EOF'
set terminal pngcairo size 1100,650 font 'Liberation Sans,13'
set datafile separator comma
set datafile columnheaders
set datafile missing NaN
set border 3 lc rgb '#475569'
set tics nomirror
set grid ytics lc rgb '#e2e8f0'

set output 'results/memory.png'
set title 'Memory access by data array size'
set xlabel 'Data array size'
set ylabel 'Median nanoseconds per access'
set logscale x 2
set logscale y
set offsets graph 0.025, graph 0.025, 0, 0
set format y '%g'
set xtics ('16 KiB' 16, '64 KiB' 64, '256 KiB' 256, '1 MiB' 1024, '4 MiB' 4096, \
           '16 MiB' 16384, '64 MiB' 65536, '256 MiB' 262144, '1 GiB' 1048576)
set key outside bottom center horizontal
do for [i=1:words(caches)] {
    size = real(word(caches, i))
    set arrow i from first size, graph 0 to first size, graph 1 nohead dt 2 lc rgb '#94a3b8' back
    set label i word(levels, i) at first size, graph 1.025 center tc rgb '#475569'
}
set style line 1 lc rgb '#0072b2' lw 2 pt 7
set style line 2 lc rgb '#d55e00' lw 2 pt 5
set style line 3 lc rgb '#009e73' lw 2 pt 9
set style line 4 lc rgb '#8b42a5' lw 2 pt 13
array patterns[4] = ['Sequential', 'Random', 'Strided', 'Pointer chasing']
plot for [i=1:4] 'results/memory.csv' \
     using 1:(strcol(2) eq patterns[i] ? $5 : NaN) \
     with linespoints ls i title patterns[i]

set output 'results/matrix.png'
unset logscale
unset arrow
unset label
unset key
set title 'Matrix traversal (4096 x 4096)'
set xlabel 'Traversal method (B = block side in elements)'
set ylabel 'Median execution time (ms)'
set xtics auto
set yrange [0:*]
set offsets 0, 0, graph 0.08, 0
set boxwidth 0.72
set style fill solid 0.85 noborder
plot 'results/matrix.csv' using 0:4:xticlabels(1) with boxes lc rgb '#0072b2', \
     '' using 0:4:(sprintf('%.1f', $4)) with labels offset 0,0.7 tc rgb '#334155'
EOF

printf 'Results and plots written to Lab1/results/\n'
