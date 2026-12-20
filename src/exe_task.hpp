#pragma once

// Coroutines for ported EXE handlers.
//
// The EXE's special handlers block on modal dialogs (FUN_1070_31cd returns the
// button pressed). The engine's dialogs are asynchronous popups, so a ported
// handler that needs the answer is written as a coroutine:
//
//     ExeTask Engine::some_handler(int sid) {
//         if (co_await ask(0x139c)) { ... }
//     }
//
// The task starts running immediately and suspends at each co_await until the
// popup is answered. If the popup is thrown away unanswered (loading a game
// clears the queue), the suspended task is destroyed with it.

#include <coroutine>
#include <exception>
#include <functional>
#include <memory>

namespace e3 {

struct ExeTask {
    struct promise_type {
        ExeTask get_return_object() noexcept { return {}; }
        std::suspend_never initial_suspend() noexcept { return {}; }
        std::suspend_never final_suspend() noexcept { return {}; }
        void return_void() noexcept {}
        void unhandled_exception() noexcept { std::terminate(); }
    };
};

// Owns a suspended coroutine until it is resumed; destroys it otherwise.
class TaskHandle {
public:
    explicit TaskHandle(std::coroutine_handle<> h) : h_(h) {}
    TaskHandle(const TaskHandle&) = delete;
    TaskHandle& operator=(const TaskHandle&) = delete;
    ~TaskHandle() {
        if (h_) h_.destroy();
    }
    void resume() {
        auto h = h_;
        h_ = nullptr;
        if (h) h.resume();
    }
    void release() { h_ = nullptr; }

private:
    std::coroutine_handle<> h_;
};

// Awaits a value delivered through a callback. `start` receives the callback
// to call with the result, once; it may call it straight away. Only that
// callback owns the suspended task, so discarding it destroys the task.
template <typename T>
struct CallbackAwait {
    std::function<void(std::function<void(T)>)> start;
    T result{};

    struct Ctl {
        T* out = nullptr;
        bool done = false;
        bool suspended = false;
        std::unique_ptr<TaskHandle> handle;
    };

    bool await_ready() const noexcept { return false; }
    bool await_suspend(std::coroutine_handle<> h) {
        auto ctl = std::make_shared<Ctl>();
        ctl->out = &result;
        ctl->handle = std::make_unique<TaskHandle>(h);
        start([ctl](T v) {
            if (ctl->done) return;
            *ctl->out = v;
            ctl->done = true;
            if (ctl->suspended) {
                auto handle = std::move(ctl->handle);
                handle->resume();
            }
        });
        if (ctl->done) { // answered synchronously: keep running without suspending
            ctl->handle->release();
            ctl->handle.reset();
            return false;
        }
        ctl->suspended = true;
        return true;
    }
    T await_resume() const noexcept { return result; }
};

} // namespace e3
