# Lab 2 — When does a page get RAM?

[Student handout](STUDENT.md)

The program reserves **eight pages** and writes to **pages 2 and 6**. On the first write to a fresh page, Linux gives it space in RAM. This causes a minor page fault.

The benchmark starts each run with a fresh mapping. Selective preparation uses page 2 from the previous round.

| Policy | Faults before the run | Faults during the run | Pages in RAM after the run |
| --- | ---: | ---: | ---: |
| Demand | 0 | 2 | 2 |
| Complete | 8 | 0 | 8 |
| Selective | 1 | 1 | 2 |

Demand prepares pages as the program uses them. Complete prepares every page upfront. Selective prepares page 2 upfront and leaves page 6 to be set up during the run.

Run `./Lab2/plot.sh` from the workspace root on Linux with `g++` and `gnuplot`. It saves the median of five trials in `results/summary.csv` and generates `results/tradeoffs.png`.
