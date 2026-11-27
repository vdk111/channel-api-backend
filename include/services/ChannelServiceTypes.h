#ifndef CHANNEL_SERVICE_TYPES_H
#define CHANNEL_SERVICE_TYPES_H

// Include Drogon's HTTP request and response declarations.
#include <drogon/drogon.h>

// Include fixed-width integer types.
#include <cstdint>

// Include the standard function wrapper.
#include <functional>

// Include string support.
#include <string>

// Structure containing validated channel information.
struct ChannelData
{
    // Unique ID of the channel.
    uint32_t channelId;

    // Name of the channel.
    std::string channelName;

    // Type of the channel.
    uint32_t channelType;

    // Current status of the channel.
    uint32_t status;
};

// Callback used to return an HTTP response.
using HttpResponseCallback =
    std::function<void(const drogon::HttpResponsePtr &)>;

#endif // CHANNEL_SERVICE_TYPES_H
