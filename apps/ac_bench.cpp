// ac_bench — benchmark one matcher (B0, B2 or the KMP baseline) on one (text, dictionary) pair.
// Prints one CSV row. Run one process per backend so the peak-memory number of
// one run is not polluted by an earlier one.
//
//   ac_bench --backend b0|b2|kmp --text FILE --patterns FILE
//            [--k K] [--max-text BYTES] [--repeat R] [--mode count|presence] [--header]
//
// Patterns file: one pattern per line; --k K uses only its first K lines. Columns:
//   backend,k,d,sigma,states   backend; #patterns; total pattern length; alphabet; #states
//   build_s,build_peak_mb      construction time; peak RSS growth while building (Linux)
//   space_mb,bits_per_state    automaton size (backend only), and 8*bytes/states
//   text_mb,scan_s             text size; median search time over R runs
//   ns_per_char,occ            search cost per text symbol; #occurrences reported
//   mode                       count: occ = every occurrence; presence: occ = number
//                              of patterns that occur at least once
// --repeat 0 skips the search (scan_s, ns_per_char and occ are left as nan/empty).
// For kmp there is no automaton: "states" is d (one failure entry per pattern
// symbol) and space_mb is the patterns plus their failure tables and offsets.
#include <sac/automaton.hpp>
#include <sac/kmp.hpp>
#include <sac/pointer.hpp>
#include <sac/succinct.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace {

struct Args {
  std::string backend = "b0", text, patterns;
  std::size_t max_text = 0;  // 0 = whole file
  std::size_t k = 0;         // 0 = every pattern in the file, else the first k
  int repeat = 3;
  bool presence = false;
  bool header = false;
};

[[noreturn]] void usage(const std::string& msg) {
  std::cerr << "error: " << msg
            << "\nusage: ac_bench --backend b0|b2|kmp --text FILE --patterns FILE [--k K] [--max-text BYTES] [--repeat R] [--mode count|presence] [--header]\n";
  std::exit(2);
}

Args parse(int argc, char** argv) {
  Args a;
  for (int i = 1; i < argc; ++i) {
    const std::string s = argv[i];
    auto val = [&]() -> std::string {
      if (i + 1 >= argc) usage("missing value for " + s);
      return argv[++i];
    };
    if (s == "--backend") a.backend = val();
    else if (s == "--text") a.text = val();
    else if (s == "--patterns") a.patterns = val();
    else if (s == "--max-text") a.max_text = std::stoull(val());
    else if (s == "--k") a.k = std::stoull(val());
    else if (s == "--repeat") a.repeat = std::max(0, std::stoi(val()));
    else if (s == "--mode") {
      const std::string m = val();
      if (m != "count" && m != "presence") usage("--mode must be count or presence");
      a.presence = (m == "presence");
    } else if (s == "--header") a.header = true;
    else usage("unknown argument " + s);
  }
  if (!a.header && (a.text.empty() || a.patterns.empty())) usage("--text and --patterns are required");
  return a;
}

std::string read_file(const std::string& path, std::size_t max_bytes) {
  std::ifstream in(path, std::ios::binary);
  if (!in) usage("cannot open " + path);
  std::string s((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (max_bytes && s.size() > max_bytes) s.resize(max_bytes);
  return s;
}

std::vector<std::string> read_patterns(const std::string& path, std::size_t k) {
  std::ifstream in(path, std::ios::binary);
  if (!in) usage("cannot open " + path);
  std::vector<std::string> out;
  for (std::string line; (k == 0 || out.size() < k) && std::getline(in, line);) out.push_back(std::move(line));
  return out;
}

// Peak RSS growth (Linux): reset VmHWM to the current RSS, read it back later.
long status_kb(const char* field) {
  std::ifstream f("/proc/self/status");
  for (std::string line; std::getline(f, line);)
    if (line.rfind(field, 0) == 0) return std::atol(line.c_str() + std::char_traits<char>::length(field));
  return -1;
}
struct PeakMeter {
  long base_kb = -1;
  bool ok;
  PeakMeter() : ok(static_cast<bool>(std::ofstream("/proc/self/clear_refs") << "5")) { base_kb = status_kb("VmRSS:"); }
  double mb() const {
    const long hwm = status_kb("VmHWM:");
    return (ok && hwm >= 0 && base_kb >= 0) ? (hwm - base_kb) / 1024.0 : -1.0;
  }
};

using clk = std::chrono::steady_clock;
double secs(clk::time_point a, clk::time_point b) { return std::chrono::duration<double>(b - a).count(); }

// Search R times, report the median time and the occurrence count.
template <class M>
void search(const Args& a, const std::string& text, const M& m, double& scan_s, std::size_t& occ) {
  std::vector<double> times;
  for (int i = 0; i < a.repeat; ++i) {
    const auto t0 = clk::now();
    occ = a.presence ? m.count_present(text) : m.count(text);
    times.push_back(secs(t0, clk::now()));
  }
  std::sort(times.begin(), times.end());
  scan_s = times.empty() ? -1 : times[times.size() / 2];
}

void print_row(const Args& a, const std::string& text, const std::vector<std::string>& pats, unsigned sigma,
               std::size_t states, double build_s, double peak_mb, double bytes, double scan_s, std::size_t occ) {
  std::size_t d = 0;
  for (const auto& p : pats) d += p.size();
  std::printf("%s,%zu,%zu,%u,%zu,%.4f,%.2f,%.3f,%.2f,%.2f,", a.backend.c_str(), pats.size(), d, sigma, states,
              build_s, peak_mb, bytes / 1048576.0, 8.0 * bytes / states, text.size() / 1048576.0);
  if (scan_s < 0) std::printf("nan,nan,,");
  else std::printf("%.4f,%.2f,%zu,", scan_s, text.empty() ? 0.0 : scan_s * 1e9 / text.size(), occ);
  std::printf("%s\n", a.presence ? "presence" : "count");
}

template <class Backend>
void run(const Args& a, const std::string& text, const std::vector<std::string>& pats) {
  std::unique_ptr<sac::Matcher<Backend>> m;
  double build_s, peak_mb;
  {
    PeakMeter pm;
    const auto t0 = clk::now();
    m = std::make_unique<sac::Matcher<Backend>>(pats);
    m->release_keys();
    build_s = secs(t0, clk::now());
    peak_mb = pm.mb();
  }
  double scan_s;
  std::size_t occ = 0;
  search(a, text, *m, scan_s, occ);
  print_row(a, text, pats, static_cast<unsigned>(m->alphabet().sigma()), m->backend().num_states(), build_s,
            peak_mb, m->backend().space_bytes(), scan_s, occ);
}

void run_kmp(const Args& a, const std::string& text, const std::vector<std::string>& pats) {
  std::unique_ptr<sac::KmpSet> m;
  double build_s, peak_mb;
  {
    PeakMeter pm;
    const auto t0 = clk::now();
    m = std::make_unique<sac::KmpSet>(pats);
    build_s = secs(t0, clk::now());
    peak_mb = pm.mb();
  }
  double scan_s;
  std::size_t occ = 0;
  search(a, text, *m, scan_s, occ);
  bool seen[256] = {};
  unsigned sigma = 0;
  for (const auto& p : pats)
    for (unsigned char c : p) sigma += !seen[c], seen[c] = true;
  print_row(a, text, pats, sigma, std::max<std::size_t>(1, m->total_length()), build_s, peak_mb, m->space_bytes(),
            scan_s, occ);
}

}  // namespace

int main(int argc, char** argv) {
  const Args a = parse(argc, argv);
  if (a.header) {
    std::puts("backend,k,d,sigma,states,build_s,build_peak_mb,space_mb,bits_per_state,text_mb,scan_s,ns_per_char,occ,mode");
    if (a.text.empty()) return 0;
  }
  const std::string text = read_file(a.text, a.max_text);
  const std::vector<std::string> pats = read_patterns(a.patterns, a.k);
  if (a.backend == "b0") run<sac::PointerAC>(a, text, pats);
  else if (a.backend == "b2") run<sac::SuccinctAC<>>(a, text, pats);
  else if (a.backend == "kmp") run_kmp(a, text, pats);
  else usage("unknown backend " + a.backend);
  return 0;
}
