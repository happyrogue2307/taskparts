#include <stdio.h>
#include <limits>
#include <optional>
#include <random>

#include <taskparts/benchmark.hpp>
#include "delaunay_nativeforkjoin.hpp"

// Max of n random points in the unit square (by x, ties broken by y),
// computed by a binary divide-and-conquer reduce on native fork-join
// fibers. Taskparts counterpart of reduce_max in
// parlaylib/sandbox/delaunay_scheduler_testing.cpp: same points, same
// split (halves down to blocks of at most 10 points, combined
// serially), with parlay::par_do_jc replaced by taskparts::fork2join.
// Usage: reduce_nativeforkjoin.<variant> -n <nb points>

namespace reduce_nativefj {

using namespace delaunay_nativefj;

inline point points_max(point p1, point p2) {
  if (p1.x > p2.x) {
    return p1;
  } else if (p1.x < p2.x) {
    return p2;
  } else {
    return p1.y >= p2.y ? p1 : p2;
  }
}

template <typename Scheduler>
point reduce_max(const typename fj<Scheduler>::Points& points, long l, long r) {
  long len = r - l;
  long block_size = 10;
  if (len == 0) {
    return point{-1, std::numeric_limits<real>::lowest(), std::numeric_limits<real>::lowest()};
  }
  if (len <= block_size) {
    point v = points[l];
    for (long i = l + 1; i < r; i++) {
      v = points_max(v, points[i]);
    }
    return v;
  }
  point L, R;
  long mid = l + len / 2;
  fj<Scheduler>::par_do([&] { L = reduce_max<Scheduler>(points, l, mid); },
                        [&] { R = reduce_max<Scheduler>(points, mid, r); });
  return points_max(L, R);
}

} // end namespace

int main() {
  using namespace reduce_nativefj;
  using sched_t = taskparts::bench_scheduler;
  using dt = fj<sched_t>;
  long n = taskparts::cmdline::parse_or_default_long("n", 1000000);
  // as in delaunay_nativeforkjoin, the points are created and freed
  // inside the scheduler, because sequences use parallel loops to copy
  // and destroy their elements
  std::optional<dt::Points> points;
  point result{-1, 0, 0};
  bool ok = true;
  taskparts::benchmark_nativeforkjoin([&] (auto sched) {
    result = reduce_max<sched_t>(*points, 0, n);
  }, [&] (auto sched) { // setup
    // generate n random points in a unit square (same points as parlay's harness)
    random_generator gen(0);
    std::uniform_real_distribution<real> dis(0.0,1.0);
    points.emplace(dt::tabulate(n, [&] (point_id i) -> point {
      auto r = gen[i];
      return point{i, dis(r), dis(r)};}));
  }, [&] (auto sched) { // teardown (runs after the trace is written)
    // check the result against a serial scan
    if (n > 0) {
      point expected = (*points)[0];
      for (long i = 1; i < n; i++) {
        expected = points_max(expected, (*points)[i]);
      }
      ok = (expected.id == result.id);
      if (! ok) {
        fprintf(stderr, "error: reduce returned point %d, expected %d\n", result.id, expected.id);
      }
    }
    points.reset();
  });
  printf("max point = %d (%f, %f)\n", result.id, result.x, result.y);
  return ok ? 0 : 1;
}
