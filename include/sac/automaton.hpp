#pragma once
// Backend contract, the shared scanning loop, and Matcher<Backend>.
//
// A Backend is any type with this interface (static polymorphism: no virtual
// calls, so benchmarks measure the data structure, not dispatch):
//
//   Backend(const std::vector<std::vector<rank_t>>& keys, rank_t sigma);
//       keys: unique non-empty patterns as ranks 1..sigma; key id = index.
//   state_t   root() const;
//   state_t   go(state_t u, rank_t c) const;   // goto; npos if no edge
//   state_t   fail(state_t u) const;           // fail(root) == root
//   bool      is_terminal(state_t u) const;    // some key ends here
//   pattern_t key(state_t u) const;            // key id, valid if is_terminal(u)
//   state_t   report(state_t u) const;         // nearest *proper* terminal ancestor
//                                              // in the failure tree, npos if none
//   std::size_t num_states() const;
//   std::size_t space_bytes() const;
//
// State numbering is backend-private; only root() is meaningful to callers.
#include <sac/alphabet.hpp>
#include <sac/dictionary.hpp>
#include <sac/sac.hpp>

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sac {

// An occurrence of pattern `id` ending at text position `end` (0-based, inclusive).
// Its start is end + 1 - dictionary.length(id).
struct Match {
  std::size_t end;
  pattern_t id;
  friend bool operator==(const Match& a, const Match& b) { return a.end == b.end && a.id == b.id; }
  friend bool operator<(const Match& a, const Match& b) {
    return a.end != b.end ? a.end < b.end : a.id < b.id;
  }
};

// One automaton transition on text symbol rank c: follow failure links until
// a goto succeeds or the root is reached.
template <class Backend>
state_t step(const Backend& a, state_t u, rank_t c) {
  const state_t root = a.root();
  if (c == 0) return root;  // symbol in no pattern: no state can be extended by it
  for (;;) {
    const state_t v = a.go(u, c);
    if (v != npos) return v;
    if (u == root) return root;
    u = a.fail(u);
  }
}

// Core AC loop. Calls on_key(pos, key_id) for every key ending at pos.
// Total work: O(n) goto/fail steps (amortised) + O(1) per reported key.
template <class Backend, class It, class F>
void scan(const Backend& a, const Alphabet& alpha, It first, It last, F&& on_key) {
  state_t u = a.root();
  for (std::size_t pos = 0; first != last; ++first, ++pos) {
    u = step(a, u, alpha.rank(to_symbol(*first)));
    for (state_t x = a.is_terminal(u) ? u : a.report(u); x != npos; x = a.report(x))
      on_key(pos, a.key(x));
  }
}

// Presence variant: marks seen[key] for every key that occurs at least once.
// The report chain is walked only until the first key that is already marked:
// when that key was first marked, the rest of its chain was walked (and
// marked) too. So each key costs O(1) once, the whole scan is O(n + k), and
// it stops early as soon as every key has been seen.
template <class Backend, class It>
void scan_presence(const Backend& a, const Alphabet& alpha, It first, It last, std::vector<bool>& seen) {
  std::size_t left = static_cast<std::size_t>(std::count(seen.begin(), seen.end(), false));
  state_t u = a.root();
  for (; first != last && left > 0; ++first) {
    u = step(a, u, alpha.rank(to_symbol(*first)));
    for (state_t x = a.is_terminal(u) ? u : a.report(u); x != npos; x = a.report(x)) {
      const pattern_t key = a.key(x);
      if (seen[key]) break;
      seen[key] = true;
      --left;
    }
  }
}

template <class Backend>
class Matcher {
 public:
  explicit Matcher(const std::vector<Pattern>& patterns)
      : dict_(patterns), alpha_(dict_.keys()), backend_(ranked_keys(dict_, alpha_), alpha_.sigma()) {}

  explicit Matcher(const std::vector<std::string>& patterns) : Matcher(to_patterns(patterns)) {}

  // f(Match) for every occurrence, in increasing `end`; for equal ends,
  // longer patterns first (failure-chain order).
  template <class It, class F>
  void for_each_match(It first, It last, F&& f) const {
    scan(backend_, alpha_, first, last, [&](std::size_t pos, pattern_t key) {
      dict_.for_each_id(key, [&](pattern_t id) { f(Match{pos, id}); });
    });
  }

  template <class Seq>
  std::vector<Match> find_all(const Seq& text) const {
    std::vector<Match> out;
    for_each_match(std::begin(text), std::end(text), [&](const Match& m) { out.push_back(m); });
    return out;
  }
  std::vector<Match> find_all(const char* text) const { return find_all(std::string_view(text)); }

  std::size_t count(std::string_view text) const {
    std::size_t c = 0;
    for_each_match(text.begin(), text.end(), [&](const Match&) { ++c; });
    return c;
  }

  // Ids of the patterns that occur at least once in text, sorted.
  std::vector<pattern_t> present_ids(std::string_view text) const {
    std::vector<bool> seen(dict_.num_keys(), false);
    scan_presence(backend_, alpha_, text.begin(), text.end(), seen);
    std::vector<pattern_t> out;
    for (pattern_t key = 0; key < seen.size(); ++key)
      if (seen[key]) dict_.for_each_id(key, [&](pattern_t id) { out.push_back(id); });
    std::sort(out.begin(), out.end());
    return out;
  }
  std::size_t count_present(std::string_view text) const { return present_ids(text).size(); }

  const Backend& backend() const { return backend_; }
  const Dictionary& dictionary() const { return dict_; }
  const Alphabet& alphabet() const { return alpha_; }

  std::size_t space_bytes() const {
    return backend_.space_bytes() + alpha_.space_bytes() + dict_.space_bytes();
  }

  // Drop the pattern strings (only needed for construction and tests).
  void release_keys() { dict_.release_keys(); }

 private:
  static std::vector<Pattern> to_patterns(const std::vector<std::string>& ps) {
    std::vector<Pattern> out;
    out.reserve(ps.size());
    for (const auto& s : ps) out.push_back(pattern_from_bytes(s));
    return out;
  }
  static std::vector<std::vector<rank_t>> ranked_keys(const Dictionary& d, const Alphabet& a) {
    std::vector<std::vector<rank_t>> out;
    out.reserve(d.num_keys());
    for (const auto& k : d.keys()) out.push_back(a.ranks(k));
    return out;
  }

  Dictionary dict_;
  Alphabet alpha_;
  Backend backend_;
};

}  // namespace sac
