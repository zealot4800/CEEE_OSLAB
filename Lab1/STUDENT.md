# Lab 1 — Memory access and CPU caches

**Goal** Measure how access order and working-set size affect performance, then test a new matrix tile size.

## Before you run

Predict which array traversal will be fastest at 64 MiB and which order will sum the matrix faster. Give a reason for each prediction. The matrix is row-major, so each row is stored contiguously.

On Linux with `g++`, `gnuplot`, `lscpu`, and `taskset`, run `./Lab1/plot.sh` from the workspace root. The script runs five trials per configuration and saves the medians and plots in `Lab1/results/`. Record your baseline numbers before rerunning because the script refreshes these files.

## Procedure

1. **Access order.** In `memory.csv`, compare sequential, strided, and random traversal at 64 MiB using `ns_per_access`. Which one is fastest, and how does each order use the data fetched in a cache line?
2. **Cache capacity.** Find your L2 and L3 sizes in `hardware.txt`. In pointer chasing, each load returns the index of the next load. For each cache, record the pointer-chasing `ns_per_access` at the closest array sizes below and above its capacity. Which boundary is clearer in your measurements?
3. **Matrix layout.** In `matrix.csv`, record the row-wise and column-wise `median_ms`. Divide the column-wise time by the row-wise time. Explain the ratio using the distance in bytes between successive elements in each inner loop.
4. **Tile size.** In `benchmark_matrix`, add a 48 × 48 tile to the existing sweep in `experiment.cpp` and rerun. Compare tiles 32, 48, and 64 using `median_ms` from that run. Which tile was fastest among the three, and how much faster was it than the column-wise baseline?

## Submit

Include your predictions, the C++ change, and **four numbered conclusions**, one per task. For each conclusion, cite your measured values with units and explain what they show.
