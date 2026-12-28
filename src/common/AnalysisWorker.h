#pragma once

#include "clipboard/ClipboardSnapshot.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string_view>
#include <thread>

namespace csg {

class CancelToken {
public:
    CancelToken(
        const std::atomic<std::uint64_t>& activeGeneration,
        std::uint64_t myGeneration,
        const std::atomic<bool>& stopping) noexcept
        : activeGeneration_(activeGeneration),
          myGeneration_(myGeneration),
          stopping_(stopping) {}

    [[nodiscard]] bool isCancelled() const noexcept {
        return stopping_.load(std::memory_order_acquire) ||
               activeGeneration_.load(std::memory_order_acquire) != myGeneration_;
    }

private:
    const std::atomic<std::uint64_t>& activeGeneration_;
    std::uint64_t myGeneration_ = 0;
    const std::atomic<bool>& stopping_;
};

class AnalysisWorker {
public:
    using CancellableAnalyzer = std::function<void(
        std::string_view normalizedUtf8,
        ClipboardSnapshot& snapshot,
        const CancelToken& cancel)>;
    using ResultCallback = std::function<void(ClipboardSnapshot&&)>;

    explicit AnalysisWorker(
        std::size_t maxTextBytes = constants::kDefaultMaxTextBytes);
    ~AnalysisWorker();

    AnalysisWorker(const AnalysisWorker&) = delete;
    AnalysisWorker& operator=(const AnalysisWorker&) = delete;

    void start(CancellableAnalyzer analyzer, ResultCallback onResult);
    void stop();

    // Enqueues a capture using latest-wins semantics; older queued items are
    // securely erased and any in-flight older analysis receives cancellation.
    void submit(ClipboardCapture&& capture);

    [[nodiscard]] bool isRunning() const noexcept;
    [[nodiscard]] std::uint64_t completedCount() const noexcept {
        return completedCount_.load(std::memory_order_acquire);
    }
    [[nodiscard]] std::uint64_t cancelledCount() const noexcept {
        return cancelledCount_.load(std::memory_order_acquire);
    }

private:
    struct WorkItem {
        std::uint64_t generation = 0;
        ClipboardCapture capture;
    };

    void workerLoop();

    ClipboardSnapshotService snapshotService_;
    CancellableAnalyzer analyzer_;
    ResultCallback onResult_;

    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::optional<WorkItem> pending_;
    std::thread worker_;

    std::atomic<bool> running_{false};
    std::atomic<bool> stopping_{false};
    std::atomic<std::uint64_t> latestGeneration_{0};
    std::atomic<std::uint64_t> completedCount_{0};
    std::atomic<std::uint64_t> cancelledCount_{0};
};

} // namespace csg
