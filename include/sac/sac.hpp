#pragma once
// Succinct Aho-Corasick, project 2: pointer B0 vs succinct B2 only.
//
//   sac/alphabet.hpp    raw symbols -> dense ranks 1..sigma
//   sac/dictionary.hpp  pattern dedup, ids, lengths
//   sac/automaton.hpp   backend contract + scan loop + Matcher<Backend>
//   sac/pointer.hpp     B0: plain pointer/array automaton (speed baseline)
//   sac/colex.hpp       reverse-label (co-lex) state numbering + P1-P3 check
//   sac/succinct.hpp    B2: wavelet tree + balanced parentheses

#include <cstdint>
#include <type_traits>
#include <vector>

namespace sac {

inline constexpr int version_major = 0;
inline constexpr int version_minor = 2;

using state_t   = std::uint64_t;  // automaton state id (backend-specific numbering)
using pattern_t = std::uint64_t;  // pattern id
using symbol_t  = std::uint32_t;  // raw input symbol (byte, code point, encoded int, ...)
using rank_t    = std::uint32_t;  // dense symbol rank: 1..sigma, 0 = not in the alphabet

inline constexpr state_t   npos         = ~state_t{0};
inline constexpr pattern_t npos_pattern = ~pattern_t{0};

using Pattern = std::vector<symbol_t>;

// Bytes must be read as unsigned, otherwise chars >= 0x80 become huge symbols.
inline constexpr symbol_t to_symbol(char c) { return static_cast<unsigned char>(c); }
inline constexpr symbol_t to_symbol(signed char c) { return static_cast<unsigned char>(c); }
template <class T, class = std::enable_if_t<std::is_integral_v<T>>>
inline constexpr symbol_t to_symbol(T x) { return static_cast<symbol_t>(x); }

}  // namespace sac
