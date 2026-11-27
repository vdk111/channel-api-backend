// Include the controller declaration.
#include "controllers/ChannelController.h"

// Include the Write database command service.
#include "services/ChannelCommandService.h"

// Include the Read database query service.
#include "services/ChannelQueryService.h"

// Include the Drogon framework.
#include <drogon/drogon.h>

// Include the Onnet JSON parser.
#include <onnet/json/json_parser.hpp>

// Include the schema registry.
#include <onnet/json/schema_registry.hpp>

// Include parser context.
#include <onnet/json/parser_context.hpp>

// Include parser error conversion.
#include <onnet/json/parse_error.hpp>

// Include integer conversion support.
#include <charconv>

// Include fixed-width integer types.
#include <cstdint>

// Include numeric limits.
#include <limits>

// Include one-time initialization support.
#include <mutex>

// Include exception support.
#include <stdexcept>

// Include strings.
#include <string>

// Include string views.
#include <string_view>

// Include error codes.
#include <system_error>

// Include move support.
#include <utility>

// Ensure CMake defines the schema directory.
#ifndef CHANNEL_SCHEMA_DIR
#error "CHANNEL_SCHEMA_DIR was not defined by CMake"
#endif

// Keep controller helper variables and functions private.
namespace
{

// Store loaded API schemas for the lifetime of the application.
onnet::json::OnnetJsonSchemaRegistry g_schemaRegistry;

// Ensure schemas are loaded only once.
std::once_flag g_schemaLoadFlag;

// Create an HTTP JSON response.
drogon::HttpResponsePtr makeJsonResponse(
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

    // Return the response.
    return response;
}

// Escape special characters in JSON strings.
std::string escapeJson(const std::string &value)
{
    // Store the escaped result.
    std::string result;

    // Process each character.
    for (unsigned char ch : value)
    {
        // Escape quotation marks.
        if (ch == '"')
        {
            result += "\\\"";
        }
        // Escape backslashes.
        else if (ch == '\\')
        {
            result += "\\\\";
        }
        // Escape newline characters.
        else if (ch == '\n')
        {
            result += "\\n";
        }
        // Escape carriage returns.
        else if (ch == '\r')
        {
            result += "\\r";
        }
        // Escape tabs.
        else if (ch == '\t')
        {
            result += "\\t";
        }
        // Escape other control characters.
        else if (ch < 0x20)
        {
            // Hexadecimal digits.
            const char hex[] = "0123456789abcdef";

            // Add the Unicode escape prefix.
            result += "\\u00";

            // Add the upper hexadecimal digit.
            result += hex[(ch >> 4) & 0x0F];

            // Add the lower hexadecimal digit.
            result += hex[ch & 0x0F];
        }
        // Copy normal characters.
        else
        {
            result += static_cast<char>(ch);
        }
    }

    // Return the escaped string.
    return result;
}

// Create a JSON response for an invalid input field.
drogon::HttpResponsePtr makeFieldError(
    const std::string &field,
    const std::string &message)
{
    // Construct the JSON error body.
    const std::string body =
        "{\"success\":false,"
        "\"error\":\"INVALID_FIELD\","
        "\"field\":\"" + escapeJson(field) + "\","
        "\"message\":\"" + escapeJson(message) + "\"}";

    // Return HTTP 400 Bad Request.
    return makeJsonResponse(drogon::k400BadRequest, body);
}

// Check whether a string contains only whitespace.
bool isBlank(const std::string &value)
{
    // Return true when no non-whitespace character exists.
    return value.find_first_not_of(" \t\n\r") == std::string::npos;
}

// Convert a string into a valid channel ID.
bool parseChannelId(
    const std::string &idText,
    uint32_t &channelId)
{
    // Reject an empty string.
    if (idText.empty())
    {
        return false;
    }

    // Point to the first character.
    const char *begin = idText.data();

    // Point one character beyond the end.
    const char *end = begin + idText.size();

    // Convert the string into an unsigned integer.
    const auto result = std::from_chars(begin, end, channelId);

    // Reject invalid input, overflow, or trailing characters.
    if (result.ec != std::errc{} || result.ptr != end)
    {
        return false;
    }

    // Channel ID must be greater than zero.
    if (channelId == 0)
    {
        return false;
    }

    // PostgreSQL INTEGER supports signed 32-bit values.
    if (channelId >
        static_cast<uint32_t>(std::numeric_limits<int32_t>::max()))
    {
        return false;
    }

    // The ID is valid.
    return true;
}

// Validate a channel ID and call the Query Service.
void handleGetChannelById(
    const std::string &idText,
    std::function<void(const drogon::HttpResponsePtr &)> &&callback)
{
    // Variable to hold the converted channel ID.
    uint32_t channelId = 0;

    // Validate the ID.
    if (!parseChannelId(idText, channelId))
    {
        // Return HTTP 400 for an invalid ID.
        callback(makeJsonResponse(
            drogon::k400BadRequest,
            R"({"success":false,"error":"INVALID_ID","message":"id must be a positive integer within the supported range"})"
        ));

        return;
    }

    // Ask the Query Service to retrieve the channel.
    getChannelByIdAsync(channelId, std::move(callback));
}

} // End of the unnamed namespace.

// Load JSON schemas before accepting HTTP requests.
void initializeChannelSchemas()
{
    // Execute schema loading only once.
    std::call_once(g_schemaLoadFlag, []()
    {
        // Load schema JSON files from the configured directory.
        g_schemaRegistry.loadDirectory(CHANNEL_SCHEMA_DIR);

        // Find the schema for the channel creation endpoint.
        const auto *schema =
            g_schemaRegistry.find("POST", "/createChannelInfo");

        // Stop startup if the required schema is missing.
        if (schema == nullptr)
        {
            throw std::runtime_error(
                "Schema for POST /createChannelInfo was not found"
            );
        }

        // Log successful schema initialization.
        LOG_INFO << "OnnetJsonParser schemas loaded successfully";
    });
}

// Handle POST /createChannelInfo.
void ChannelController::createChannelInfo(
    const drogon::HttpRequestPtr &request,
    std::function<void(const drogon::HttpResponsePtr &)> &&callback)
{
    // Confirm that the request uses POST.
    if (request->method() != drogon::Post)
    {
        // Create a method-not-allowed response.
        auto response = makeJsonResponse(
            drogon::k405MethodNotAllowed,
            R"({"success":false,"error":"METHOD_NOT_ALLOWED","message":"Use POST"})"
        );

        // Tell the client which HTTP method is allowed.
        response->addHeader("Allow", "POST");

        // Send the response.
        callback(response);

        return;
    }

    // Find the schema for the POST endpoint.
    const auto *schema =
        g_schemaRegistry.find("POST", "/createChannelInfo");

    // Return an error if the schema cannot be found.
    if (schema == nullptr)
    {
        callback(makeJsonResponse(
            drogon::k500InternalServerError,
            R"({"success":false,"error":"SCHEMA_NOT_FOUND","message":"API schema is unavailable"})"
        ));

        return;
    }

    // Get the incoming HTTP request body.
    const std::string_view requestBody = request->body();

    // Keep a parser context for each HTTP worker thread.
    thread_local onnet::json::ParserContext parserContext;

    // Keep a parser for each HTTP worker thread.
    thread_local onnet::json::OnnetJsonParser parser;

    // Clear errors from the previous parse.
    parserContext.reset();

    // Parse and validate the request JSON against the schema.
    const auto parseResult =
        parser.parse(*schema, requestBody, parserContext);

    // Reject invalid JSON or schema validation failures.
    if (!parseResult)
    {
        // Get the parser error details.
        const auto &error = parserContext.error;

        // Use the field name when available.
        const std::string field =
            error.field_name.empty() ? "request" : error.field_name;

        // Use the parser's message when available.
        const std::string message =
            error.message.empty()
                ? onnet::json::parseErrorToString(error.code)
                : error.message;

        // Return the validation error.
        callback(makeFieldError(field, message));

        return;
    }

    // Access the validated JSON view.
    const auto &json = parseResult.view;

    // Extract the channel ID.
    const uint32_t channelId = json.getUInt32("channel_id");

    // Reject channel ID zero.
    if (channelId == 0)
    {
        callback(makeFieldError(
            "channel_id",
            "channel_id must be greater than 0"
        ));

        return;
    }

    // Reject IDs outside PostgreSQL INTEGER range.
    if (channelId >
        static_cast<uint32_t>(std::numeric_limits<int32_t>::max()))
    {
        callback(makeFieldError(
            "channel_id",
            "channel_id exceeds the maximum supported value"
        ));

        return;
    }

    // Extract the channel name.
    const std::string channelName =
        std::string(json.getString("channel_name"));

    // Reject an empty or whitespace-only name.
    if (channelName.empty() || isBlank(channelName))
    {
        callback(makeFieldError(
            "channel_name",
            "channel_name cannot be empty"
        ));

        return;
    }

    // Enforce the existing 100-byte name limit.
    if (channelName.size() > 100)
    {
        callback(makeFieldError(
            "channel_name",
            "channel_name must not exceed 100 bytes"
        ));

        return;
    }

    // Extract the channel type.
    const uint32_t channelType = json.getUInt32("channel_type");

    // Accept only channel type 0 or 1.
    if (channelType != 0 && channelType != 1)
    {
        callback(makeFieldError(
            "channel_type",
            "channel_type must be 0 or 1"
        ));

        return;
    }

    // Extract the channel status.
    const uint32_t status = json.getUInt32("status");

    // Accept only status 0 or 1.
    if (status != 0 && status != 1)
    {
        callback(makeFieldError(
            "status",
            "status must be 0 or 1"
        ));

        return;
    }

    // Create the validated channel data structure.
    ChannelData data{
        channelId,
        channelName,
        channelType,
        status
    };

    // Send the data to the Command Service.
    // The Command Service writes to Write DB and the Outbox.
    insertChannelInfoAsync(
        std::move(data),
        std::move(callback)
    );
}

// Handle GET /channels?id=101.
void ChannelController::getChannelById(
    const drogon::HttpRequestPtr &request,
    std::function<void(const drogon::HttpResponsePtr &)> &&callback)
{
    // Read the channel ID from the query string.
    const std::string idText = request->getParameter("id");

    // Reject a missing ID.
    if (idText.empty())
    {
        callback(makeJsonResponse(
            drogon::k400BadRequest,
            R"({"success":false,"error":"INVALID_ID","message":"The id query parameter is required"})"
        ));

        return;
    }

    // Validate the ID and retrieve the channel.
    handleGetChannelById(idText, std::move(callback));
}

// Handle GET /channels/101.
void ChannelController::getChannelByPathId(
    const drogon::HttpRequestPtr &request,
    std::function<void(const drogon::HttpResponsePtr &)> &&callback,
    const std::string &channelIdText)
{
    // This route obtains the ID from the URL path.
    (void)request;

    // Validate the path ID and retrieve the channel.
    handleGetChannelById(channelIdText, std::move(callback));
}
