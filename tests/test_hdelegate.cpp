// SPDX-License-Identifier: BSD-3-Clause

// stl::HDelegate and stl::HTalk (src/stl/hdelegate.h, htalk.h): every kind of
// call, without the heap, and the signal's order, disconnects and capacity.

#include <PCH.h>

#include "hdelegate.h"
#include "htalk.h"

using stl::HDelegate;
using stl::HTalk;

namespace {

constexpr int twice(int x) { return x * 2; }
constexpr int thrice(int x) { return x * 3; }
constexpr void add_one(int& total) { total += 1; }
constexpr void add_ten(int& total) { total += 10; }

struct Counter {
  int total = 0;
  void add(int x) { total += x; }
  int get() const { return total; }
};

// What the signals' slots write down, in the order they ran.
struct Recorder {
  std::vector<int> calls;
  void first(int x) { calls.push_back(x); }
  void second(int x) { calls.push_back(x * 100); }
};

// Three words, copied as bytes: nothing behind them on the heap.
static_assert(sizeof(HDelegate<int(int)>) <= 3 * sizeof(void*));
static_assert(std::is_trivially_copyable_v<HDelegate<int(int)>>);
static_assert(std::is_trivially_copyable_v<HDelegate<void(std::string)>>);

// What a constant expression can call: a function, named or at run time.
static_assert(HDelegate<int(int)>::of<&twice>()(4) == 8);
static_assert(HDelegate<int(int)> (&thrice)(4) == 12);
static_assert(HDelegate<int(int)>([](int x) { return x + 1; })(4) == 5);
static_assert(!HDelegate<int(int)>());
static_assert(HDelegate<int(int)>() == HDelegate<int(int)>(nullptr));
static_assert(HDelegate<int(int)>::of<&twice>() ==
              HDelegate<int(int)>::of<&twice>());
static_assert(HDelegate<int(int)>::of<&twice>() !=
              HDelegate<int(int)>::of<&thrice>());
// A named function and the same one at run time are different kinds.
static_assert(HDelegate<int(int)>::of<&twice>() != HDelegate<int(int)>(&twice));

// A signal works in a constant expression too, with named functions.
constexpr int said() {
  HTalk<void(int&)> talk;
  if (!talk.connect<&add_one>() || !talk.connect<&add_ten>()) return -1;
  int total = 0;
  talk.say(total);
  talk(total);
  return total;
}
static_assert(said() == 22);

// A temporary can't be bound or referenced: it would be gone before the
// call.
template <typename T>
concept BindsTemporary =
    requires { HDelegate<void(int)>::bind<&Counter::add>(std::declval<T>()); };
static_assert(!BindsTemporary<Counter>);
static_assert(!BindsTemporary<const Counter>);
// A const object takes only const members.
template <typename T>
concept BindsAdd =
    requires(T& object) { HDelegate<void(int)>::bind<&Counter::add>(object); };
static_assert(BindsAdd<Counter>);
static_assert(!BindsAdd<const Counter>);

}  // namespace

TEST_CASE("HDelegate: a member function on its object", "[hdelegate]") {
  Counter counter;
  const auto add = HDelegate<void(int)>::bind<&Counter::add>(counter);
  add(2);
  add(3);
  CHECK(counter.total == 5);
  const Counter& view = counter;
  const auto get = HDelegate<int()>::bind<&Counter::get>(view);
  CHECK(get() == 5);
  // The same member on the same object is the same delegate; on another
  // object, it isn't.
  Counter other;
  CHECK(add == HDelegate<void(int)>::bind<&Counter::add>(counter));
  CHECK(add != HDelegate<void(int)>::bind<&Counter::add>(other));
}

TEST_CASE("HDelegate: a callable kept by reference", "[hdelegate]") {
  int seen = 0;
  auto keep = [&seen](int x) { seen = x; };
  const auto call = HDelegate<void(int)>::ref(keep);
  call(7);
  CHECK(seen == 7);
  // A captureless lambda is a C function pointer.
  const HDelegate<int(int)> negate = [](int x) { return -x; };
  CHECK(negate(4) == -4);
  // The return converts, and a void delegate drops it.
  CHECK(HDelegate<long(int)>::of<&twice>()(3) == 6L);
  HDelegate<void(int)>::of<&twice>()(3);
}

TEST_CASE("HDelegate: arguments move through once", "[hdelegate]") {
  std::string kept;
  auto take = [&kept](std::string text) { kept = std::move(text); };
  const auto call = HDelegate<void(std::string)>::ref(take);
  call(std::string(64, 'x'));
  CHECK(kept == std::string(64, 'x'));
}

TEST_CASE("HTalk: slots in order, disconnected by what they call",
          "[hdelegate]") {
  Recorder recorder;
  HTalk<void(int)> talk;
  REQUIRE(talk.connect<&Recorder::first>(recorder));
  REQUIRE(talk.connect<&Recorder::second>(recorder));
  CHECK(talk.size() == 2);
  talk.say(1);
  CHECK(recorder.calls == std::vector<int>{1, 100});
  CHECK(talk.disconnect<&Recorder::first>(recorder));
  CHECK_FALSE(talk.disconnect<&Recorder::first>(recorder));
  talk(2);
  CHECK(recorder.calls == std::vector<int>{1, 100, 200});
  talk.clear();
  CHECK(talk.empty());
  talk.say(3);
  CHECK(recorder.calls.size() == 3);
}

TEST_CASE("HTalk: full, it refuses; an empty slot is refused", "[hdelegate]") {
  HTalk<void(int&), 2> talk;
  CHECK(talk.capacity() == 2);
  CHECK(talk.connect<&add_one>());
  CHECK(talk.connect<&add_ten>());
  CHECK_FALSE(talk.connect<&add_one>());
  CHECK_FALSE(HTalk<void(int&)>().connect(HDelegate<void(int&)>()));
  int total = 0;
  talk.say(total);
  CHECK(total == 11);
}

TEST_CASE("HTalk: a slot that disconnects another during say()",
          "[hdelegate]") {
  HTalk<void(int)> talk;
  Recorder recorder;
  // The first slot disconnects the second before its turn: it isn't called
  // (its object could be gone), and a slot connected meanwhile waits for
  // the next say().
  auto drop = [&](int) {
    static_cast<void>(talk.disconnect<&Recorder::second>(recorder));
    static_cast<void>(talk.connect<&Recorder::first>(recorder));
  };
  REQUIRE(talk.connect(HDelegate<void(int)>::ref(drop)));
  REQUIRE(talk.connect<&Recorder::second>(recorder));
  talk.say(5);
  CHECK(recorder.calls.empty());
  talk.say(6);
  CHECK(recorder.calls == std::vector<int>{6});
}
