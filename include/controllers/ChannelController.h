#ifndef CHANNEL_CONTROLLER_H
#define CHANNEL_CONTROLLER_H

// Include Drogon's HTTP controller-related declarations.
#include <drogon/HttpController.h>

// Include the function wrapper.
#include <functional>

// Include string support.
#include <string>

// Declare the ChannelController class.
class ChannelController
{
public:

    // Handle POST /createChannelInfo.
    void createChannelInfo(
        // Incoming HTTP request.
        const drogon::HttpRequestPtr &request,

        // Callback used to return the HTTP response.
        std::function<void(const drogon::HttpResponsePtr &)> &&callback
    );

    // Handle GET /channels?id=101.
    void getChannelById(
        // Incoming HTTP request.
        const drogon::HttpRequestPtr &request,

        // Callback used to return the HTTP response.
        std::function<void(const drogon::HttpResponsePtr &)> &&callback
    );

    // Handle GET /channels/101.
    void getChannelByPathId(
        // Incoming HTTP request.
        const drogon::HttpRequestPtr &request,

        // Callback used to return the HTTP response.
        std::function<void(const drogon::HttpResponsePtr &)> &&callback,

        // Channel ID extracted from the URL path.
        const std::string &channelIdText
    );
};

// Load the OnnetJsonParser schema before starting the server.
void initializeChannelSchemas();

#endif // CHANNEL_CONTROLLER_H
