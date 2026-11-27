#ifndef CHANNEL_COMMAND_SERVICE_H
#define CHANNEL_COMMAND_SERVICE_H

// Include the shared channel data structure.
#include "services/ChannelServiceTypes.h"

// Insert channel data and its Outbox event into the Write database.
void insertChannelInfoAsync(
    // Validated channel information received from the controller.
    ChannelData data,

    // Callback used to send the HTTP response.
    HttpResponseCallback callback
);

#endif // CHANNEL_COMMAND_SERVICE_H
