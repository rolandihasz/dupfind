#pragma once

#include "types.h"

#include <QObject>

#include <atomic>

namespace dupfind {

// Drives one full duplicate scan entirely off the GUI thread.
//
// Usage: construct in the main thread, moveToThread() onto a dedicated
// QThread, setOptions(), then invoke startScan() (queued). Progress and the
// final ScanResult arrive as signals on the receiver's thread. cancel()
// only touches an atomic, so it is safe to call from the GUI thread at any
// time.
class ScanWorker : public QObject {
    Q_OBJECT
public:
    explicit ScanWorker(QObject *parent = nullptr);
    ~ScanWorker();

    void cancel(); // thread-safe: touches only an atomic

public slots:
    void setOptions(const ScanOptions &options); // call via queued invoke
    void startScan();                           // executes on the worker's thread

signals:
    void walkProgress(std::uint64_t filesScanned,
                      std::uint64_t bytesScanned,
                      std::uint64_t dirsScanned);
    void hashProgress(std::uint64_t done, std::uint64_t total);
    void scanCompleted(const ScanResult &result);
    void scanFailed(QString message);

private:
    ScanOptions     m_options;
    std::atomic_bool m_cancel{false};
};

} // namespace dupfind