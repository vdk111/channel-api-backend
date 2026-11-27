// Include the query service declaration.
#include "services/ChannelQueryService.h"

// Include Drogon functionality.
#include <drogon/drogon.h>

// Include exception support.
#include <exception>

// Include shared-pointer support.
#include <memory>

// Include string support.
#include <string>

// Keep helper functions private to this source file.
namespace
{

// Redis entries expire after five minutes.
constexpr int CACHE_TTL_SECONDS = 300;

// Create a JSON HTTP response.
drogon::HttpResponsePtr makeResponse(
    drogon::HttpStatusCode status,
    const std::string &body)
{
    // Create a new HTTP response.
    auto response = drogon::HttpResponse::newHttpResponse();

    // Set the HTTP status.
    response->setStatusCode(status);

    // Set the response type to JSON.
    response->setContentTypeCode(drogon::CT_APPLICATION_JSON);

    // Set the response body.
    response->setBody(body);

    // Return the response.
    return response;
}

// Escape characters that have special meaning in JSON strings.
std::string escapeJson(const std::string &value)
{
    // Store the escaped output.
    std::string result;

    // Process each character.
    for (unsigned char ch : value)
    {
        // Escape a quotation mark.
        if (ch == '"')
        {
            result += "\\\"";
        }
        // Escape a backslash.
        else if (ch == '\\')
        {
            result += "\\\\";
        }
        // Escape a newline.
        else if (ch == '\n')
        {
            result += "\\n";
        }
        // Escape a carriage return.
        else if (ch == '\r')
        {
            result += "\\r";
        }
        // Escape a tab.
        else if (ch == '\t')
        {
            result += "\\t";
        }
        // Escape other control characters.
        else if (ch < 0x20)
        {
            // Hexadecimal digits used for JSON escaping.
            const char hex[] = "0123456789abcdef";

            // Add the Unicode escape prefix.
            result += "\\u00";

            // Add the upper hexadecimal digit.
            result += hex[(ch >> 4) & 0x0F];

            // Add the lower hexadecimal digit.
            result += hex[ch & 0x0F];
        }
        // Copy ordinary characters.
        else
        {
            result += static_cast<char>(ch);
        }
    }

    // Return the escaped string.
    return result;
}

// Create the Redis key for a channel.
std::string makeCacheKey(uint32_t channelId)
{
    // Use a unique key for each channel.
    return "channel:" + std::to_string(channelId);
}

// Convert a database row into the API JSON response.
std::string makeChannelJson(const drogon::orm::Row &row)
{
    // Read the channel ID.
    const int id = row["channel_id"].as<int>();

    // Read the channel name.
    const std::string name =
        row["channel_name"].as<std::string>();

    // Read the channel type.
    const int type = row["channel_type"].as<int>();

    // Read the channel status.
    const int status = row["status"].as<int>();

    // Build and return the JSON response.
    return
        "{\"success\":true,\"data\":{"
        "\"channel_id\":" + std::to_string(id) + ","
        "\"channel_name\":\"" + escapeJson(name) + "\","
        "\"channel_type\":" + std::to_string(type) + ","
        "\"status\":" + std::to_string(status) +
        "}}";
}

// Query Read PostgreSQL after a Redis cache miss.
void queryReadDatabase(
    uint32_t channelId,
    const std::shared_ptr<HttpResponseCallback> &callback)
{
    // Get the named Read PostgreSQL client.
    auto readDb = drogon::app().getDbClient("read_db");

    // Execute a parameterized SELECT query.
    readDb->execSqlAsync(
        // SQL query.
        "SELECT channel_id, channel_name, channel_type, status "
        "FROM channel_info WHERE channel_id = $1 LIMIT 1",

        // Callback when PostgreSQL returns a result.
        [channelId, callback](
            const drogon::orm::Result &result)
        {
            // Return 404 if the channel does not exist.
            if (result.empty())
            {
                (*callback)(makeResponse(
                    drogon::k404NotFound,
                    R"({"success":false,"error":"CHANNEL_NOT_FOUND","message":"Channel not found"})"
                ));

                return;
            }

            // Convert the database row into JSON.
            const std::string body = makeChannelJson(result[0]);

            // Create the Redis cache key.
            const std::string key = makeCacheKey(channelId);

            // Get the configured Redis client.
            auto redis = drogon::app().getRedisClient();

            // Store the response in Redis with a five-minute TTL.
            redis->execCommandAsync(
                // Redis success callback.
                [channelId](const drogon::nosql::RedisResult &)
                {
                    // Log successful cache population.
                    LOG_INFO << "Redis cache populated"
                             << " - channel_id: " << channelId;
                },

                // Redis error callback.
                [channelId](const std::exception &error)
                {
                    // Log the error without failing the API response.
                    LOG_ERROR << "Redis SETEX failed"
                              << " - channel_id: " << channelId
                              << " - reason: " << error.what();
                },

                // Redis command format.
                "SETEX %s %d %s",

                // Redis key.
                key.c_str(),

                // Expiry in seconds.
                CACHE_TTL_SECONDS,

                // JSON value to cache.
                body.c_str()
            );

            // Return the Read database result.
            (*callback)(makeResponse(
                drogon::k200OK,
                body
            ));
        },

        // Callback when the Read database query fails.
        [callback, channelId](const std::exception_ptr &error)
        {
            // Log the database exception.
            try
            {
                // Rethrow the captured exception.
                if (error)
                {
                    std::rethrow_exception(error);
                }
            }
            // Catch a standard exception.
            catch (const std::exception &exception)
            {
                // Log the database error.
                LOG_ERROR << "Read DB query failed"
                          << " - channel_id: " << channelId
                          << " - reason: " << exception.what();
            }
            // Catch any unknown exception.
            catch (...)
            {
                // Log an unknown error.
                LOG_ERROR << "Read DB query failed with unknown error";
            }

            // Return HTTP 500.
            (*callback)(makeResponse(
                drogon::k500InternalServerError,
                R"({"success":false,"error":"DATABASE_ERROR","message":"Unable to retrieve channel"})"
            ));
        },

        // Bind the requested channel ID to $1.
        channelId
    );
}

} // End of the unnamed namespace.

// Retrieve a channel using Redis and Read PostgreSQL.
void getChannelByIdAsync(
    uint32_t channelId,
    HttpResponseCallback callback)
{
    // Keep the callback alive across asynchronous operations.
    auto sharedCallback =
        std::make_shared<HttpResponseCallback>(std::move(callback));

    // Generate the channel's Redis key.
    const std::string key = makeCacheKey(channelId);

    // Get the configured Redis client.
    auto redis = drogon::app().getRedisClient();

    // Ask Redis for the channel.
    redis->execCommandAsync(
        // Redis success callback.
        [channelId, key, sharedCallback](
            const drogon::nosql::RedisResult &result)
        {
            // Check whether Redis returned a value.
            if (!result.isNil())
            {
                // Convert the cached value into a string.
                const std::string cachedJson = result.asString();

                // Log a cache hit.
                LOG_INFO << "Redis cache hit"
                         << " - channel_id: " << channelId;

                // Return the cached JSON response.
                (*sharedCallback)(makeResponse(
                    drogon::k200OK,
                    cachedJson
                ));

                return;
            }

            // Log a cache miss.
            LOG_INFO << "Redis cache miss"
                     << " - channel_id: " << channelId;

            // Retrieve the data from Read PostgreSQL.
            queryReadDatabase(channelId, sharedCallback);
        },

        // Redis error callback.
        [channelId, sharedCallback](
            const std::exception &error)
        {
            // Log the Redis error.
            LOG_ERROR << "Redis GET failed"
                      << " - channel_id: " << channelId
                      << " - reason: " << error.what();

            // Redis is a cache, so fall back to Read PostgreSQL.
            queryReadDatabase(channelId, sharedCallback);
        },

        // Redis GET command.
        "GET %s",

        // Redis key.
        key.c_str()
    );
}
