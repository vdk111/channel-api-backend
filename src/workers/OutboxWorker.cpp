// Include the Outbox worker declaration.
#include "workers/OutboxWorker.h"

// Include Drogon database and Redis functionality.
#include <drogon/drogon.h>

// Include future and promise support.
#include <future>

// Include exception support.
#include <exception>

// Include thread sleep functionality.
#include <chrono>

// Include string support.
#include <string>

// Construct the worker in a stopped state.
OutboxWorker::OutboxWorker()
    : running_(false)
{
}

// Stop the worker when the object is destroyed.
OutboxWorker::~OutboxWorker()
{
    // Request the worker to stop.
    stop();
}

// Start the background worker.
void OutboxWorker::start()
{
    // Avoid starting the worker more than once.
    if (running_.exchange(true))
    {
        return;
    }

    // Start the worker thread.
    workerThread_ = std::thread(&OutboxWorker::run, this);

    // Log that the worker started.
    LOG_INFO << "Outbox worker started";
}

// Stop the background worker.
void OutboxWorker::stop()
{
    // Tell the worker loop to finish.
    running_ = false;

    // Wait for the thread to finish if it is running.
    if (workerThread_.joinable())
    {
        workerThread_.join();
    }

    // Log that the worker stopped.
    LOG_INFO << "Outbox worker stopped";
}

// Main loop executed by the worker thread.
void OutboxWorker::run()
{
    // Continue until stop() changes the running flag.
    while (running_)
    {
        try
        {
            // Process one pending event.
            processPendingEvent();
        }
        // Catch database, Redis, and other standard exceptions.
        catch (const std::exception &error)
        {
            // Log the processing error.
            LOG_ERROR << "Outbox processing failed: "
                      << error.what();
        }
        // Catch any unknown exception.
        catch (...)
        {
            // Log an unknown worker error.
            LOG_ERROR << "Outbox processing failed with unknown error";
        }

        // Wait briefly before checking for another event.
        std::this_thread::sleep_for(
            std::chrono::milliseconds(500)
        );
    }
}

// Process one pending event.
void OutboxWorker::processPendingEvent()
{
    // Get the Write database client.
    auto writeDb = drogon::app().getDbClient("write_db");

    // Select the oldest unprocessed event.
    // This implementation assumes only one worker process is running.
    const auto events = writeDb->execSqlSync(
        "SELECT event_id, channel_id, channel_name, channel_type, status "
        "FROM outbox_events "
        "WHERE processed_at IS NULL "
        "ORDER BY event_id "
        "LIMIT 1"
    );

    // Return when no pending events exist.
    if (events.empty())
    {
        return;
    }

    // Access the oldest pending event.
    const auto &event = events[0];

    // Read its event ID.
    const long long eventId =
        event["event_id"].as<long long>();

    // Read the channel ID.
    const int channelId =
        event["channel_id"].as<int>();

    // Read the channel name.
    const std::string channelName =
        event["channel_name"].as<std::string>();

    // Read the channel type.
    const int channelType =
        event["channel_type"].as<int>();

    // Read the status.
    const int status =
        event["status"].as<int>();

    // Log which event is being processed.
    LOG_INFO << "Processing Outbox event"
             << " - event_id: " << eventId
             << " - channel_id: " << channelId;

    try
    {
        // Get the Read database client.
        auto readDb = drogon::app().getDbClient("read_db");

        // Insert or update the channel in Read PostgreSQL.
        // Repeating this operation is safe because channel_id is the primary key.
        readDb->execSqlSync(
            "INSERT INTO channel_info "
            "(channel_id, channel_name, channel_type, status) "
            "VALUES ($1, $2, $3, $4) "
            "ON CONFLICT (channel_id) DO UPDATE SET "
            "channel_name = EXCLUDED.channel_name, "
            "channel_type = EXCLUDED.channel_type, "
            "status = EXCLUDED.status",
            channelId,
            channelName,
            channelType,
            status
        );

        // Create the Redis cache key.
        const std::string cacheKey =
            "channel:" + std::to_string(channelId);

        // Get the Redis client.
        auto redis = drogon::app().getRedisClient();

        // Create a promise so this worker can wait for Redis completion.
        std::promise<void> redisPromise;

        // Obtain the future associated with the promise.
        auto redisFuture = redisPromise.get_future();

        // Delete the old cache value.
        redis->execCommandAsync(
            // Redis success callback.
            [&redisPromise](const drogon::nosql::RedisResult &)
            {
                // Signal that Redis deletion completed.
                redisPromise.set_value();
            },

            // Redis error callback.
            [&redisPromise](const std::exception &error)
            {
                // Pass the error to the waiting worker thread.
                try
                {
                    redisPromise.set_exception(
                        std::make_exception_ptr(error)
                    );
                }
                catch (...)
                {
                    // Do not allow promise errors to escape the callback.
                }
            },

            // Redis DEL command.
            "DEL %s",

            // Redis cache key.
            cacheKey.c_str()
        );

        // Wait until Redis confirms deletion.
        redisFuture.get();

        // Mark the event as processed only after Read DB and Redis succeed.
        writeDb->execSqlSync(
            "UPDATE outbox_events "
            "SET processed_at = CURRENT_TIMESTAMP, "
            "locked_until = NULL, "
            "last_error = NULL "
            "WHERE event_id = $1",
            eventId
        );

        // Log successful synchronization.
        LOG_INFO << "Outbox event processed successfully"
                 << " - event_id: " << eventId
                 << " - channel_id: " << channelId;
    }
    catch (const std::exception &error)
    {
        // Increment retry count and store the error.
        writeDb->execSqlSync(
            "UPDATE outbox_events "
            "SET retry_count = retry_count + 1, "
            "last_error = $2 "
            "WHERE event_id = $1",
            eventId,
            std::string(error.what())
        );

        // Log that the event will be retried.
        LOG_ERROR << "Outbox event will be retried"
                  << " - event_id: " << eventId
                  << " - reason: " << error.what();
    }
}
