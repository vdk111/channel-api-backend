-- Create the original channel table in the WRITE database.
CREATE TABLE IF NOT EXISTS channel_info
(
    -- Store the unique channel ID.
    channel_id INTEGER PRIMARY KEY,

    -- Store the channel name.
    channel_name VARCHAR(255) NOT NULL,

    -- Store the channel type.
    channel_type INTEGER NOT NULL,

    -- Store the channel status.
    status INTEGER NOT NULL,

    -- Store the date and time when the channel was created.
    created_at TIMESTAMPTZ NOT NULL DEFAULT CURRENT_TIMESTAMP
);

-- Create the Outbox table in the same WRITE database.
CREATE TABLE IF NOT EXISTS outbox_events
(
    -- Generate a unique number for every Outbox event.
    event_id BIGSERIAL PRIMARY KEY,

    -- Store the event type, such as CHANNEL_CREATED.
    event_type VARCHAR(50) NOT NULL,

    -- Store the channel ID associated with this event.
    channel_id INTEGER NOT NULL,

    -- Store the channel name in the event.
    channel_name VARCHAR(255) NOT NULL,

    -- Store the channel type in the event.
    channel_type INTEGER NOT NULL,

    -- Store the channel status in the event.
    status INTEGER NOT NULL,

    -- Record when the event was created.
    created_at TIMESTAMPTZ NOT NULL DEFAULT CURRENT_TIMESTAMP,

    -- NULL means that the event has not yet been processed.
    processed_at TIMESTAMPTZ,

    -- Store the time until which a worker has claimed this event.
    locked_until TIMESTAMPTZ,

    -- Count how many times the worker has attempted this event.
    retry_count INTEGER NOT NULL DEFAULT 0,

    -- Store the most recent processing error, if any.
    last_error TEXT
);

-- Add an index to find pending events efficiently.
CREATE INDEX IF NOT EXISTS idx_outbox_pending
ON outbox_events (event_id)
WHERE processed_at IS NULL;
