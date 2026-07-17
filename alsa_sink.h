#pragma once

#include <alsa/asoundlib.h>

#include <chrono>
#include <optional>
#include <vector>
#include <string>
#include <cmath>
#include <iostream>

namespace sendspin
{

class AlsaAudioSink
{
public:
    AlsaAudioSink();

    ~AlsaAudioSink();

    /// @brief Configure audio format and (re)open the PortAudio stream.
    bool configure(std::string device_name, std::string control_name, uint32_t sample_rate, uint8_t channels, uint8_t bits_per_sample);

    /// @brief Writes decoded PCM audio data into the ring buffer.
    size_t write(uint8_t* data, size_t length, uint32_t timeout_ms, size_t& frames_written, int64_t& finish_timestamp);

    /// @brief Stop playback and clear the ring buffer.
    void stop();

    /// @brief Set the playback volume (0-100, where 100 = full scale).
    void set_volume(uint8_t volume);

    /// @brief Set the mute state. When muted, output is silenced regardless of volume.
    void set_muted(bool muted);

private:

    template<typename... Args>
    void
    error(std::format_string<Args...> fmt, Args&&... args) const
    {
        std::cerr << std::format(fmt, std::forward<Args>(args)...) << std::endl;
    }

    bool configure_mixer(const std::string & control_name);

    std::string get_card_name() const;

    snd_pcm_t* m_pcm;

    snd_mixer_t* m_mixer;
    snd_mixer_elem_t* m_elem;

    bool m_has_db;
    long m_vol_min, m_vol_max;
    long m_vol_db_min, m_vol_db_max;

    std::vector<char> m_buffer;

    double m_frame_duration_us; // 1 / sample_rate
    size_t m_bytes_per_frame;
};

} // namespace player