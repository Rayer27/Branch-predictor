#include "predictor.h"

class MyPredictor : public BranchPredictor {
  // Helpers
  static uint64_t lower_bit(unsigned n) { return (1ULL << n) - 1; }
  static uint64_t hashing(uint64_t pc, unsigned n) { return (pc ^ (pc >> n) ^ (pc >> 2 * n)) & lower_bit(n); }
  static uint64_t field(uint64_t v, unsigned low, unsigned n) { return (v >> low) & lower_bit(n); }
  // one step of a saturating counter between 0 and max
  static uint64_t step(uint64_t v, bool up, uint64_t max) { return up ? (v < max ? v + 1 : max) : (v > 0 ? v - 1 : 0); }

  // Fallback counters (TAGE's base): one 3-bit counter per branch, used when no table recognises it
  static constexpr unsigned FALLBACK_BITS = 12;
  Table fallback_{1u << FALLBACK_BITS, 3, (1 << 3) - 1, Unsigned, "fallback counters"};

  // History table (TAGE): 6 tagged tables, each one looking at a longer slice of recent outcomes
  // record = vote (3, taken if >= 4) | worth (2) | check (8)
  static constexpr unsigned no_table = 6, SLOT_BITS = 9, CHECK_BITS = 8, WORTH_AT = CHECK_BITS, VOTE_AT = CHECK_BITS + 2;
  static constexpr unsigned SLICE[no_table] = {4, 8, 15, 26, 42, 63};
  Table T1_{1u << SLOT_BITS, VOTE_AT + 3, 4 << VOTE_AT, Unsigned, "history table 1"};
  Table T2_{1u << SLOT_BITS, VOTE_AT + 3, 4 << VOTE_AT, Unsigned, "history table 2"};
  Table T3_{1u << SLOT_BITS, VOTE_AT + 3, 4 << VOTE_AT, Unsigned, "history table 3"};
  Table T4_{1u << SLOT_BITS, VOTE_AT + 3, 4 << VOTE_AT, Unsigned, "history table 4"};
  Table T5_{1u << SLOT_BITS, VOTE_AT + 3, 4 << VOTE_AT, Unsigned, "history table 5"};
  Table T6_{1u << SLOT_BITS, VOTE_AT + 3, 4 << VOTE_AT, Unsigned, "history table 6"};
  Register recentOutcomes_{63, 0, Unsigned, "recent outcomes"};
  Register trustBackup_{4, 8, Unsigned, "trust backup on fresh record"};

  Table& table(unsigned t) {
    switch (t) { case 0: return T1_; case 1: return T2_; case 2: return T3_;
                 case 3: return T4_; case 4: return T5_; default: return T6_; }
  }
  // squeeze the newest `length` outcomes into n bits by XOR-ing n-bit chunks together
  uint64_t squeeze(unsigned length, unsigned n) const {
    const uint64_t outcomes = uint64_t(recentOutcomes_.get()) & lower_bit(length);
    uint64_t squeezed = 0;
    for (unsigned i = 0; i < length; i += n) squeezed ^= outcomes >> i;
    return squeezed & lower_bit(n);
  }
  uint64_t slot(unsigned t, uint64_t pc) const {
    return (hashing(pc, SLOT_BITS) ^ (pc >> (SLOT_BITS - t)) ^ squeeze(SLICE[t], SLOT_BITS)) & lower_bit(SLOT_BITS);
  }
  uint64_t check(unsigned t, uint64_t pc) const {
    return (hashing(pc >> 2, CHECK_BITS) ^ squeeze(SLICE[t], CHECK_BITS) ^ (squeeze(SLICE[t], CHECK_BITS - 1) << 1)) & lower_bit(CHECK_BITS);
  }
  uint64_t record(unsigned t, uint64_t pc) { return uint64_t(table(t).get(slot(t, pc))); }
  void setRecord(unsigned t, uint64_t pc, uint64_t chk, uint64_t worth, uint64_t vote) {
    table(t).set(slot(t, pc), int64_t(vote << VOTE_AT | worth << WORTH_AT | chk));
  }
  // main table = longest-slice table whose check matches, backup = the next match (or the fallback counters)
  bool tableGuess(uint64_t pc, int& mainTable, bool& mainGuess, bool& backupGuess, bool& fresh) {
    int backupTable = mainTable = -1;
    for (int t = no_table - 1; t >= 0 && backupTable < 0; --t)
      if (field(record(unsigned(t), pc), 0, CHECK_BITS) == check(unsigned(t), pc)) (mainTable < 0 ? mainTable : backupTable) = t;
    backupGuess = backupTable >= 0 ? field(record(unsigned(backupTable), pc), VOTE_AT, 3) >= 4
                                  : fallback_.get(hashing(pc, FALLBACK_BITS)) >= 1 << (3 - 1);
    mainGuess = backupGuess;
    fresh = false;
    if (mainTable < 0) return backupGuess;
    const uint64_t r = record(unsigned(mainTable), pc), vote = field(r, VOTE_AT, 3);
    mainGuess = vote >= 4;
    fresh = (vote == 3 || vote == 4) && field(r, WORTH_AT, 2) == 0;   // just written, not proven yet
    return fresh && trustBackup_.get() >= 8 ? backupGuess : mainGuess;
  }
  bool tableGuess(uint64_t pc) { int m; bool g, b, f; return tableGuess(pc, m, g, b, f); }
  // trains the table and returns the guess they made before training
  bool tableTrain(uint64_t pc, bool taken) {
    int mainTable; bool mainGuess, backupGuess, fresh;
    const bool guess = tableGuess(pc, mainTable, mainGuess, backupGuess, fresh);
    if (guess != taken && mainTable < int(no_table) - 1) {   // wrong: claim a slot in a longer-slice table
      bool claimed = false;
      for (unsigned t = unsigned(mainTable + 1); t < no_table && !claimed; ++t)
        if (field(record(t, pc), WORTH_AT, 2) == 0) { setRecord(t, pc, check(t, pc), 0, taken ? 4 : 3); claimed = true; }
      for (unsigned t = unsigned(mainTable + 1); t < no_table && !claimed; ++t) {   // every slot still worth keeping: wear them down
        const uint64_t r = record(t, pc);
        setRecord(t, pc, field(r, 0, CHECK_BITS), field(r, WORTH_AT, 2) - 1, field(r, VOTE_AT, 3));
      }
    }
    if (mainTable >= 0) {
      const uint64_t r = record(unsigned(mainTable), pc);
      uint64_t worth = field(r, WORTH_AT, 2);
      if (fresh && mainGuess != backupGuess) { if (backupGuess == taken) trustBackup_.inc(); else trustBackup_.dec(); }
      if (mainGuess != backupGuess) worth = step(worth, mainGuess == taken, 3);
      setRecord(unsigned(mainTable), pc, field(r, 0, CHECK_BITS), worth, step(field(r, VOTE_AT, 3), taken, 7));
    } else if (taken) fallback_.inc(hashing(pc, FALLBACK_BITS));
    else fallback_.dec(hashing(pc, FALLBACK_BITS));
    recentOutcomes_.shiftIn(taken);
    return guess;
  }

  // Repeat tracker (loop predictor): learns how many times a branch repeats one direction before it flips
  // record = trust (2) | run (8) | count (8) | sure (2) | direction (1)
  static constexpr unsigned REPEAT_SET_BITS = 5, REPEAT_WAYS = 8, REPEAT_TAG_BITS = 10, COUNT_BITS = 8;
  static constexpr unsigned SURE_AT = 1, COUNT_AT = 3, RUN_AT = COUNT_AT + COUNT_BITS, TRUST_AT = RUN_AT + COUNT_BITS;
  SetAssocCache repeats_{1u << REPEAT_SET_BITS, REPEAT_WAYS, REPEAT_TAG_BITS, TRUST_AT + 2, LRU, Unsigned, "repeat tracker"};

  static int64_t makeRecord(uint64_t trust, uint64_t run, uint64_t count, uint64_t sure, bool direction) {
    return int64_t(trust << TRUST_AT | run << RUN_AT | count << COUNT_AT | sure << SURE_AT | uint64_t(direction));
  }
  // keep repeating the direction until the last step of the run, then predict the flip
  static bool repeatGuess(uint64_t r) {
    return (field(r, COUNT_AT, COUNT_BITS) + 1 == field(r, RUN_AT, COUNT_BITS)) != bool(field(r, 0, 1));
  }
  // gives advice only when fully sure (3) and trusted by its own trust counter (>= 2)
  bool repeatAdvice(uint64_t pc, bool& guess) {
    const uint64_t set = hashing(pc, REPEAT_SET_BITS);
    const int way = repeats_.lookup(set, hashing(pc >> REPEAT_SET_BITS, REPEAT_TAG_BITS));
    if (way < 0) return false;
    const uint64_t r = uint64_t(repeats_.read(set, unsigned(way)));
    guess = repeatGuess(r);
    return field(r, SURE_AT, 2) == 3 && field(r, TRUST_AT, 2) >= 2;
  }
  void repeatTrain(uint64_t pc, bool taken, bool otherGuess) {
    const uint64_t set = hashing(pc, REPEAT_SET_BITS), tag = hashing(pc >> REPEAT_SET_BITS, REPEAT_TAG_BITS);
    const int way = repeats_.lookup(set, tag);
    if (way < 0) {   // the table got it wrong: maybe the flip at the end of a run, start watching it
      if (otherGuess != taken) repeats_.insert(set, tag, makeRecord(2, 0, 0, 0, !taken));
      return;
    }
    const uint64_t r = uint64_t(repeats_.read(set, unsigned(way)));
    uint64_t trust = field(r, TRUST_AT, 2), run = field(r, RUN_AT, COUNT_BITS), count = field(r, COUNT_AT, COUNT_BITS), sure = field(r, SURE_AT, 2);
    bool direction = field(r, 0, 1);
    const bool guess = repeatGuess(r), missed = sure == 3 && guess != taken;
    if (sure == 3 && guess != otherGuess) trust = step(trust, guess == taken, 3);
    if (taken == direction) ++count;                                                    // run continues
    else if (count == 0) { direction = taken; run = 0; sure = 0; count = 1; }            // flipped twice in a row: direction was backwards
    else { sure = count + 1 == run ? step(sure, true, 3) : 0; run = count + 1; count = 0; }   // run ended
    if (missed) sure = 0;
    if (count == lower_bit(COUNT_BITS)) repeats_.invalidate(set, unsigned(way));            // run too long to count
    else { repeats_.write(set, unsigned(way), makeRecord(trust, run, count, sure, direction)); repeats_.touch(set, unsigned(way)); }
  }

 public:
  bool predict(uint64_t pc) override {
    bool repeat;
    if (repeatAdvice(pc, repeat)) return repeat;
    return tableGuess(pc);
  }

  void update(uint64_t pc, bool taken) override {
    repeatTrain(pc, taken, tableTrain(pc, taken));
  }
};

REGISTER_PREDICTOR("mine", MyPredictor);