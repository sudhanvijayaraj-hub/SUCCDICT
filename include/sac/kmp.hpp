#pragma once
// Baseline: Knuth-Morris-Pratt run once per pattern.
//
// There is no shared automaton. Every pattern keeps its own failure table
// (fail[i] = length of the longest proper border of p[0..i]) and the whole
// text is scanned once for every pattern, so searching costs O(k * n + occ)
// instead of the O(n + occ) of Aho-Corasick. Memory is the pattern symbols
// themselves (1 byte each), one 32-bit failure entry per symbol and one
// 32-bit offset per pattern.
#include <sac/sac.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace sac {

class KmpSet {
 public:
  explicit KmpSet(const std::vector<std::string>& pats) {
    off_.reserve(pats.size() + 1);
    off_.push_back(0);
    for (const auto& p : pats) {
      sym_ += p;
      off_.push_back(static_cast<std::uint32_t>(sym_.size()));
    }
    fail_.resize(sym_.size());
    for (std::size_t id = 0; id + 1 < off_.size(); ++id) build_failure(id);
  }

  std::size_t num_patterns() const { return off_.size() - 1; }
  std::size_t total_length() const { return sym_.size(); }

  // f(end, id) for every occurrence; pattern by pattern, each over the whole text.
  template <class F>
  void for_each_match(std::string_view text, F&& f) const {
    for (std::size_t id = 0; id + 1 < off_.size(); ++id)
      search_one(id, text, [&](std::size_t end) {
        f(end, static_cast<pattern_t>(id));
        return true;
      });
  }

  // Ids of the patterns that occur at least once: each pattern's scan stops
  // at its first occurrence.
  std::vector<pattern_t> present_ids(std::string_view text) const {
    std::vector<pattern_t> out;
    for (std::size_t id = 0; id + 1 < off_.size(); ++id) {
      bool found = false;
      search_one(id, text, [&](std::size_t) { return !(found = true); });
      if (found) out.push_back(static_cast<pattern_t>(id));
    }
    return out;
  }
  std::size_t count_present(std::string_view text) const { return present_ids(text).size(); }

  std::vector<Match> find_all(std::string_view text) const {
    std::vector<Match> out;
    for_each_match(text, [&](std::size_t end, pattern_t id) { out.push_back({end, id}); });
    return out;
  }

  std::size_t count(std::string_view text) const {
    std::size_t c = 0;
    for_each_match(text, [&](std::size_t, pattern_t) { ++c; });
    return c;
  }

  std::size_t space_bytes() const {
    return sym_.size() + fail_.size() * sizeof(std::uint32_t) + off_.size() * sizeof(std::uint32_t);
  }

 private:
  // KMP scan of the whole text for pattern id; on_end(end) returns false to stop.
  template <class F>
  void search_one(std::size_t id, std::string_view text, F&& on_end) const {
    const char* p = sym_.data() + off_[id];
    const std::uint32_t* fl = fail_.data() + off_[id];
    const std::uint32_t m = off_[id + 1] - off_[id];
    if (m == 0) return;
    std::uint32_t q = 0;  // symbols of p matched so far
    for (std::size_t i = 0; i < text.size(); ++i) {
      const char c = text[i];
      while (q > 0 && p[q] != c) q = fl[q - 1];
      if (p[q] == c) ++q;
      if (q == m) {
        if (!on_end(i)) return;
        q = fl[m - 1];
      }
    }
  }

  void build_failure(std::size_t id) {
    const char* p = sym_.data() + off_[id];
    std::uint32_t* fl = fail_.data() + off_[id];
    const std::uint32_t m = off_[id + 1] - off_[id];
    if (m == 0) return;
    fl[0] = 0;
    for (std::uint32_t i = 1, q = 0; i < m; ++i) {
      while (q > 0 && p[i] != p[q]) q = fl[q - 1];
      if (p[i] == p[q]) ++q;
      fl[i] = q;
    }
  }

  std::string sym_;                  // all patterns, concatenated
  std::vector<std::uint32_t> fail_;  // failure tables, same positions as sym_
  std::vector<std::uint32_t> off_;   // pattern id -> start in sym_ (k + 1 entries)
};

}  // namespace sac
