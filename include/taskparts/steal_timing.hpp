#pragma once

#include <chrono>
#include <cstdint>

#include "perworker.hpp"

/*---------------------------------------------------------------------*/
/* Timing of successful steals
 *
 * Enabled by defining TASKPARTS_STEAL_TIMING before including any
 * taskparts header. work_stealing::steal() then times each call to the
 * victim deque's steal() and, when the call returns a fiber, adds the
 * elapsed time to the calling worker's counters. Failed calls (empty
 * deque, or a lost race on the CAS) are not counted.
 *
 * The clock is std::chrono::steady_clock, so no CPU frequency is
 * needed to get nanoseconds. Its resolution is platform dependent:
 * 1ns on Linux, but ~41.7ns (a 24MHz tick) on Apple silicon, which is
 * coarser than a single steal. Averages over many steals are still
 * meaningful, because the ticks fall at random points of the steals,
 * but each sample also includes the cost of reading the clock; use
 * timer_overhead_ns() to estimate that cost and subtract it. */

namespace taskparts {
namespace steal_timing {

using clock = std::chrono::steady_clock;

struct counters_type {
  uint64_t nb_steals = 0;
  uint64_t total_ns = 0;
};

// one cache-aligned slot per worker, so recording is contention free
inline perworker::array<counters_type> counters;

static inline
auto now() -> clock::time_point {
  return clock::now();
}

static inline
auto record(clock::time_point start, clock::time_point stop) {
  auto& c = counters.mine();
  c.nb_steals++;
  c.total_ns += static_cast<uint64_t>(
    std::chrono::duration_cast<std::chrono::nanoseconds>(stop - start).count());
}

// Not thread safe: call only while no workers are running
static inline
auto reset() {
  for (size_t i = 0; i < counters.size(); i++) {
    counters[i] = counters_type();
  }
}

// Sum over all workers. Not thread safe: call only while no workers are running
static inline
auto total() -> counters_type {
  counters_type t;
  for (size_t i = 0; i < counters.size(); i++) {
    t.nb_steals += counters[i].nb_steals;
    t.total_ns += counters[i].total_ns;
  }
  return t;
}

// Average time measured for an empty interval, i.e., what each
// recorded steal includes on top of the steal itself
static inline
auto timer_overhead_ns(size_t nb_samples = 1000000) -> double {
  uint64_t total_ns = 0;
  for (size_t i = 0; i < nb_samples; i++) {
    auto start = now();
    auto stop = now();
    total_ns += static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(stop - start).count());
  }
  return static_cast<double>(total_ns) / static_cast<double>(nb_samples);
}

} // end namespace
} // end namespace
