#include "common/AnalysisWorker.h"

namespace csg {

AnalysisWorker::AnalysisWorker(std::size_t maxTextBytes)
    : snapshotService_(maxTextBytes) {}

AnalysisWorker::~AnalysisWorker() {
    stop();
}

void AnalysisWorker::start(CancellableAnalyzer analyzer, ResultCallback onResult) {
    stop();
    {
        std::lock_guard lock(mutex_);
        analyzer_ = std::move(analyzer);
        onResult_ = std::move(onResult);
        stopping_.store(false, std::memory_order_release);
        running_.store(true, std::memory_order_release);
    }
    worker_ = std::thread(&AnalysisWorker::workerLoop, this);
}

void AnalysisWorker::stop() {
    stopping_.store(true, std::memory_order_release);
    {
        std::lock_guard lock(mutex_);
        if (pending_.has_value()) {
            ClipboardSnapshotService::secureErase(pending_->capture.utf8Text);
            pending_.reset();
        }
    }
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
    running_.store(false, std::memory_order_release);
}

void AnalysisWorker::submit(ClipboardCapture&& capture) {
    if (!running_.load(std::memory_order_acquire) || stopping_.load(std::memory_order_acquire)) {
        ClipboardSnapshotService::secureErase(capture.utf8Text);
        return;
    }

    const std::uint64_t gen = latestGeneration_.fetch_add(1, std::memory_order_acq_rel) + 1;
    {
        std::lock_guard lock(mutex_);
        if (pending_.has_value()) {
            // Drop superseded queued capture immediately and scrub its raw text.
            ClipboardSnapshotService::secureErase(pending_->capture.utf8Text);
            cancelledCount_.fetch_add(1, std::memory_order_relaxed);
        }
        pending_ = WorkItem{gen, std::move(capture)};
    }
    cv_.notify_one();
}

bool AnalysisWorker::isRunning() const noexcept {
    return running_.load(std::memory_order_acquire);
}

void AnalysisWorker::workerLoop() {
    while (true) {
        std::optional<WorkItem> item;
        {
            std::unique_lock lock(mutex_);
            cv_.wait(lock, [this]() {
                return stopping_.load(std::memory_order_acquire) || pending_.has_value();
            });

            if (stopping_.load(std::memory_order_acquire)) {
                break;
            }

            item = std::move(pending_);
            pending_.reset();
        }

        if (!item.has_value()) {
            continue;
        }

        CancelToken cancel(latestGeneration_, item->generation, stopping_);
        if (cancel.isCancelled()) {
            ClipboardSnapshotService::secureErase(item->capture.utf8Text);
            cancelledCount_.fetch_add(1, std::memory_order_relaxed);
            continue;
        }

        ClipboardSnapshot snapshot = snapshotService_.createAndAnalyze(
            std::move(item->capture),
            [this, &cancel](std::string_view normalizedUtf8, ClipboardSnapshot& snap) {
                if (cancel.isCancelled()) {
                    snap.analysisStatus = AnalysisStatus::Cancelled;
                    snap.riskLevel = RiskLevel::Unknown;
                    return;
                }
                if (analyzer_) {
                    analyzer_(normalizedUtf8, snap, cancel);
                }
            });

        if (cancel.isCancelled() || snapshot.analysisStatus == AnalysisStatus::Cancelled) {
            cancelledCount_.fetch_add(1, std::memory_order_relaxed);
            continue;
        }

        completedCount_.fetch_add(1, std::memory_order_relaxed);
        if (onResult_) {
            onResult_(std::move(snapshot));
        }
    }
}

} // namespace csg
