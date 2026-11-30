#include "../test_lib/test.h"

#include "../coro_st_lib/manual_reset_event.h"

#include "../coro_st_lib/co.h"
#include "../coro_st_lib/coro_type_traits.h"
#include "../coro_st_lib/run.h"
#include "../coro_st_lib/suspend_forever.h"
#include "../coro_st_lib/wait_all.h"
#include "../coro_st_lib/wait_any.h"

#include "test_loop.h"

namespace
{
  static_assert(
    coro_st::is_co_task<
      coro_st::manual_reset_event::manual_reset_event_wait_task>);

  TEST(manual_reset_event_chain_root)
  {
    coro_st_test::test_loop tl;

    coro_st::manual_reset_event evt;

    ASSERT_FALSE(evt.is_set());

    auto task = evt.async_wait_manual_reset_event();

    auto awaiter = task.get_work().get_awaiter(tl.ctx);

    awaiter.start();

    ASSERT_TRUE(tl.el.ready_queue_.empty());
    ASSERT_TRUE(tl.el.timers_heap_.empty());

    evt.set();

    // manual reset
    ASSERT_TRUE(evt.is_set());

    ASSERT_FALSE(tl.el.ready_queue_.empty());
    ASSERT_TRUE(tl.el.timers_heap_.empty());

    ASSERT_FALSE(tl.result_ready);
    ASSERT_FALSE(tl.stopped);
    tl.run_one_ready();
    ASSERT_TRUE(tl.result_ready);
    ASSERT_FALSE(tl.stopped);
  }

  TEST(manual_reset_event_chain_root_set_persisted)
  {
    coro_st_test::test_loop tl;

    coro_st::manual_reset_event evt;

    ASSERT_FALSE(evt.is_set());
    evt.set();
    ASSERT_TRUE(evt.is_set());

    auto task = evt.async_wait_manual_reset_event();

    auto awaiter = task.get_work().get_awaiter(tl.ctx);

    awaiter.start();

    // manual reset
    ASSERT_TRUE(evt.is_set());

    ASSERT_TRUE(tl.el.ready_queue_.empty());
    ASSERT_TRUE(tl.el.timers_heap_.empty());

    ASSERT_TRUE(tl.result_ready);
    ASSERT_FALSE(tl.stopped);
  }

  TEST(manual_reset_event_chain_root_cancellation)
  {
    coro_st_test::test_loop tl;

    coro_st::manual_reset_event evt;

    auto task = evt.async_wait_manual_reset_event();

    auto awaiter = task.get_work().get_awaiter(tl.ctx);

    awaiter.start();

    ASSERT_TRUE(tl.el.ready_queue_.empty());
    ASSERT_TRUE(tl.el.timers_heap_.empty());

    tl.stop_source.request_stop();

    ASSERT_FALSE(tl.el.ready_queue_.empty());
    ASSERT_TRUE(tl.el.timers_heap_.empty());

    ASSERT_FALSE(tl.result_ready);
    ASSERT_FALSE(tl.stopped);
    tl.run_one_ready();
    ASSERT_FALSE(tl.result_ready);
    ASSERT_TRUE(tl.stopped);
  }

  TEST(manual_reset_event_inside_co)
  {
    coro_st_test::test_loop tl;

    coro_st::manual_reset_event evt;

    auto async_lambda = [](coro_st::manual_reset_event& evt) -> coro_st::co<void> {
      co_await evt.async_wait_manual_reset_event();
    };

    auto task = async_lambda(evt);

    auto awaiter = task.get_work().get_awaiter(tl.ctx);

    awaiter.start();

    ASSERT_TRUE(tl.el.ready_queue_.empty());
    ASSERT_TRUE(tl.el.timers_heap_.empty());

    evt.set();

    // manual reset
    ASSERT_TRUE(evt.is_set());

    ASSERT_FALSE(tl.el.ready_queue_.empty());
    ASSERT_TRUE(tl.el.timers_heap_.empty());

    ASSERT_FALSE(tl.result_ready);
    ASSERT_FALSE(tl.stopped);
    tl.run_one_ready(2);
    ASSERT_TRUE(tl.result_ready);
    ASSERT_FALSE(tl.stopped);
  }

  TEST(manual_reset_event_inside_co_cancellation)
  {
    coro_st_test::test_loop tl;

    coro_st::manual_reset_event evt;

    auto async_lambda = [](coro_st::manual_reset_event& evt) -> coro_st::co<void> {
      co_await evt.async_wait_manual_reset_event();
    };

    auto task = async_lambda(evt);

    auto awaiter = task.get_work().get_awaiter(tl.ctx);

    awaiter.start();

    ASSERT_TRUE(tl.el.ready_queue_.empty());
    ASSERT_TRUE(tl.el.timers_heap_.empty());

    tl.stop_source.request_stop();

    ASSERT_FALSE(tl.el.ready_queue_.empty());
    ASSERT_TRUE(tl.el.timers_heap_.empty());

    ASSERT_FALSE(tl.result_ready);
    ASSERT_FALSE(tl.stopped);
    tl.run_one_ready();
    ASSERT_FALSE(tl.result_ready);
    ASSERT_TRUE(tl.stopped);
  }

  coro_st::co<void> async_event_producer(coro_st::manual_reset_event& evt)
  {
      evt.set();
      co_return;
  }

  coro_st::co<void> async_event_consumer(coro_st::manual_reset_event& evt)
  {
      co_await evt.async_wait_manual_reset_event();
  }

  TEST(manual_reset_event_usage)
  {
      coro_st::manual_reset_event evt;
      auto result = coro_st::run(
          coro_st::async_wait_all(
              async_event_consumer(evt),
              async_event_producer(evt)));
      ASSERT_TRUE(result.has_value());
  }

  struct event_usage_data2
  {
      int counter{ 0 };
      coro_st::manual_reset_event evt;
  };

  coro_st::co<void> async_event_consumer2_a(event_usage_data2& data)
  {
      co_await data.evt.async_wait_manual_reset_event();
      ++data.counter;
  }

  coro_st::co<void> async_event_consumer2_b(event_usage_data2& data)
  {
      co_await data.evt.async_wait_manual_reset_event();
      ++data.counter;
      co_await coro_st::async_suspend_forever();
  }

  coro_st::co<void> async_event_producer2(event_usage_data2& data)
  {
      data.evt.set();
      co_await coro_st::async_suspend_forever();
  }

  TEST(manual_reset_event_only_one_scheduled)
  {
      event_usage_data2 data;
      auto result = coro_st::run(
          coro_st::async_wait_any(
              async_event_consumer2_a(data),
              async_event_consumer2_b(data),
              async_event_producer2(data))).value();
      ASSERT_EQ(0, result.index);
      ASSERT_EQ(2, data.counter);
  }

  // coro_st::co<void> async_manual_reset_event_does_not_compile(coro_st::manual_reset_event& evt)
  // {
  //   auto x = evt.async_wait_manual_reset_event();
  //   // use of deleted function
  //   co_await std::move(x);
  // }

  // coro_st::co<void> async_manual_reset_event_does_not_compile2(coro_st::manual_reset_event& evt)
  // {
  //   // ignoring return value
  //   evt.async_wait_manual_reset_event();
  //   co_return;
  // }
} // anonymous namespace