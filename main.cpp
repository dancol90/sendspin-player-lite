#include "sendspin/client.h"
#include "sendspin/controller_role.h"
#include "sendspin/metadata_role.h"
#include "sendspin/player_role.h"

#include <getopt.h>
#include "mdns_cpp/logger.hpp"
#include "mdns_cpp/mdns.hpp"

#include "alsa_sink.h"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

using namespace sendspin;
using namespace std::literals;

static constexpr uint16_t DEFAULT_SENDSPIN_PORT = 8928U;
static const char* SENDSPIN_PATH = "/sendspin";

static std::atomic<bool> running{true};

static void signal_handler(int /*sig*/) 
{
    running.store(false);
}


struct PlayerHandler : PlayerRoleListener, 
                       MetadataRoleListener,
                       SendspinClientListener,
                       SendspinNetworkProvider
{
    AlsaAudioSink& sink;
    PlayerRole& player;

    PlayerHandler(AlsaAudioSink& s, PlayerRole& p) : sink(s), player(p) {}

    size_t on_audio_write(uint8_t* data, size_t length, uint32_t timeout_ms) override
    {
        size_t frames;
        int64_t timestamp;

        auto bytes_written = sink.write(data, length, timeout_ms, frames, timestamp);
        player.notify_audio_played(frames, timestamp);
        return bytes_written;
    }

    void on_stream_start() override 
    {
        std::cerr << ">>> Stream started" << std::endl;

        auto& params = player.get_current_stream_params();
        if (params.is_complete()) 
            sink.configure("default", "default", *params.sample_rate, *params.channels, *params.bit_depth);
        else
            fprintf(stderr, ">>> Stream params not yet available\n");
    }

    void on_stream_end() override 
    {
        fprintf(stderr, ">>> Stream ended\n");
    }

    void on_volume_changed(uint8_t vol) override 
    { 
        sink.set_volume(vol); 
    }
    
    void on_mute_changed(bool muted) override
    {
        sink.set_muted(muted); 
    }

    void on_metadata(const ServerMetadataStateObject& md) override 
    {
        if (md.title.has_value())
            fprintf(stderr, ">>> Metadata: %s - %s\n", md.artist.value_or("Unknown").c_str(), md.title->c_str());
    }

    void on_time_sync_updated(float error) override 
    {
        if (SendspinClient::get_log_level() >= LogLevel::DEBUG)
            fprintf(stderr, ">>> Time sync error: %.1f us\n", error);
    }

    bool is_network_ready() override { return true; }
};

int main(int argc, char* argv[]) {
    // Set up signal handler for clean shutdown
    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    // Parse command line options
    LogLevel log_level = LogLevel::INFO;
    std::string connect_url;
    std::string friendly_name;
    uint16_t server_port = DEFAULT_SENDSPIN_PORT;

    friendly_name = (argc > 1) ? argv[1] : "Sendsping Player Lite";

    // Configure logging
    SendspinClient::set_log_level(log_level);

    // Configure the client
    SendspinClientConfig config;
    config.client_id = "sendspin-player-lite";
    config.name = friendly_name;
    config.product_name = "sendspin-player-lite";
    config.manufacturer = "sendspin-cpp";
    config.software_version = "0.1.0";
    //config.server_port = server_port;

    SendspinClient client(std::move(config));

    // Add roles
    PlayerRoleConfig player_config;
    player_config.audio_formats = {
        {SendspinCodecFormat::FLAC, 2, 44100, 16},
        {SendspinCodecFormat::FLAC, 2, 48000, 16},
        {SendspinCodecFormat::OPUS, 2, 48000, 16},
        {SendspinCodecFormat::PCM, 2, 44100, 16},
        {SendspinCodecFormat::PCM, 2, 48000, 16},
    };

    auto& player = client.add_player(std::move(player_config));
    player.set_static_delay_adjustable(true);
    auto& metadata = client.add_metadata();

    // Create audio output
    AlsaAudioSink audio_sink;

    // Setup player handler
    PlayerHandler player_handler(audio_sink, player);

    player.set_listener(&player_handler);
    metadata.set_listener(&player_handler);
    client.set_listener(&player_handler);
    client.set_network_provider(&player_handler);

    // Start the server
    fprintf(stderr, "Starting Sendspin basic client on port %u...\n", server_port);

    if (!client.start_server()) 
    {
        fprintf(stderr, "Failed to start server\n");
        return 1;
    }

    // Announce service over mDNS
    mdns_cpp::Logger::setLoggerSink([](const std::string& log_msg) {});
    mdns_cpp::mDNS mdns;
    mdns.setServicePort(server_port);
    mdns.setServiceName(std::format("{}._sendspin._tcp.local", friendly_name));
    mdns.setServiceTxtRecord({
        { "path", SENDSPIN_PATH },
        { "name", friendly_name }
    });
    mdns.startService();

    // Main loop
    auto last_volume_update = std::chrono::steady_clock::now();
    while (running.load()) 
    {
        client.loop();

        // Sync audio sink volume periodically (catches all volume change sources)
        auto now = std::chrono::steady_clock::now();
        if (now - last_volume_update > 5s)
        {
            audio_sink.set_volume(player.get_volume());
            audio_sink.set_muted(player.get_muted());
            last_volume_update = now;
        }

        std::this_thread::sleep_for(10ms);
    }

    fprintf(stderr, "\nShutting down...\n");
    mdns.stopService();
    client.disconnect(SendspinGoodbyeReason::SHUTDOWN);

    return 0;
}
