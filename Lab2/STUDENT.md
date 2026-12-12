# Lab 2 — One small page experiment

The program reserves eight pages, numbered 0 to 7. It will write to **pages 2 and 6**. The first write to a fresh page causes a minor page fault as Linux gives that page space in RAM.

- **Demand** prepares zero pages before the run.
- **Complete** prepares all eight pages before the run.
- **Selective** prepares page 2 because it was used in the previous round.

Run `./Lab2/plot.sh` from the workspace root on Linux with `g++` and `gnuplot`. Open `Lab2/results/tradeoffs.png`.

1. When do the two faults happen for demand paging?
2. How many pages does complete preparation keep in RAM?
3. Why does page 6 still cause a fault during the selective run?
