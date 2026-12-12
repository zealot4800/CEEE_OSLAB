# Lab 1 — Memory access and CPU caches

**How do access order and working-set size affect memory performance?**

[Student handout](STUDENT.md)

The C++ benchmark times array traversal from 16 KiB to 64 MiB and sums a 4096 × 4096 matrix in different orders. The results use medians of five trials. This machine denied access to `perf` counters.

## Four conclusions

1. **Access order affects throughput.** At 64 MiB, sequential, strided, and random traversal took **0.18, 2.22, and 4.86 ns per element**, respectively. Sequential traversal can use neighboring values from the same cache line.
2. **Pointer chasing reveals approximate cache boundaries.** Time rose from **0.87 to 1.28 ns** between 48 and 60 KiB and from **3.88 to 6.71 ns** between 1.5 and 2.5 MiB. The rise around the shared 36 MiB L3 cache was more gradual.
3. **Row-wise traversal suits a row-major matrix.** Summing the same elements took **3.14 ms row-wise** and **85.32 ms column-wise**. Consecutive row-wise accesses were 4 bytes apart, compared with 16 KiB column-wise.
4. **Blocking speeds up column-wise traversal, and tile size matters.** The best tested tile, **16 × 16**, took **4.58 ms**, an **18.62× speedup** over unblocked column-wise traversal. The 1024 × 1024 tile took **47.69 ms**.

## Run and inspect

Run `./Lab1/plot.sh` from the workspace root with Linux, `g++`, and `gnuplot`.

[Array plot](results/memory.png) · [Matrix plot](results/matrix.png) · [Array CSV](results/memory.csv) · [Matrix CSV](results/matrix.csv) · [Hardware](results/hardware.txt)
