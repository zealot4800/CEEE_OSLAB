# Lab 2 — Selective memory pre-allocation

**When does preparing predicted pages reduce runtime faults enough to justify the time and memory it costs?**

[Student handout](STUDENT.md)

The C++ benchmark replays identical traces on fresh 64 MiB mappings under demand paging, complete pre-allocation, and selective pre-allocation based on four past rounds. It records minor faults by phase, resident memory, and total time. The results below use five-trial medians at 25% access density.

## Four conclusions

1. **Pages get physical backing on first write.** A fresh 64 MiB mapping had **zero resident bytes**. Writing to 4,096 of its 4 KiB pages under demand paging used **16 MiB** and triggered **4,096 runtime minor faults**.
2. **Complete pre-allocation moves faults into preparation.** Touching every page produced **16,384 preparation faults**, **zero runtime faults**, and **64 MiB** of resident memory.
3. **Selective pre-allocation depends on predictable page use.** For the repeated sequential workload, it reached **zero runtime faults** with **16 MiB** resident. After the dynamic workload shifted to new pages, it still incurred **4,096 runtime faults** at every tested threshold.
4. **Faster execution can cost more time overall.** For the hotspot workload, a 25% prediction threshold cut the execution phase from **2.48 ms to 1.63 ms**. Prediction and preparation brought total time to **5.42 ms**, compared with **2.48 ms** under demand paging.

## Run and inspect

Run `./"Lab 2"/plot.sh` from the workspace root with Linux, `g++`, and `gnuplot`.

[Fault plot](results/density.png) · [Trade-off plot](results/tradeoffs.png) · [Summary CSV](results/summary.csv) · [Individual trials](results/trials.csv) · [Hardware](results/hardware.txt)
