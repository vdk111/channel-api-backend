#ifndef OUTBOX_WORKER_H
#define OUTBOX_WORKER_H

// Include atomic variables for safe worker shutdown.
#include <atomic>

// Include thread support.
#include <thread>

// Declare the OutboxWorker class.
class OutboxWorker
{
public:

    // Constructor for the worker.
    OutboxWorker();

    // Destructor stops the worker before destroying it.
    ~OutboxWorker();

    // Prevent copying the worker.
    OutboxWorker(const OutboxWorker &) = delete;

    // Prevent assigning the worker.
    OutboxWorker &operator=(const OutboxWorker &) = delete;

    // Start the background processing thread.
    void start();

    // Ask the background thread to stop.
    void stop();

private:

    // Main function executed by the background thread.
    void run();

    // Process one pending Outbox event.
    void processPendingEvent();

    // Indicates whether the worker should continue running.
    std::atomic<bool> running_;

    // Holds the background worker thread.
    std::thread workerThread_;
};

#endif // OUTBOX_WORKER_H
