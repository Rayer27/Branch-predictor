// tournament.cpp — A per-PC chooser between local and global predictors.
//
// Keep ALL state in storage.h objects declared as members below (Register,
// Table, DirectMappedCache, SetAssocCache). No other member variables, statics,
// globals, containers, or heap allocation. Sizes are your choice; bpsim counts
// the bits and the total must stay within 64 Kbit (check with ./bpsim -s tournament).
#include "predictor.h"

class TournamentPredictor : public BranchPredictor {
  static constexpr unsigned INDEX_BITS = 13;
  static constexpr unsigned INDEX_SHIFT = 7;
  static constexpr uint64_t INDEX_MASK = (1ULL << INDEX_BITS) - 1;
  Table localCounters_{1u << INDEX_BITS, 2, 3, Unsigned, "local counters"};
  Table globalCounters_{1u << INDEX_BITS, 2, 3, Unsigned, "global counters"};
  Table chooser_{1u << INDEX_BITS, 2, 1, Unsigned, "predictor chooser"};
  Register history_{INDEX_BITS, 5, Unsigned, "global history"};

  uint64_t pcIndex(uint64_t pc) const {
    return (pc >> INDEX_SHIFT) & INDEX_MASK;
  }

  uint64_t globalIndex(uint64_t pc) const {
    return pcIndex(pc) ^ static_cast<uint64_t>(history_.get());
  }

 public:
  bool predict(uint64_t pc) override {
    const bool localPrediction = localCounters_.get(pcIndex(pc)) >= 2;
    const bool globalPrediction = globalCounters_.get(globalIndex(pc)) >= 2;
    const bool useGlobal = chooser_.get(pcIndex(pc)) >= 2;
    return useGlobal ? globalPrediction : localPrediction;
  }

  void update(uint64_t pc, bool taken) override {
    const uint64_t localTableIndex = pcIndex(pc);
    const uint64_t globalTableIndex = globalIndex(pc);
    const bool localPrediction = localCounters_.get(localTableIndex) >= 2;
    const bool globalPrediction = globalCounters_.get(globalTableIndex) >= 2;

    if (localPrediction != globalPrediction) {
      if (globalPrediction == taken) {
        chooser_.inc(localTableIndex);
      } else {
        chooser_.dec(localTableIndex);
      }
    }

    if (taken) {
      localCounters_.inc(localTableIndex);
      globalCounters_.inc(globalTableIndex);
    } else {
      localCounters_.dec(localTableIndex);
      globalCounters_.dec(globalTableIndex);
    }
    history_.shiftIn(taken);
  }
};

REGISTER_PREDICTOR("tournament", TournamentPredictor);
