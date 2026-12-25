// twobit.cpp — Part A: a table of 2-bit saturating counters, indexed by PC (bimodal).
//
// Keep ALL state in storage.h objects declared as members below (Register,
// Table, DirectMappedCache, SetAssocCache). No other member variables, statics,
// globals, containers, or heap allocation. Sizes are your choice; bpsim counts
// the bits and the total must stay within 64 Kbit (check with ./bpsim -s twobit).
#include "predictor.h"

class TwoBitPredictor : public BranchPredictor {
  static constexpr unsigned INDEX_BITS = 15;
  static constexpr unsigned INDEX_SHIFT =7;
  Table counters_{1u << INDEX_BITS, 2, 3, Unsigned, "counters"};

 public:
  bool predict(uint64_t pc) override {
    const uint64_t index = (pc >> INDEX_SHIFT) & ((1ULL << INDEX_BITS) - 1);
    return counters_.get(index) >= 2;
  }

  void update(uint64_t pc, bool taken) override {
    const uint64_t index = (pc >> INDEX_SHIFT) & ((1ULL << INDEX_BITS) - 1);
    if (taken) {
      counters_.inc(index);
    } else {
      counters_.dec(index);
    }
  }
};

REGISTER_PREDICTOR("twobit", TwoBitPredictor);
