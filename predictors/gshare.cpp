// gshare.cpp — Part A: global history XOR PC indexes a table of 2-bit counters.
//
// Keep ALL state in storage.h objects declared as members below (Register,
// Table, DirectMappedCache, SetAssocCache). No other member variables, statics,
// globals, containers, or heap allocation. Sizes are your choice; bpsim counts
// the bits and the total must stay within 64 Kbit (check with ./bpsim -s gshare).
#include "predictor.h"

class GsharePredictor : public BranchPredictor {
  static constexpr unsigned INDEX_BITS = 14;
  static constexpr unsigned INDEX_SHIFT = 7;
  Table counters_{1u << INDEX_BITS, 2, 3, Unsigned, "counters"};
  Register history_{INDEX_BITS, 5, Unsigned, "global history"};

  uint64_t index(uint64_t pc) const {
    const uint64_t pcIndex = (pc >> INDEX_SHIFT) & ((1ULL << INDEX_BITS) - 1);
    return pcIndex ^ static_cast<uint64_t>(history_.get());
  }

 public:
  bool predict(uint64_t pc) override {
    return counters_.get(index(pc)) >= 2;
  }

  void update(uint64_t pc, bool taken) override {
    const uint64_t tableIndex = index(pc);
    if (taken) {
      counters_.inc(tableIndex);
    } else {
      counters_.dec(tableIndex);
    }
    history_.shiftIn(taken);
  }
};

REGISTER_PREDICTOR("gshare", GsharePredictor);
