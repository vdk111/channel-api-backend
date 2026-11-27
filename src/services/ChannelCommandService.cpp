// Include the command service declaration.
#include "services/ChannelCommandService.h"

// Include Drogon database functionality.
#include <drogon/drogon.h>

// Include shared-pointer support.
#include <memory>

// Include string support.
#include <string>

// Include exception handling.
#include <exception>

// Keep helper functions private to this source file.
namespace
{

// Create an HTTP JSON response.
drogon::HttpResponsePtr makeResponse(
    drogon::HttpStatusCode status,
    const std::string &body)
{
    // Create a new HTTP response.
    auto response = drogon::HttpResponse::newHttpResponse();

    // Set the HTTP status code.
    response->setStatusCode(status);

    // Set the response content type to JSON.
    response->setContentTypeCode(drogon::CT_APPLICATION_JSON);

    // Set the response body.
    response->setBody(body);

    // Return the completed response.
    return response;
}

// Handle a successful database operation.
void handleSuccess(
    const drogon::orm::Result &result,
    const std::shared_ptr<HttpResponseCallback> &callback,
    uint32_t channelId)
{
    // An empty result means the channel ID already exists.
    if (result.empty())
    {
        // Return HTTP 409 Conflict.
        (*callback)(makeResponse(
            drogon::k409Conflict,
            R"({"success":false,"error":"CHANNEL_ALREADY_EXISTS","message":"Channel ID already exists"})"
        ));

        // Stop processing.
        return;
    }

    // Log successful insertion into Write DB and Outbox.
    LOG_INFO << "Channel and Outbox event inserted"
             << " - channel_id: " << channelId;

    // Return HTTP 201 Created.
    (*callback)(makeResponse(
        drogon::k201Created,
        R"({"success":true,"message":"Channel created; synchronization queued"})"
    ));
}

// Handle a database failure.
void handleError(
    const std::exception_ptr &error,
    const std::shared_ptr<HttpResponseCallback> &callback,
    uint32_t channelId)
{
    // Try to obtain the database error details.
    try
    {
        // Rethrow the captured exception.
        if (error)
        {
            std::rethrow_exception(error);
        }
    }
    // Catch normal C++ exceptions.
    catch (const std::exception &exception)
    {
        // Write the database error to the application log.
        LOG_ERROR << "Write DB insert failed"
                  << " - channel_id: " << channelId
                  << " - reason: " << exception.what();
    }
    // Catch any other type of exception.
    catch (...)
    {
        // Log an unknown database error.
        LOG_ERROR << "Write DB insert failed with unknown error";
    }

    // Return HTTP 500 to the client.
    (*callback)(makeResponse(
        drogon::k500InternalServerError,
        R"({"success":false,"error":"DATABASE_ERROR","message":"Unable to create channel"})"
    ));
}

} // End of the unnamed namespace.

// Insert channel information and an Outbox event.
void insertChannelInfoAsync(
    ChannelData data,
    HttpResponseCallback callback)
{
    // This single SQL statement inserts the channel first.
    // The second CTE inserts an Outbox event only if the first insert succeeds.
    // Both operations belong to one PostgreSQL statement and transaction.
    const std::string sql = R"(
        WITH inserted_channel AS
        (
            INSERT INTO channel_info
            (
                channel_id,
                channel_name,
                channel_type,
                status
            )
            VALUES ($1, $2, $3, $4)
            ON CONFLICT (channel_id) DO NOTHING
            RETURNING
                channel_id,
                channel_name,
                channel_type,
                status
        ),
        inserted_event AS
        (
            INSERT INTO outbox_events
            (
                event_type,
                channel_id,
                channel_name,
                channel_type,
                status
            )
            SELECT
                'CHANNEL_CREATED',
                channel_id,
                channel_name,
                channel_type,
                status
            FROM inserted_channel
            RETURNING event_id
        )
        SELECT event_id
        FROM inserted_event
    )";

    // Save the ID for logging.
    const uint32_t channelId = data.channelId;

    // Store the callback in a shared pointer.
    // This keeps it alive until the asynchronous database operation finishes.
    auto sharedCallback =
        std::make_shared<HttpResponseCallback>(std::move(callback));

    // Get the named Write PostgreSQL client.
    auto writeDb = drogon::app().getDbClient("write_db");

    // Execute the statement asynchronously.
    writeDb->execSqlAsync(
        // SQL statement.
        sql,

        // Callback for successful execution.
        [sharedCallback, channelId](
            const drogon::orm::Result &result)
        {
            // Send the success or duplicate response.
            handleSuccess(result, sharedCallback, channelId);
        },

        // Callback for database errors.
        [sharedCallback, channelId](
            const std::exception_ptr &error)
        {
            // Send the database error response.
            handleError(error, sharedCallback, channelId);
        },

        // Bind the channel ID to $1.
        data.channelId,

        // Bind the channel name to $2.
        data.channelName,

        // Bind the channel type to $3.
        data.channelType,

        // Bind the status to $4.
        data.status
    );
}
