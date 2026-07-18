#include "sendspin/client.h"
#include "mdns_cpp/logger.hpp"
#include "mdns_cpp/mdns.hpp"
#include "CLI/CLI.hpp"

#include "player_handler.h"
#include "alsa_sink.h"
#include "log.h"

#include <chrono>
#include <csignal>
#include <string>

using namespace sendspin;
using namespace std::literals;

static constexpr uint16_t DEFAULT_SENDSPIN_PORT = 8928U;
static const char* SENDSPIN_PATH = "/sendspin";

static std::atomic<bool> running{true};

static void signal_handler(int /*sig*/) 
{
    running.store(false);
}

int main(int argc, char* argv[])
{
    // Set up signal handler for clean shutdown
    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    // Parse command line options
    LogLevel log_level = LogLevel::INFO;
    std::string friendly_name = "Sendspin Player Lite";
    uint16_t server_port = DEFAULT_SENDSPIN_PORT;
    std::string output_device = "default";
    std::string mixer_control = "";

    CLI::App app{"Lightweight Sendspin Player"};

    app.add_option("-n,--name", friendly_name, "Player friendly name")
        ->default_val(friendly_name);

    app.add_option("-p,--port", server_port, "Port to open for receiving connections from MA")
        ->default_val(DEFAULT_SENDSPIN_PORT);

    app.add_option("-d,--device", output_device, "ALSA output device name")
        ->default_val(output_device);

    app.add_option("-m,--mixer", mixer_control, "ALSA mixer element name for volume control")
        ->default_val(mixer_control);

    CLI11_PARSE(app, argc, argv);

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
    AlsaAudioSink audio_sink(output_device, mixer_control);

    if (!audio_sink.open())
    {
        log_error("Fatal: can't open ALSA device");
        return 1;
    }

    // Setup player handler
    PlayerHandler player_handler(audio_sink, player);

    player.set_listener(&player_handler);
    metadata.set_listener(&player_handler);
    client.set_listener(&player_handler);
    client.set_network_provider(&player_handler);

    // Start the server
    log_print("Starting Sendspin basic client on port {}...", server_port);

    if (!client.start_server()) 
    {
        log_error("Failed to start server");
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

    log_print("Shutting down...");

    mdns.stopService();
    client.disconnect(SendspinGoodbyeReason::SHUTDOWN);

    return 0;
}
