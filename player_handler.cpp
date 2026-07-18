#include "player_handler.h"
#include "log.h"

namespace sendspin
{
    PlayerHandler::PlayerHandler(AlsaAudioSink &s, PlayerRole &p): m_sink(s), m_player(p) {}

    size_t PlayerHandler::on_audio_write(uint8_t *data, size_t length, uint32_t timeout_ms)
    {
        size_t frames;
        int64_t timestamp;

        auto bytes_written = m_sink.write(data, length, timeout_ms, frames, timestamp);
        m_player.notify_audio_played(frames, timestamp);
        return bytes_written;
    }

    void PlayerHandler::on_stream_start()
    {
        log_print(">>> Stream started");

        auto& params = m_player.get_current_stream_params();
        if (params.is_complete())
            m_sink.configure("hw:0,0", "Digital", *params.sample_rate, *params.channels, *params.bit_depth);
        else
            log_error(">>> Stream params not yet available");
    }

    void PlayerHandler::on_stream_end()
    {
        log_print(">>> Stream ended");
    }

    void PlayerHandler::on_volume_changed(uint8_t vol)
    {
        log_print(">>> Volume changed: {}", vol);
        m_sink.set_volume(vol);
    }

    void PlayerHandler::on_mute_changed(bool muted)
    {
        log_print(">>> Mute changed: {}", muted);
        m_sink.set_muted(muted);
    }

    void PlayerHandler::on_metadata(const ServerMetadataStateObject &md)
    {
        if (md.title.has_value())
            log_print(">>> Metadata: {} - {}", md.artist.value_or("Unknown"), *md.title);
    }

    void PlayerHandler::on_time_sync_updated(float error)
    {
        if (SendspinClient::get_log_level() >= LogLevel::DEBUG)
            log_error(">>> Time sync error: {} us", error);
    }

    bool PlayerHandler::is_network_ready() { return true; }
}
