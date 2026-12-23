#include "motor_sound.hh"

#include <QAudioFormat>
#include <QAudioSink>
#include <QIODevice>
#include <QMediaDevices>
#include <QTimer>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <numbers>

namespace
{

// A low hum. With overtones, since small speakers can't play the fundamental
constexpr auto kFrequency = 110.0f;
// At 100% duty cycle, of full scale
constexpr auto kMaxAmplitude = 0.2f;
// The latency when the motor turns on/off
constexpr auto kBufferMs = 30;
// Amplitude changes are spread over this time, to avoid clicks
constexpr auto kRampMs = 5.0f;
// The audio output is released when the motor has been off for this long
constexpr auto kIdleStopMs = 2000;

constexpr auto kTwoPi = 2.0f * std::numbers::pi_v<float>;

// Generates the hum at the current amplitude, i.e., silence while the motor is off
class ToneDevice final : public QIODevice
{
public:
    explicit ToneDevice(const QAudioFormat& format)
        : m_format(format)
    {
        open(QIODevice::ReadOnly);
    }

    // Context: the GUI thread
    void SetAmplitude(float amplitude)
    {
        m_target_amplitude = amplitude;
    }

    bool isSequential() const final
    {
        return true;
    }

    qint64 bytesAvailable() const final
    {
        return std::numeric_limits<int32_t>::max();
    }

private:
    // Context: the audio thread
    qint64 readData(char* data, qint64 max_size) final
    {
        const auto bytes_per_frame = m_format.bytesPerFrame();
        const auto bytes_per_sample = m_format.bytesPerSample();
        const auto channels = m_format.channelCount();
        const auto rate = static_cast<float>(m_format.sampleRate());
        const auto frames = max_size / bytes_per_frame;

        const auto phase_step = kTwoPi * kFrequency / rate;
        const auto max_amplitude_step = 1000.0f / (kRampMs * rate);
        const auto target = m_target_amplitude.load();

        for (auto frame = 0; frame < frames; frame++)
        {
            m_amplitude += std::clamp(target - m_amplitude, -max_amplitude_step, max_amplitude_step);

            // The first odd harmonics, a soft square wave
            const auto value =
                m_amplitude * (std::sin(m_phase) + std::sin(3 * m_phase) / 3.0f +
                               std::sin(5 * m_phase) / 5.0f);
            m_phase = std::fmod(m_phase + phase_step, kTwoPi);

            for (auto channel = 0; channel < channels; channel++)
            {
                WriteSample(data + frame * bytes_per_frame + channel * bytes_per_sample, value);
            }
        }

        return frames * bytes_per_frame;
    }

    qint64 writeData(const char*, qint64) final
    {
        return -1;
    }

    void WriteSample(char* out, float value) const
    {
        value = std::clamp(value, -1.0f, 1.0f);

        switch (m_format.sampleFormat())
        {
        case QAudioFormat::UInt8:
            *reinterpret_cast<uint8_t*>(out) = static_cast<uint8_t>(128 + value * 127);
            break;
        case QAudioFormat::Int16:
            *reinterpret_cast<int16_t*>(out) = static_cast<int16_t>(value * 32767);
            break;
        case QAudioFormat::Int32:
            *reinterpret_cast<int32_t*>(out) =
                static_cast<int32_t>(value * static_cast<float>(std::numeric_limits<int32_t>::max()));
            break;
        case QAudioFormat::Float:
            *reinterpret_cast<float*>(out) = value;
            break;
        default:
            break;
        }
    }

    const QAudioFormat m_format;
    std::atomic<float> m_target_amplitude {0};

    // Only used by the audio thread
    float m_amplitude {0};
    float m_phase {0};
};

} // namespace

class MotorSound::Impl
{
public:
    Impl()
    {
        const auto device = QMediaDevices::defaultAudioOutput();
        if (device.isNull())
        {
            return;
        }

        const auto format = device.preferredFormat();

        m_tone = std::make_unique<ToneDevice>(format);
        m_sink = std::make_unique<QAudioSink>(device, format);
        m_sink->setBufferSize(format.bytesForDuration(kBufferMs * 1000));

        m_idle_timer.setSingleShot(true);
        m_idle_timer.setInterval(kIdleStopMs);
        QObject::connect(&m_idle_timer, &QTimer::timeout, [this]() { m_sink->stop(); });
    }

    void SetLevel(uint8_t percent)
    {
        if (!m_sink)
        {
            return;
        }

        m_tone->SetAmplitude(kMaxAmplitude * std::min(percent, uint8_t {100}) / 100.0f);

        if (percent == 0)
        {
            m_idle_timer.start();
            return;
        }

        m_idle_timer.stop();
        if (m_sink->state() == QtAudio::State::StoppedState)
        {
            m_sink->start(m_tone.get());
        }
    }

private:
    // Before the sink, which reads from it
    std::unique_ptr<ToneDevice> m_tone;
    std::unique_ptr<QAudioSink> m_sink;
    QTimer m_idle_timer;
};

MotorSound::MotorSound()
    : m_impl(std::make_unique<Impl>())
{
}

MotorSound::~MotorSound() = default;

void
MotorSound::SetLevel(uint8_t percent)
{
    m_impl->SetLevel(percent);
}
