// Single-threaded stand-ins for std::mutex / std::thread (WebAssembly build without threads).
// reSIDfp computes its filter tables in threads; here they simply run one after another.
#pragma once
#include <mutex>
#include <thread>
#include <utility>
namespace std
{
    struct mutex { void lock() {} void unlock() {} bool try_lock() { return true; } };
    struct thread
    {
        thread() = default;
        template <class F, class... A> explicit thread (F&& f, A&&... a) { std::forward<F> (f) (std::forward<A> (a)...); }
        void join() {}
        bool joinable() const { return false; }
    };
}

// No C++ exceptions in this build: reSIDfp only throws on invalid settings, which the
// demo never passes. A throw ends the program, try / catch become plain blocks.
#include <cstdlib>
#include <vector>
#include <string>
#include <memory>
#include <algorithm>
#include <cmath>
#define throw std::abort(), (void)
#define try if (true)
#define catch(...) else if (false)
