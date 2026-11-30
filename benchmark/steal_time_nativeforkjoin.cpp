// Average time of a successful taskparts steal, i.e., of a call to the
// victim deque's steal() that returns a fiber (see
// include/taskparts/steal_timing.hpp for what is timed and how).
//
// The workload is a balanced binary fork tree with 2^depth leaves, each
// running `leaf` iterations of a small arithmetic loop. Smaller leaves
// give more steals per second; a larger depth gives more steals per run.
//
// Usage: steal_time_nativeforkjoin.<variant> [-depth 20] [-leaf 1000]
// The number of workers comes from TASKPARTS_NUM_WORKERS. Steals made
// during the harness's warmup runs are counted too (set
// TASKPARTS_BENCHMARK_WARMUP_SECS=0 to count only the measured runs).

#define TASKPARTS_STEAL_TIMING

#include <cstdint>
#include <cstdio>

#include <taskparts/benchmark.hpp>

// Returns the number of leaves; *checksum keeps the leaf work alive
template <typename Scheduler>
auto fork_tree(int depth, uint64_t leaf, uint64_t seed, uint64_t* checksum,
               Scheduler sched) -> uint64_t {
  if (depth == 0) {
    uint64_t x = seed;
    for (uint64_t i = 0; i < leaf; i++) {
      x = x * 6364136223846793005ull + 1442695040888963407ull;
    }
    *checksum = x;
    return 1;
  }
  uint64_t n1, n2, c1, c2;
  taskparts::fork2join([&] {
    n1 = fork_tree(depth - 1, leaf, 2 * seed, &c1, sched);
  }, [&] {
    n2 = fork_tree(depth - 1, leaf, 2 * seed + 1, &c2, sched);
  }, sched);
  *checksum = c1 ^ c2;
  return n1 + n2;
}

int main() {
  int depth = taskparts::cmdline::parse_or_default_int("depth", 20);
  uint64_t leaf = taskparts::cmdline::parse_or_default_long("leaf", 1000);

  uint64_t nb_leaves = 0;
  uint64_t checksum = 0;
  size_t nb_runs = 0;
  taskparts::steal_timing::reset();
  taskparts::benchmark_nativeforkjoin([&] (auto sched) {
    nb_leaves = fork_tree(depth, leaf, 1, &checksum, sched);
    nb_runs++;
  });
  // the workers have exited, so the counters are stable
  auto t = taskparts::steal_timing::total();

  if (nb_leaves != (uint64_t(1) << depth)) {
    fprintf(stderr, "error: fork tree has %lu leaves instead of %lu\n",
            (unsigned long)nb_leaves, (unsigned long)(uint64_t(1) << depth));
    return 1;
  }
  double overhead_ns = taskparts::steal_timing::timer_overhead_ns();
  printf("depth %d\n", depth);
  printf("leaf %lu\n", (unsigned long)leaf);
  printf("checksum %lu\n", (unsigned long)checksum);
  printf("nb_workers %lu\n", (unsigned long)taskparts::perworker::nb_workers());
  printf("nb_runs %lu\n", (unsigned long)nb_runs);
  printf("nb_successful_steals %lu\n", (unsigned long)t.nb_steals);
  if (t.nb_steals == 0) {
    printf("no steals happened (one worker, or too little work)\n");
    return 0;
  }
  double avg_ns = (double)t.total_ns / (double)t.nb_steals;
  printf("avg_steal_ns %.2f\n", avg_ns);
  printf("timer_overhead_ns %.2f\n", overhead_ns);
  printf("avg_steal_ns_minus_timer %.2f\n", avg_ns - overhead_ns);
  return 0;
}
