#pragma once
// Maps raw symbols to dense ranks 1..sigma (in increasing symbol order).
// Rank 0 means "symbol does not occur in any pattern": the scanner resets to
// the root on such symbols without consulting the automaton.
//
// Every backend works on ranks, so sigma is the dictionary's alphabet size,
// not the size of the symbol universe. This matters for the succinct bound
// m log sigma.
#include <sac/sac.hpp>

#include <algorithm>
#include <cstddef>
#include <vector>

namespace sac {

class Alphabet {
 public:
  Alphabet() = default;

  explicit Alphabet(const std::vector<Pattern>& patterns) {
    for (const auto& p : patterns) syms_.insert(syms_.end(), p.begin(), p.end());
    std::sort(syms_.begin(), syms_.end());
    syms_.erase(std::unique(syms_.begin(), syms_.end()), syms_.end());
    syms_.shrink_to_fit();
    // Direct lookup table when the symbol universe is small (bytes, UTF-16, ...).
    if (!syms_.empty() && syms_.back() < kDenseLimit) {
      dense_.assign(static_cast<std::size_t>(syms_.back()) + 1, 0);
      for (std::size_t i = 0; i < syms_.size(); ++i) dense_[syms_[i]] = static_cast<rank_t>(i + 1);
    }
  }

  rank_t rank(symbol_t s) const {
    if (!dense_.empty()) return s < dense_.size() ? dense_[s] : 0;
    auto it = std::lower_bound(syms_.begin(), syms_.end(), s);
    return (it != syms_.end() && *it == s) ? static_cast<rank_t>(it - syms_.begin() + 1) : 0;
  }

  symbol_t symbol(rank_t r) const { return syms_[r - 1]; }  // r in 1..sigma
  rank_t sigma() const { return static_cast<rank_t>(syms_.size()); }

  std::vector<rank_t> ranks(const Pattern& p) const {
    std::vector<rank_t> out(p.size());
    for (std::size_t i = 0; i < p.size(); ++i) out[i] = rank(p[i]);
    return out;
  }

  std::size_t space_bytes() const {
    return sizeof(*this) + syms_.capacity() * sizeof(symbol_t) + dense_.capacity() * sizeof(rank_t);
  }

 private:
  static constexpr symbol_t kDenseLimit = 1u << 16;
  std::vector<symbol_t> syms_;  // sorted distinct symbols; rank r <-> syms_[r-1]
  std::vector<rank_t> dense_;   // optional direct table symbol -> rank
};

}  // namespace sac
