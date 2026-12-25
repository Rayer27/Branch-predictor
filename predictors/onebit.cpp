// onebit.cpp — Part A: a table of last outcomes, indexed by low-order PC bits.
//
// Keep ALL state in storage.h objects declared as members below (Register,
// Table, DirectMappedCache, SetAssocCache). No other member variables, statics,
// globals, containers, or heap allocation. Sizes are your choice; bpsim counts
// the bits and the total must stay within 64 Kbit (check with ./bpsim -s onebit).
#include "predictor.h"

class OneBitPredictor : public BranchPredictor {
  static constexpr unsigned INDEX_BITS = 16;
  Table counters_{1u << INDEX_BITS, 1, 1, Unsigned, "counters"};

 public:
  bool predict(uint64_t pc) override {
    const uint64_t index = pc>>6 & ((1ULL << INDEX_BITS) - 1);
    return counters_.get(index) == 1;
  }

  void update(uint64_t pc, bool taken) override {

    const uint64_t index = pc>>6 & ((1ULL << INDEX_BITS) - 1);
    counters_.set(index, taken ? 1 : 0);
  }
};

REGISTER_PREDICTOR("onebit", OneBitPredictor);
