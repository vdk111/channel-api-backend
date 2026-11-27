-- Create the channel table in the READ database.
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

    -- Preserve the creation time from the WRITE database.
    created_at TIMESTAMPTZ NOT NULL DEFAULT CURRENT_TIMESTAMP
);
