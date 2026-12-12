# Lab 1 — Memory access and CPU caches

**How do access order and working-set size affect memory performance?**

[Student handout](STUDENT.md)

The C++ benchmark times array traversal from 16 KiB to 64 MiB and sums a 4096 × 4096 matrix in different orders. The results use medians of five trials. This machine denied access to `perf` counters.

## Three conclusions

1. **Access order affects throughput.** At 64 MiB, sequential, strided, and random traversal took **0.18, 2.02, and 4.43 ns per element**, respectively. Sequential traversal can use neighboring values from the same cache line.
2. **Larger arrays can take longer to read.** Strided time rose from **0.22 to 0.73 ns per access** between 1.5 and 2.5 MiB near L2, and from **1.29 to 1.64 ns per access** between 27 and 45 MiB around L3.
3. **Blocking speeds up column-wise traversal, and tile size matters.** The best tested tile, **16 × 16**, took **3.86 ms**, a **19.18× speedup** over unblocked column-wise traversal. The 1024 × 1024 tile took **43.35 ms**.

## Run and inspect

Run `./Lab1/plot.sh` from the workspace root with Linux, `g++`, and `gnuplot`.

The script generates `memory.csv`, `matrix.csv`, their plots, and `hardware.txt` in `Lab1/results/`.
