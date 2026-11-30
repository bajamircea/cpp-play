#pragma once

#include "context.h"

#include "../cpp_util_lib/intrusive_list.h"

#include <coroutine>

namespace coro_st
{
  class manual_reset_event
  {
  public:
    class [[nodiscard]] manual_reset_event_wait_task
    {
      friend class manual_reset_event;

      class [[nodiscard]] awaiter
      {
        friend class manual_reset_event;

        context& ctx_;
        std::coroutine_handle<> parent_handle_;
        manual_reset_event& evt_;
        awaiter* next_waiting_{ nullptr };
        awaiter* prev_waiting_{ nullptr };
        std::optional<stop_callback<callback>> parent_stop_cb_;

      public:
        awaiter(context& ctx, manual_reset_event& evt) noexcept :
          ctx_{ ctx },
          parent_handle_{},
          evt_{ evt },
          next_waiting_{ nullptr },
          prev_waiting_{ nullptr },
          parent_stop_cb_{ std::nullopt }
        {
        }

        awaiter(const awaiter&) = delete;
        awaiter& operator=(const awaiter&) = delete;

        [[nodiscard]] constexpr bool await_ready() const noexcept
        {
          return false;
        }

        bool await_suspend(std::coroutine_handle<> handle) noexcept
        {
          parent_handle_ = handle;
          if (evt_.is_set_)
          {
            if (ctx_.get_stop_token().stop_requested())
            {
              ctx_.schedule_stopped();
              return true;
            }
            return false;
          }
          enqueue_wait_node();
          return true;
        }

        constexpr void await_resume() const noexcept
        {
        }

        std::exception_ptr get_result_exception() const noexcept
        {
          return {};
        }

        void start() noexcept
        {
          if (evt_.is_set_)
          {
            if (ctx_.get_stop_token().stop_requested())
            {
              ctx_.schedule_stopped();
              return;
            }
            ctx_.invoke_result_ready();
            return;
          }
          enqueue_wait_node();
        }

      private:
        void enqueue_wait_node() noexcept
        {
          evt_.wait_list_.push_back(this);
          parent_stop_cb_.emplace(
            ctx_.get_stop_token(),
            make_member_callback<&awaiter::on_cancel>(this));
        }

        void on_event() noexcept
        {
          parent_stop_cb_.reset();
          evt_.wait_list_.remove(this);

          if (parent_handle_)
          {
            ctx_.schedule_coroutine_resume(parent_handle_);
            return;
          }

          ctx_.schedule_result_ready();
        }

        void on_cancel() noexcept
        {
          parent_stop_cb_.reset();
          evt_.wait_list_.remove(this);
          ctx_.schedule_stopped();
        }
      };

      struct [[nodiscard]] work
      {
        manual_reset_event* evt_;

        work(manual_reset_event& evt) noexcept :
          evt_{ &evt }
        {
        }

        work(const work&) = delete;
        work& operator=(const work&) = delete;
        work(work&&) noexcept = default;
        work& operator=(work&&) noexcept = default;

        [[nodiscard]] awaiter get_awaiter(context& ctx) noexcept
        {
          return {ctx, *evt_};
        }
      };

    private:
      work work_;

    public:
      manual_reset_event_wait_task(manual_reset_event& evt) noexcept :
        work_{ evt }
      {
      }

      manual_reset_event_wait_task(const manual_reset_event_wait_task&) = delete;
      manual_reset_event_wait_task& operator=(const manual_reset_event_wait_task&) = delete;

      [[nodiscard]] work get_work() noexcept
      {
        return std::move(work_);
      }
    };

  private:
    using wait_list = cpp_util::intrusive_list<
      manual_reset_event_wait_task::awaiter,
      &manual_reset_event_wait_task::awaiter::next_waiting_,
      &manual_reset_event_wait_task::awaiter::prev_waiting_>;

    wait_list wait_list_;
    bool is_set_{ false };

  public:
    bool is_set() noexcept
    {
      return is_set_;
    }

    void set() noexcept
    {
      is_set_ = true;
      // in a multithreaded solution where a lock is required
      // on the wait_list_, it might be more efficient to bulk
      // schedule them rather than one by one
      while (!wait_list_.empty())
      {
        wait_list_.front()->on_event();
      }
    }

    void reset() noexcept
    {
      is_set_ = false;
    }

    [[nodiscard]] manual_reset_event_wait_task async_wait_manual_reset_event() noexcept
    {
      return manual_reset_event_wait_task{*this};
    }
  };
}
