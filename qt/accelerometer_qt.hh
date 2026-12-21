#pragma once

#include "hal/i_accelerometer.hh"

#include <QObject>
#include <QTimer>
#include <atomic>
#include <mutex>
#include <vector>

/**
 * @brief An accelerometer where the acceleration is set, e.g., from sliders
 *
 * Samples at the configured rate into a FIFO, reported at the watermark, as the KX022.
 * Motion is a change above the threshold between two samples, and face-up detection compares single
 * samples, both without the duration.
 *
 * Lives in the GUI thread, where the sampling timer runs. The IAccelerometer interface is used
 * from the handler thread.
 */
class AccelerometerQt final : public QObject, public hal::IAccelerometer
{
public:
    /// As the KX022
    static constexpr size_t kFifoSamples = 84;

    AccelerometerQt();

    /// The current acceleration, in milli-g. From the GUI thread
    void SetAcceleration(const Sample& acceleration);

    ListenerCookie AttachNotifier(IEventNotifier& notifier) final;
    void RequestSamples() final;
    Events Process() final;

private:
    void Configure(const Configuration& configuration) final;

    // In the GUI thread
    void ApplyConfiguration(const Configuration& configuration);
    void OnSampleTimer();

    void Notify();

    QTimer m_timer;
    std::atomic<IEventNotifier*> m_notifier {nullptr};

    // GUI thread only
    Configuration m_configuration;
    Sample m_acceleration {0, 0, 1000};
    std::optional<Sample> m_last_sample;
    bool m_is_face_up {false};

    std::mutex m_mutex;
    // Protected by m_mutex
    std::vector<Sample> m_fifo;
    uint8_t m_watermark {1};
    bool m_motion {false};
    bool m_turned_face_up {false};
    bool m_samples_requested {false};

    // Handler thread only. Returned by Process(), valid until the next call
    std::vector<Sample> m_samples;
};
