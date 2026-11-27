#ifndef CHANNEL_QUERY_SERVICE_H
#define CHANNEL_QUERY_SERVICE_H

// Include the shared channel data and callback declarations.
#include "services/ChannelServiceTypes.h"

// Retrieve channel information using Redis and Read PostgreSQL.
void getChannelByIdAsync(
    // ID of the channel requested by the client.
    uint32_t channelId,

    // Callback used to send the HTTP response.
    HttpResponseCallback callback
);

#endif // CHANNEL_QUERY_SERVICE_H
