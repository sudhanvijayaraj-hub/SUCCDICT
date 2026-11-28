#pragma once
// The pattern set D = {P_0, ..., P_{k-1}} as given by the user.
//
// Backends only ever see the *unique, non-empty* patterns ("keys"), so every
// terminal state holds exactly one key id. This class maps keys back to the
// original pattern ids (duplicates share a key) and stores pattern lengths.
//
// Conventions:
//  * pattern ids are positions in the input vector, 0..k-1;
//  * empty patterns are kept as ids but never match (same as the reference AC);
//  * key ids are assigned in order of first appearance.
//
// Space (M5): lengths are bit-packed (k * bits(max length)); the key -> ids
// map is stored only if the dictionary has duplicates or empty patterns —
// otherwise key j is pattern j and nothing is stored. The key strings are kept
// for construction/tests and can be dropped with release_keys().
#include <sac/sac.hpp>

#include <sdsl/int_vector.hpp>

#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace sac {

inline Pattern pattern_from_bytes(std::string_view s) {
  Pattern p(s.size());
  for (std::size_t i = 0; i < s.size(); ++i) p[i] = to_symbol(s[i]);
  return p;
}

class Dictionary {
 public:
  Dictionary() = default;

  explicit Dictionary(const std::vector<Pattern>& patterns) : k_(patterns.size()) {
    std::map<Pattern, pattern_t> key_of;  // construction-time only
    std::vector<std::vector<pattern_t>> ids_of_key;
    length_ = sdsl::int_vector<>(k_, 0, 64);
    for (pattern_t id = 0; id < k_; ++id) {
      const auto& p = patterns[id];
      length_[id] = p.size();
      total_length_ += p.size();
      if (p.empty()) continue;
      auto [it, fresh] = key_of.emplace(p, keys_.size());
      if (fresh) {
        keys_.push_back(p);
        ids_of_key.emplace_back();
      }
      ids_of_key[it->second].push_back(id);
    }
    sdsl::util::bit_compress(length_);

    identity_ = (keys_.size() == k_);  // no duplicates and no empty patterns
    if (!identity_) {
      // CSR: ids of key j are ids_[ids_start_[j] .. ids_start_[j+1])
      std::size_t total = 0;
      for (const auto& v : ids_of_key) total += v.size();
      ids_ = sdsl::int_vector<>(total, 0, 64);
      ids_start_ = sdsl::int_vector<>(keys_.size() + 1, 0, 64);
      std::size_t pos = 0;
      for (std::size_t j = 0; j < ids_of_key.size(); ++j) {
        ids_start_[j] = pos;
        for (auto id : ids_of_key[j]) ids_[pos++] = id;
      }
      ids_start_[keys_.size()] = pos;
      sdsl::util::bit_compress(ids_);
      sdsl::util::bit_compress(ids_start_);
    }
    num_keys_ = keys_.size();
  }

  static Dictionary from_strings(const std::vector<std::string>& pats) {
    std::vector<Pattern> ps;
    ps.reserve(pats.size());
    for (const auto& s : pats) ps.push_back(pattern_from_bytes(s));
    return Dictionary(ps);
  }

  std::size_t num_patterns() const { return k_; }        // k, incl. empty/duplicates
  std::size_t num_keys() const { return num_keys_; }     // unique non-empty
  const std::vector<Pattern>& keys() const { return keys_; }  // empty after release_keys()
  std::size_t length(pattern_t id) const { return length_[id]; }
  std::size_t total_length() const { return total_length_; }

  template <class F>
  void for_each_id(pattern_t key, F&& f) const {
    if (identity_) {
      f(key);
      return;
    }
    for (std::size_t i = ids_start_[key]; i < ids_start_[key + 1]; ++i) f(static_cast<pattern_t>(ids_[i]));
  }

  // Drop the pattern contents once the backend is built (the automaton
  // represents them; this is what a deployed matcher would keep).
  void release_keys() { std::vector<Pattern>().swap(keys_); }

  std::size_t space_bytes() const {
    std::size_t b = sizeof(*this) + sdsl::size_in_bytes(length_) + sdsl::size_in_bytes(ids_) +
                    sdsl::size_in_bytes(ids_start_);
    for (const auto& k : keys_) b += k.capacity() * sizeof(symbol_t);  // 0 after release_keys()
    return b + keys_.capacity() * sizeof(Pattern);
  }

 private:
  std::size_t k_ = 0;
  std::size_t num_keys_ = 0;
  std::size_t total_length_ = 0;
  bool identity_ = true;
  std::vector<Pattern> keys_;
  sdsl::int_vector<> length_;     // by original id
  sdsl::int_vector<> ids_;        // original ids grouped by key (only if !identity_)
  sdsl::int_vector<> ids_start_;  // CSR offsets, size num_keys()+1
};

}  // namespace sac
