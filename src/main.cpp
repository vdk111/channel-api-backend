// Include the Drogon framework.
#include <drogon/drogon.h>

// Include the channel controller.
#include "controllers/ChannelController.h"

// Include the Outbox worker.
#include "workers/OutboxWorker.h"

// Include environment-variable support.
#include <cstdlib>

// Include file-reading support.
#include <fstream>

// Include memory management.
#include <memory>

// Include string-stream support.
#include <sstream>

// Include string support.
#include <string>

// Include move support.
#include <utility>

// Read a documentation file from the configured documentation directory.
std::string readDocumentationFile(const std::string &fileName)
{
    // Construct the complete file path.
    const std::string filePath =
        std::string(OPENAPI_DOCS_DIR) + "/" + fileName;

    // Open the file in binary read mode.
    std::ifstream file(filePath, std::ios::in | std::ios::binary);

    // Return an empty string if the file cannot be opened.
    if (!file.is_open())
    {
        LOG_ERROR << "Unable to open documentation file: " << filePath;
        return {};
    }

    // Create a stream to hold the file content.
    std::ostringstream content;

    // Copy the complete file into the stream.
    content << file.rdbuf();

    // Return the file content.
    return content.str();
}

// Create an HTTP response for a documentation file.
drogon::HttpResponsePtr createDocumentationResponse(
    const std::string &fileName,
    const std::string &contentType)
{
    // Read the requested documentation file.
    const std::string content = readDocumentationFile(fileName);

    // Return 404 if the file is missing or empty.
    if (content.empty())
    {
        auto response = drogon::HttpResponse::newHttpResponse();
        response->setStatusCode(drogon::k404NotFound);
        response->setContentTypeCode(drogon::CT_TEXT_PLAIN);
        response->setBody("Documentation file not found.");
        return response;
    }

    // Create a successful response.
    auto response = drogon::HttpResponse::newHttpResponse();

    // Set the documentation content type.
    response->setContentTypeString(contentType);

    // Attach the documentation content.
    response->setBody(content);

    // Return the response.
    return response;
}

// Read an environment variable or return a default value.
std::string environmentValue(
    const char *name,
    const char *fallback)
{
    // Read the environment variable.
    const char *value = std::getenv(name);

    // Use the environment value when it exists and is not empty.
    if (value != nullptr && value[0] != '\0')
    {
        return std::string(value);
    }

    // Otherwise, use the supplied default.
    return std::string(fallback);
}

// Start the backend application.
int main()
{
    // Get the global Drogon application instance.
    auto &app = drogon::app();

    // Configure the application log directory.
    app.setLogPath(
        "/home/vinayak/workspace/project/channel_backup1/logs",
        "channel_backup1"
    );

    // Enable debug-level application logging.
    app.setLogLevel(trantor::Logger::kDebug);

    // Use local time in log timestamps.
    app.setLogLocalTime(true);

    // Log application startup.
    LOG_INFO << "Channel Backup 1 application is starting";

    // Configure the Write PostgreSQL connection.
    app.createDbClient(
        "postgresql",
        environmentValue("CHANNEL_WRITE_DB_HOST", "127.0.0.1"),
        std::stoi(environmentValue("CHANNEL_WRITE_DB_PORT", "5432")),
        environmentValue("CHANNEL_WRITE_DB_NAME", "channel_write_db"),
        environmentValue("CHANNEL_WRITE_DB_USER", "app_user"),
        environmentValue("CHANNEL_WRITE_DB_PASSWORD", ""),
        4,
        "",
        "write_db",
        false,
        "",
        5.0,
        false
    );

    // Configure the Read PostgreSQL connection.
    app.createDbClient(
        "postgresql",
        environmentValue("CHANNEL_READ_DB_HOST", "127.0.0.1"),
        std::stoi(environmentValue("CHANNEL_READ_DB_PORT", "5432")),
        environmentValue("CHANNEL_READ_DB_NAME", "channel_read_db"),
        environmentValue("CHANNEL_READ_DB_USER", "app_user"),
        environmentValue("CHANNEL_READ_DB_PASSWORD", ""),
        4,
        "",
        "read_db",
        false,
        "",
        5.0,
        false
    );

    // Configure the Redis client.
    app.createRedisClient(
        environmentValue("CHANNEL_REDIS_HOST", "127.0.0.1"),
        std::stoi(environmentValue("CHANNEL_REDIS_PORT", "6379")),
        "default",
        environmentValue("CHANNEL_REDIS_PASSWORD", ""),
        4,
        false,
        5.0
    );

    // Log successful client configuration.
    LOG_INFO << "Write DB, Read DB and Redis clients configured";

    // Load the OnnetJsonParser schemas before accepting requests.
    try
    {
        // Initialize the API validation schemas.
        initializeChannelSchemas();
    }
    catch (const std::exception &error)
    {
        // Log the schema initialization error.
        LOG_ERROR << "Schema initialization failed: " << error.what();

        // Stop application startup.
        return 1;
    }

    // Create one shared controller instance.
    auto controller = std::make_shared<ChannelController>();

    // Register POST /createChannelInfo.
    app.registerHandler(
        "/createChannelInfo",
        [controller](
            const drogon::HttpRequestPtr &request,
            std::function<void(const drogon::HttpResponsePtr &)> &&callback)
        {
            // Forward the request to the controller.
            controller->createChannelInfo(
                request,
                std::move(callback)
            );
        },
        {drogon::Post}
    );

    // Register GET /channels?id=101.
    app.registerHandler(
        "/channels",
        [controller](
            const drogon::HttpRequestPtr &request,
            std::function<void(const drogon::HttpResponsePtr &)> &&callback)
        {
            // Forward the request to the controller.
            controller->getChannelById(
                request,
                std::move(callback)
            );
        },
        {drogon::Get}
    );

    // Register GET /channels/101.
    app.registerHandler(
        "/channels/{1}",
        [controller](
            const drogon::HttpRequestPtr &request,
            std::function<void(const drogon::HttpResponsePtr &)> &&callback,
            const std::string &channelIdText)
        {
            // Forward the request and path ID to the controller.
            controller->getChannelByPathId(
                request,
                std::move(callback),
                channelIdText
            );
        },
        {drogon::Get}
    );

    // Register GET /docs for Swagger UI.
    app.registerHandler(
        "/docs",
        [](
            const drogon::HttpRequestPtr &request,
            std::function<void(const drogon::HttpResponsePtr &)> &&callback)
        {
            // The request object is not needed for this endpoint.
            (void)request;

            // Read the Swagger HTML file.
            auto response = createDocumentationResponse(
                "index.html",
                "text/html; charset=utf-8"
            );

            // Send the HTML response.
            callback(response);
        },
        {drogon::Get}
    );

    // Register GET /openapi.yaml.
    app.registerHandler(
        "/openapi.yaml",
        [](
            const drogon::HttpRequestPtr &request,
            std::function<void(const drogon::HttpResponsePtr &)> &&callback)
        {
            // The request object is not needed for this endpoint.
            (void)request;

            // Read the OpenAPI YAML file.
            auto response = createDocumentationResponse(
                "openapi.yaml",
                "application/yaml; charset=utf-8"
            );

            // Send the YAML response.
            callback(response);
        },
        {drogon::Get}
    );

   // Create the Outbox worker.
OutboxWorker outboxWorker;

// Register a callback that runs after Drogon starts its event loop.
// The worker can safely access database and Redis clients at this point.
app.registerBeginningAdvice([&outboxWorker]()
{
    // Start the background worker after Drogon has started.
    outboxWorker.start();
});

// Listen for incoming HTTP requests on port 8074.
app.addListener("0.0.0.0", 8074);
    // Configure four Drogon HTTP worker threads.
    app.setThreadNum(4);

    // Log the registered routes.
    LOG_INFO << "POST /createChannelInfo registered";
    LOG_INFO << "GET /channels registered";
    LOG_INFO << "GET /channels/{1} registered";
    LOG_INFO << "GET /docs registered";
    LOG_INFO << "GET /openapi.yaml registered";

    // Log that the server is ready to run.
    LOG_INFO << "Application configuration completed";

    // Start the HTTP server.
    app.run();

    // Stop the Outbox worker after the server stops.
    outboxWorker.stop();

    // Return success.
    return 0;
}
