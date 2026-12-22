// One of the app's jobs off the window's thread (std::async): started, asked whether it is done, its result taken.
// A thread that cannot be had and an exception inside the work end here, with a line on the console - an exception
// leaving a take would leave the main loop, and Bedrock would end. Header-only: Application.h holds the jobs.
#pragma once

#include <chrono>
#include <exception>
#include <future>
#include <iostream>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

namespace SCMiner {

template <class T>
class AppJob {
public:
    // `work` on a thread of its own. False where no thread was to be had: the job is as it was, and its caller asks
    // again when its schedule says so.
    template <class F>
    bool start(F&& work) {
        try {
            future_ = std::async(std::launch::async, std::forward<F>(work));
            return true;
        } catch (const std::system_error&) {
            return false;
        }
    }
    // Started and not taken yet...
    bool busy() const { return future_.valid(); }
    // ...and the work done: take() does not wait
    bool ready() const {
        return future_.valid() && future_.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }
    // The work's result, waited for where it is not done yet. Nothing where the work threw: the console says
    // "<what> failed: <the exception's text>", and `why`, where given, gets that text for the caller's failed result.
    std::optional<T> take(const char* what, std::string* why = nullptr) {
        std::string failure;
        try {
            return future_.get();
        } catch (const std::exception& e) {
            failure = e.what();
        } catch (...) {
            failure = "an exception of no known kind";
        }
        std::cerr << what << " failed: " << failure << std::endl;
        if (why) *why = failure;
        return std::nullopt;
    }
    // Waits until the work is done; its result stays to be taken
    void finish() const {
        if (future_.valid()) future_.wait();
    }

private:
    std::future<T> future_;
};

}  // namespace SCMiner
