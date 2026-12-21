#include "accelerometer_qt.hh"

#include <algorithm>
#include <array>
#include <cstdlib>

namespace
{

using Rate = hal::IAccelerometer::Rate;

// In the order of Rate
constexpr auto kRatesHz = std::array {0.781f, 1.563f, 3.125f, 6.25f, 12.5f, 25.0f, 50.0f, 100.0f};
static_assert(kRatesHz.size() == std::to_underlying(Rate::k100Hz) + 1);

bool
IsFaceUp(const hal::IAccelerometer::Sample& sample, const hal::IAccelerometer::FaceUp& face_up)
{
    return sample.z > 0 &&
           sample.x * sample.x + sample.y * sample.y < face_up.max_tilt_mg * face_up.max_tilt_mg;
}

} // namespace

AccelerometerQt::AccelerometerQt()
{
    connect(&m_timer, &QTimer::timeout, this, [this]() { OnSampleTimer(); });
}

void
AccelerometerQt::SetAcceleration(const Sample& acceleration)
{
    m_acceleration = acceleration;
}

ListenerCookie
AccelerometerQt::AttachNotifier(IEventNotifier& notifier)
{
    m_notifier = &notifier;

    return ListenerCookie([this]() { m_notifier = nullptr; });
}

void
AccelerometerQt::RequestSamples()
{
    {
        std::scoped_lock lock(m_mutex);
        m_samples_requested = true;
    }

    Notify();
}

hal::IAccelerometer::Events
AccelerometerQt::Process()
{
    std::scoped_lock lock(m_mutex);
    Events events;

    // The FIFO is only read on the watermark, or when requested, as on the KX022
    m_samples.clear();
    if (m_samples_requested || m_fifo.size() >= m_watermark)
    {
        m_samples.swap(m_fifo);
        m_samples_requested = false;
    }

    events.samples = m_samples;
    events.motion = std::exchange(m_motion, false);
    events.turned_face_up = std::exchange(m_turned_face_up, false);

    return events;
}

void
AccelerometerQt::Configure(const Configuration& configuration)
{
    // From the handler thread, but the timer belongs to the GUI thread
    QMetaObject::invokeMethod(
        this,
        [this, configuration]() { ApplyConfiguration(configuration); },
        Qt::QueuedConnection);
}

void
AccelerometerQt::ApplyConfiguration(const Configuration& configuration)
{
    m_configuration = configuration;
    m_last_sample = std::nullopt;
    m_is_face_up = false;
    {
        std::scoped_lock lock(m_mutex);

        m_fifo.clear();
        m_watermark = std::clamp<uint8_t>(configuration.watermark, 1, kFifoSamples);
        m_motion = false;
        m_turned_face_up = false;
        m_samples_requested = false;
    }

    if (configuration.mode == Mode::kOff)
    {
        m_timer.stop();
        return;
    }

    const auto rate_hz = kRatesHz[std::to_underlying(configuration.rate)];
    m_timer.start(static_cast<int>(1000.0f / rate_hz));
}

void
AccelerometerQt::OnSampleTimer()
{
    const auto sample = m_acceleration;
    const auto threshold = m_configuration.motion_threshold_mg;
    auto notify = false;

    {
        std::scoped_lock lock(m_mutex);

        if (threshold > 0 && m_last_sample)
        {
            const auto& last = *m_last_sample;

            if (std::abs(sample.x - last.x) > threshold ||
                std::abs(sample.y - last.y) > threshold || std::abs(sample.z - last.z) > threshold)
            {
                m_motion = true;
                notify = true;
            }
        }

        if (m_configuration.face_up)
        {
            const auto was_face_up =
                std::exchange(m_is_face_up, IsFaceUp(sample, *m_configuration.face_up));

            if (m_is_face_up && !was_face_up)
            {
                m_turned_face_up = true;
                // As the KX022 driver, which reads the FIFO when woken
                m_samples_requested = true;
                notify = true;
            }
        }

        if (m_configuration.mode == Mode::kStreaming)
        {
            // Stream mode: the oldest are dropped when full
            if (m_fifo.size() == kFifoSamples)
            {
                m_fifo.erase(m_fifo.begin());
            }
            m_fifo.push_back(sample);
            notify = notify || m_fifo.size() >= m_watermark;
        }
    }
    m_last_sample = sample;

    if (notify)
    {
        Notify();
    }
}

void
AccelerometerQt::Notify()
{
    if (auto notifier = m_notifier.load())
    {
        notifier->Notify();
    }
}
