#pragma once

#include "sendspin/client.h"
#include "sendspin/metadata_role.h"
#include "sendspin/player_role.h"

#include "alsa_sink.h"

namespace sendspin
{

    struct PlayerHandler : PlayerRoleListener,
                           MetadataRoleListener,
                           SendspinClientListener,
                           SendspinNetworkProvider
    {
        PlayerHandler(AlsaAudioSink& s, PlayerRole& p);

        size_t on_audio_write(uint8_t* data, size_t length, uint32_t timeout_ms) override;
        void on_stream_start() override;
        void on_stream_end() override;
        void on_volume_changed(uint8_t vol) override;
        void on_mute_changed(bool muted) override;
        void on_metadata(const ServerMetadataStateObject& md) override;
        void on_time_sync_updated(float error) override;
        bool is_network_ready() override;

    private:
        AlsaAudioSink& m_sink;
        PlayerRole& m_player;
    };

}