# Lab 2 — Selective memory pre-allocation

**Goal** Measure when preparing pages saves execution time and what it costs in memory and total time.

## Before you run

Demand paging writes pages as the workload reaches them. Complete pre-allocation writes every page up front. Selective pre-allocation writes pages chosen from past access patterns. For a 64 MiB mapping where the workload uses 25% of its pages, predict which policy produces the fewest execution faults and which uses the most resident memory. Give a reason for each prediction.

On Linux with `g++`, `gnuplot`, `lscpu`, and `taskset`, run `./"Lab 2"/plot.sh` from the workspace root. Use `summary.csv` in `Lab 2/results/` and filter to `density_pct = 25` for all four tasks. This means the workload writes to one quarter of the mapping’s distinct pages. Each run refreshes the CSVs and plots, so record your baseline figures before changing the code.

## Procedure

1. **First write.** For `Sequential` with `Demand`, record `virtual_kib`, `rss_initial_kib`, `rss_final_kib`, and `execution_minor`. What happens to resident memory when pages are first written?
2. **When faults happen.** For `Sequential`, compare `Demand` and `Complete` using `preparation_minor`, `execution_minor`, and `rss_final_kib`. Where do faults occur under each policy, and how much resident memory does each use?
3. **Prediction under a workload shift.** Compare `Selective` at a 50% threshold against `Demand` for both `Sequential` and `Dynamic`. Use `execution_minor` and the selective `recall_pct` to explain why the predictor helps one workload more than the other.
4. **Prediction cost.** In `predict` in `experiment.cpp`, give each history round one vote and update the maximum possible score in the threshold test. Rerun and compare the two predictors on `Hotspot` at the 50% threshold using `execution_minor`, `rss_final_kib`, `execution_ms`, and `total_ms`. Which predictor would you use if time from prediction through execution matters most?

## Submit

Include your predictions, the C++ change, and **four numbered conclusions**, one per task. For each conclusion, cite measurements with units and explain what they show.
