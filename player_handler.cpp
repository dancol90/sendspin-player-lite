#include "player_handler.h"

namespace sendspin {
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
        std::cerr << ">>> Stream started" << std::endl;

        auto& params = m_player.get_current_stream_params();
        if (params.is_complete())
            m_sink.configure("default", "default", *params.sample_rate, *params.channels, *params.bit_depth);
        else
            fprintf(stderr, ">>> Stream params not yet available\n");
    }

    void PlayerHandler::on_stream_end()
    {
        fprintf(stderr, ">>> Stream ended\n");
    }

    void PlayerHandler::on_volume_changed(uint8_t vol)
    {
        m_sink.set_volume(vol);
    }

    void PlayerHandler::on_mute_changed(bool muted)
    {
        m_sink.set_muted(muted);
    }

    void PlayerHandler::on_metadata(const ServerMetadataStateObject &md)
    {
        if (md.title.has_value())
            fprintf(stderr, ">>> Metadata: %s - %s\n", md.artist.value_or("Unknown").c_str(), md.title->c_str());
    }

    void PlayerHandler::on_time_sync_updated(float error)
    {
        if (SendspinClient::get_log_level() >= LogLevel::DEBUG)
            fprintf(stderr, ">>> Time sync error: %.1f us\n", error);
    }

    bool PlayerHandler::is_network_ready() { return true; }
}
