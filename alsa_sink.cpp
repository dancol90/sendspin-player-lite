#include "alsa_sink.h"
#include "log.h"

namespace sendspin
{
    AlsaAudioSink::AlsaAudioSink(std::string device_name, std::string control_name):
        m_device_name(device_name),
        m_control_name(control_name),
        m_pcm(nullptr),
        m_mixer(nullptr),
        m_elem(nullptr),
        m_has_db(false),
        m_vol_min(0), m_vol_max(0),
        m_vol_db_min(0), m_vol_db_max(0),
        m_frame_duration_us(0),
        m_bytes_per_frame(0)
    {
    }

    AlsaAudioSink::~AlsaAudioSink()
    {
        stop();
    }

    bool AlsaAudioSink::open()
    {
        // Open the PCM device in playback mode
        // -------------------------------------

        int err = snd_pcm_open(&m_pcm, m_device_name.c_str(), SND_PCM_STREAM_PLAYBACK, 0);
        if (err < 0)
        {
            log_error("Can't open {}, error: {}", m_device_name, snd_strerror(err));
            return false;
        }

        log_print("Successfully opened ALSA device {}", m_device_name);

        // Init mixer
        // -------------------------------------

        if (configure_mixer(m_control_name))
            log_print("Successfully opened ALSA mixer control {}", m_control_name);
        else
            log_error("Can't init device mixer. Disabling volume control.");

        return true;
    }

    bool AlsaAudioSink::configure(uint32_t sample_rate, uint8_t channels, uint8_t bits_per_sample)
    {
        if (m_pcm && m_sample_rate == sample_rate && m_channels == channels && m_bit_depth == bits_per_sample)
        {
            log_print("Stream parameters unchanged, no need to reconfigure");
            snd_pcm_prepare(m_pcm);
            return true;
        }

        log_print("Configuring ALSA device {} rate={}, channels={}, bit_depth={}",
            m_device_name, sample_rate, channels, bits_per_sample);

        int err = 0;

        m_bytes_per_frame = channels * (bits_per_sample / 8);
        m_frame_duration_us = 1e6 / sample_rate;

        snd_pcm_format_t sample_format;
        switch (bits_per_sample) {
            case 16:
                sample_format = SND_PCM_FORMAT_S16_LE;
                break;
            case 24:
                sample_format = SND_PCM_FORMAT_S24_LE;
                break;
            case 32:
                sample_format = SND_PCM_FORMAT_S32_LE;
                break;
            default:
                log_error("PortAudio: unsupported bit depth {}", bits_per_sample);
                return false;
        }

        err = snd_pcm_set_params(
            m_pcm,
            sample_format,
            SND_PCM_ACCESS_RW_INTERLEAVED,
            channels,
            sample_rate,
            0,             // allow resampling
            80000); // 80ms latency

        if (err < 0)
        {
            log_error("Can't set stream parameters: {}", snd_strerror(err));
            return false;
        }

        log_print("Configured audio device");

        m_sample_rate = sample_rate;
        m_channels = channels;
        m_bit_depth = bits_per_sample;

        return true;
    }

    size_t AlsaAudioSink::write(uint8_t *data, size_t length, uint32_t timeout_ms, size_t &frames_written, int64_t &finish_timestamp) const
    {
        if (!m_pcm)
            return 0;

        // Prepare for timings
        // -----------------------------------------------

        int64_t now_us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();

        // Delay for the first sample to be heard
        snd_pcm_sframes_t pcm_delay_frames;
        snd_pcm_delay(m_pcm, &pcm_delay_frames);

        // Write frames
        // -----------------------------------------------

        size_t frames_to_write = length / m_bytes_per_frame;
        frames_written = 0;

        while (frames_written < frames_to_write)
        {
            snd_pcm_sframes_t written = snd_pcm_writei(m_pcm, data, frames_to_write - frames_written);

            if (written == -EPIPE)
            {
                snd_pcm_prepare(m_pcm);
                continue;
            }

            if (written < 0)
            {
                written = snd_pcm_recover(m_pcm, written, 1);
                if (written < 0)
                    return 0;
                continue;
            }

            data += written * m_bytes_per_frame;
            frames_written += written;
        }

        // Report back timings
        // -----------------------------------------------
        auto frame_duration =
                pcm_delay_frames + // ALSA to DAC to speaker delay (in frames);
                frames_written;    // Frames that have to be played

        int64_t frame_duration_us = static_cast<int64_t>(std::round(frame_duration * m_frame_duration_us));
        finish_timestamp = // The moment in time when the written frames will end to be heard
                now_us +           // Current absolute time
                frame_duration_us; // Playtime (+ soundcard delay) of the audio just written

        //error("Frames written: {}, finish timestamp: {}, start time: {}, frame duration: {}",
        //     frames_written, finish_timestamp, now_us, frame_duration_us);

        return frames_written * m_bytes_per_frame;
    }

    void AlsaAudioSink::stop()
    {
        if (m_mixer)
        {
            snd_mixer_close(m_mixer);
            m_mixer = nullptr;
        }

        if (m_pcm)
        {
            snd_pcm_drain(m_pcm);
            snd_pcm_close(m_pcm);
            m_pcm = nullptr;
        }
    }

    void AlsaAudioSink::set_volume(uint8_t volume) const
    {
        if (!m_elem)
            return;

        int err = 0;

        if (m_has_db)
        {
            // Use the same scale as alsamixer
            double min_norm = pow(10.0, (m_vol_db_min - m_vol_db_max) / 6000.0);
            double vol = (volume / 100.0) * (1.0 - min_norm) + min_norm;
            double dbValue = static_cast<long>(6000.0 * log10(vol)) + m_vol_db_max;

            err = snd_mixer_selem_set_playback_dB_all(m_elem, dbValue, 0);
        }
        else
        {
            long rawValue = m_vol_min + static_cast<long>((m_vol_max - m_vol_min) * (volume / 100.0));
            err = snd_mixer_selem_set_playback_volume_all(m_elem, rawValue);
        }

        if (err < 0)
            log_error("Failed setting volume: {} [volume: {}] [use dB: {}]", snd_strerror(err), volume, m_has_db);
    }

    void AlsaAudioSink::set_muted(bool muted) const
    {
        if (!m_elem)
            return;

        if (snd_mixer_selem_has_playback_switch(m_elem))
            snd_mixer_selem_set_playback_switch_all(m_elem, muted ? 0 : 1);
        else
            log_error("Device does not support mute control");
    }

    bool AlsaAudioSink::configure_mixer(const std::string &control_name)
    {
        int err = 0;
        auto card_name = get_card_name();

        if (card_name.empty())
        {
            log_error("Can't retrieve associated hardware card, trying with {}", m_device_name);
            card_name = m_device_name;
        }

        err = snd_mixer_open(&m_mixer, 0);
        if (err < 0)
        {
            log_error("Failed snd_mixer_open: {}", snd_strerror(err));
            return false;
        }

        err = snd_mixer_attach(m_mixer, card_name.c_str());
        if (err < 0)
        {
            log_error("Failed snd_mixer_attach: {}", snd_strerror(err));
            return false;
        }

        err = snd_mixer_selem_register(m_mixer, nullptr, nullptr);
        if (err < 0)
        {
            log_error("Failed snd_mixer_selem_register: {}", snd_strerror(err));
            return false;
        }

        err = snd_mixer_load(m_mixer);
        if (err < 0)
        {
            log_error("Failed snd_mixer_load: {}", snd_strerror(err));
            return false;
        }

        snd_mixer_selem_id_t* sid;
        snd_mixer_selem_id_alloca(&sid);
        snd_mixer_selem_id_set_index(sid, 0);
        snd_mixer_selem_id_set_name(sid, control_name.c_str());

        m_elem = snd_mixer_find_selem(m_mixer, sid);
        if (!m_elem)
        {
            log_error("Can't find mixer element {}", control_name);
            return false;
        }

        // Cache both raw and dB ranges up front.
        snd_mixer_selem_get_playback_volume_range(m_elem, &m_vol_min, &m_vol_max);
        m_has_db = snd_mixer_selem_get_playback_dB_range(m_elem, &m_vol_db_min, &m_vol_db_max) == 0;

        if (m_has_db && m_vol_db_min == SND_CTL_TLV_DB_GAIN_MUTE)
        {
            // If the min dB value is reported as 'mute', get the first actual usable value for minimum
            snd_mixer_selem_ask_playback_vol_dB(m_elem, m_vol_min + 1, &m_vol_db_min);
            snd_mixer_selem_ask_playback_vol_dB(m_elem, m_vol_max, &m_vol_db_max);
        }

        log_print("Configured mixer: [use dB: {}] [range: {}-{}] [range dB: {}-{}]", m_has_db, m_vol_min, m_vol_max, m_vol_db_min, m_vol_db_max);
        return true;
    }

    std::string AlsaAudioSink::get_card_name() const
    {
        snd_pcm_info_t* info;
        snd_pcm_info_alloca(&info);

        int err = snd_pcm_info(m_pcm, info);
        if (err < 0)
        {
            log_error("snd_pcm_info failed: {}", std::string(snd_strerror(err)));
            return {};
        }

        int card_index = snd_pcm_info_get_card(info);
        if (card_index < 0)
        {
            log_error("PCM device is not associated with a hardware card (likely a pure software/virtual device)");
            return {};
        }

        return std::format("hw:{}", card_index);
    }
}
