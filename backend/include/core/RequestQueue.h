#pragma once
// Every change to stored data goes through here: HTTP threads enqueue, ONE worker
// dequeues in FIFO order. The circular queue itself is plain (not thread-safe);
// this class adds the mutex, the wake-up and back-pressure around it.
#include <condition_variable>
#include <exception>
#include <functional>
#include <future>
#include <memory>
#include <thread>
#include "core/Error.h"
#include "core/Store.h"

namespace sw {

class RequestQueue {
public:
    RequestQueue(Store& store, size_t capacity) : store_(store), queue_(capacity) {}
    ~RequestQueue() { stop(); }

    void start() {
        worker_ = std::thread([this] { run(); });
    }
    void stop() {
        {
            std::lock_guard<std::mutex> l(m_);
            if (stopping_) return;
            stopping_ = true;
        }
        wake_.notify_all();
        if (worker_.joinable()) worker_.join();
    }

    // Runs fn on the worker with exclusive access to the store and waits until its
    // effects are on disk. Exceptions thrown by fn come back to the caller.
    template <class F>
    auto submit(F fn) -> decltype(fn()) {
        using R = decltype(fn());
        auto job = std::make_shared<Job>();
        auto result = std::make_shared<std::unique_ptr<R>>();
        job->run = [fn = std::move(fn), result]() mutable {
            *result = std::make_unique<R>(fn());
        };
        auto done = job->done.get_future();
        {
            std::lock_guard<std::mutex> l(m_);
            if (stopping_) throw ApiError(503, "shutting_down", "The server is restarting. Try again in a moment.", 5);
            if (!queue_.enqueue(job)) {
                ++rejected_;
                throw ApiError(503, "queue_full",
                               "The server is busy. Nothing was changed. Try again in a few seconds.", 2);
            }
            if (queue_.size() > peak_) peak_ = queue_.size();
        }
        wake_.notify_one();
        done.get();
        return std::move(**result);
    }

    struct Stats {
        size_t length, capacity, peak;
        uint64_t processed, rejected, batches;
    };
    Stats stats() const {
        std::lock_guard<std::mutex> l(m_);
        return {queue_.size(), queue_.capacity(), peak_, processed_, rejected_, batches_};
    }

private:
    struct Job {
        std::function<void()> run;
        std::promise<void> done;
        std::exception_ptr error;
    };

    void run() {
        auto lastCheckpoint = std::chrono::steady_clock::now();
        for (;;) {
            std::vector<std::shared_ptr<Job>> batch;
            {
                std::unique_lock<std::mutex> l(m_);
                wake_.wait_for(l, std::chrono::seconds(5), [this] { return stopping_ || !queue_.empty(); });
                std::shared_ptr<Job> j;
                while (batch.size() < 64 && queue_.dequeue(j))
                    batch.push_back(std::move(j));
                if (batch.empty() && stopping_) break;
            }
            if (!batch.empty()) {
                {
                    std::unique_lock<std::shared_mutex> l(store_.mutex);
                    for (auto& j : batch) {  // strictly in arrival order
                        try {
                            store_.requireHealthy();
                            j->run();
                        } catch (...) {
                            j->error = std::current_exception();
                        }
                    }
                }
                std::exception_ptr diskError;
                try {
                    store_.sync();
                } catch (...) {
                    diskError = std::current_exception();
                }  // one fsync for the batch
                {
                    std::lock_guard<std::mutex> l(m_);
                    processed_ += batch.size();
                    ++batches_;
                }
                for (auto& j : batch) {
                    if (j->error)
                        j->done.set_exception(j->error);
                    else if (diskError)
                        j->done.set_exception(diskError);
                    else
                        j->done.set_value();
                }
            }
            auto now = std::chrono::steady_clock::now();
            if (now - lastCheckpoint > std::chrono::seconds(60)) {
                try {
                    store_.checkpoint();
                } catch (const std::exception& e) {
                    store_.log("checkpoint failed: " + std::string(e.what()));
                }
                lastCheckpoint = now;
            }
        }
        try {
            store_.checkpoint();
        } catch (const std::exception& e) {
            store_.log("final checkpoint failed: " + std::string(e.what()));
        }
    }

    Store& store_;
    mutable std::mutex m_;
    std::condition_variable wake_;
    CircularQueue<std::shared_ptr<Job>> queue_;
    std::thread worker_;
    bool stopping_ = false;
    size_t peak_ = 0;
    uint64_t processed_ = 0, rejected_ = 0, batches_ = 0;
};

}  // namespace sw
