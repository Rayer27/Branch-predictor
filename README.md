# Branch Predictors

Five hardware branch predictors in C++, each built to fit a fixed **64 Kbit (65,536-bit)
storage budget** — the whole exercise is about how much prediction accuracy you can buy
with a very small, fixed amount of RAM, and how to spend every bit well. A branch
predictor guesses, before a conditional branch resolves, whether it will be taken, so
the CPU can keep its pipeline full; a wrong guess wastes work.

Course project for **COL7001**, by **Vraj Nasit**. The simulator counts the bits each
design uses and reports its misprediction rate.

## Results

Measured by the course simulator. **MPKI** is mispredictions per 1,000 instructions
(lower is better); accuracy is over all branches. "Bits" is the storage the design
actually uses, out of the 65,536-bit budget.

| Predictor | Bits used | MPKI | Accuracy |
|---|---|---|---|
| One-bit | 65,536 | 70.60 | 64.70% |
| Two-bit (bimodal) | 65,536 | 47.48 | 76.27% |
| Gshare | 32,782 | 32.03 | 83.99% |
| Tournament | 57,358 | 26.75 | 86.63% |
| **Mine (TAGE + loop)** | **61,251** | **22.36** | **88.82%** |

The jump from one-bit to two-bit is free — same bits, far fewer mistakes, because a
2-bit counter has to be wrong twice before it flips. Gshare then beats both while using
**half** the storage, by folding global history into the index. The custom predictor
roughly halves the tournament's MPKI again within the same budget. The full reasoning,
the storage-vs-accuracy and history-length sweeps, and the bit layout of every table are
in [`report.pdf`](report.pdf).

## The predictors

| File | Idea | Storage spent on |
|---|---|---|
| `predictors/onebit.cpp` | Last outcome per PC | one 16-bit-indexed table of 1-bit entries |
| `predictors/twobit.cpp` | 2-bit saturating counters (bimodal) | one table of 2-bit counters |
| `predictors/gshare.cpp` | PC XOR global history indexes the counters | counters + a 14-bit history register |
| `predictors/tournament.cpp` | Local and global predictors with a per-PC chooser | three counter tables + history |
| `predictors/mine.cpp` | TAGE (6 tagged, geometric-history tables) plus a loop predictor | tagged tables, a bimodal fallback, and a set-associative loop tracker |

**`mine.cpp`** is the main work. It is a TAGE-style predictor: six tagged tables look at
geometrically increasing slices of global history ({4, 8, 15, 26, 42, 63} outcomes); the
longest table whose tag matches provides the prediction, the next match is the backup,
and a plain bimodal table is the fallback when nothing matches. On a misprediction it
allocates a slot in a longer-history table, and 2-bit "usefulness" counters protect
entries that earn their keep. On top sits a **loop predictor** — a set-associative,
LRU cache that learns how many iterations a loop branch repeats before it flips, and
predicts the exit — plus a small confidence mechanism that decides, per branch, whether
to trust the loop predictor, the matched table, or its backup.

Every design keeps **all** of its state in the simulator's storage primitives (`Table`,
`Register`, `DirectMappedCache`, `SetAssocCache`) — no globals, no heap — so the
simulator can count the bits and enforce the 64 Kbit cap.

## Building and running

These five files are **predictor implementations**, not a standalone program. They plug
into the **COL7001 `bpsim` framework**, which provides `predictor.h`, the storage
primitives (`storage.h`), the branch traces, and the simulator itself. That framework is
not included here.

To run them, drop each file into the framework's `predictors/` directory and use its
simulator, for example:

```
make
./bpsim -s mine          # report the storage mine.cpp uses (must be <= 65,536 bits)
./bpsim mine <trace>     # run the predictor over a trace and print MPKI / accuracy
```

(Exact commands come from the assignment handout.) Each file registers itself with
`REGISTER_PREDICTOR("<name>", …)`, so the simulator runs it by that name.

## License

MIT, see [`LICENSE`](LICENSE). The `bpsim` framework and traces are the course's and are
not part of this repository.
