#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
mkdir -p results

binary=$(mktemp results/.experiment.XXXXXX)
trap 'rm -f -- "$binary"' EXIT
g++ -std=c++17 -O3 -Wall -Wextra experiment.cpp -o "$binary"
"./$binary"

gnuplot <<'GNUPLOT'
set terminal pngcairo size 1000,440 font 'Liberation Sans,13'
set output 'results/tradeoffs.png'
set datafile separator comma
set datafile columnheaders
set style data histograms
set style histogram clustered gap 1
set style fill solid 0.85 noborder
set boxwidth 0.75
set border 3 lc rgb '#475569'
set tics nomirror
set grid ytics lc rgb '#e2e8f0'
set yrange [0:9]
set ytics 0,2,8
set multiplot layout 1,2
set title 'When page faults occur'
set ylabel 'Minor faults'
set key top right
plot 'results/summary.csv' using 4:xticlabels(1) lc rgb '#d55e00' title 'Before run', \
     '' using 5 lc rgb '#0072b2' title 'During run'
set title 'Memory after the run'
set ylabel 'Pages in RAM'
unset key
plot 'results/summary.csv' using 6:xticlabels(1) lc rgb '#087f78'
unset multiplot
GNUPLOT

printf 'Results written to Lab2/results/summary.csv and tradeoffs.png\n'
