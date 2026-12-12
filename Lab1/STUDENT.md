# Lab 1 — Memory access and CPU caches

**Goal** Measure how access order, working-set size, and matrix tile size affect performance.

## Before you run

Predict which array traversal will be fastest at 64 MiB and which order will sum the matrix faster. Give a reason for each prediction. The matrix is row-major, so each row is stored contiguously.

On Linux with `g++`, `gnuplot`, `lscpu`, and `taskset`, run `./Lab1/plot.sh` from the workspace root. The script runs five trials per configuration and saves the medians and plots in `Lab1/results/`.

## Procedure

1. **Access order.** In `memory.csv`, compare sequential, strided, and random traversal at 64 MiB using `ns_per_access`. Which one is fastest, and how does each order use the data fetched in a cache line?
2. **Cache capacity.** Find your L2 and L3 sizes in `hardware.txt`. In `memory.csv`, compare the strided `ns_per_access` at the closest array sizes below and above each capacity. Where does the time rise the most?
3. **Matrix layout.** In `matrix.csv`, record the row-wise and column-wise `median_ms`. Divide the column-wise time by the row-wise time. Explain the ratio using the distance in bytes between successive elements in each inner loop.
4. **Tile size.** In `matrix.csv`, find the fastest tested tile using `median_ms`. How much faster was it than unblocked column-wise traversal?
