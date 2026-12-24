#include "gps_reader.hh"

#include "casic.hh"

#include <array>

GpsReader::GpsReader(hal::WithPowerControl<hal::IUart>& uart,
                     hal::IGpio& power,
                     ApplicationState& state)
    : m_uart_power(uart)
    , m_power(power)
    , m_state(state)
    , m_state_listener(m_state.AttachListener<AS::gps::enabled>(*this))
{
}

std::optional<milliseconds>
GpsReader::OnActivation()
{
    const auto enabled = m_state.Get<AS::gps::enabled>();

    if (enabled && !m_uart)
    {
        PowerOn();
    }
    else if (!enabled && m_uart)
    {
        PowerOff();
    }

    if (m_uart)
    {
        ReadData();
    }

    return std::nullopt;
}

void
GpsReader::PowerOn()
{
    // Power first, since the UART line isn't driven without it
    m_power.SetState(true);
    m_uart = m_uart_power.Lock();
    m_uart_listener = m_uart->AttachRxListener(*this);
    m_had_fix = false;
}

void
GpsReader::PowerOff()
{
    SaveFix();

    m_uart_listener.Reset();
    m_uart.reset();
    m_power.SetState(false);

    m_data_timer = nullptr;
    m_fix_timer = nullptr;
    m_state.Set<AS::gps::status>(GpsStatus::kSilent);
}

void
GpsReader::ReadData()
{
    std::array<uint8_t, 64> buffer;
    auto received = false;

    while (true)
    {
        const auto read = m_uart->Read(buffer, 0ms);
        if (read.empty())
        {
            break;
        }
        received = true;

        const auto data = m_parser.PushData(
            std::string_view(reinterpret_cast<const char*>(read.data()), read.size()));
        if (data)
        {
            Publish(*data);
        }
    }

    if (!received)
    {
        return;
    }

    if (m_state.Get<AS::gps::status>() == GpsStatus::kSilent)
    {
        // Started, or restarted after going silent. Not if there's already a fix
        SendHint();
        m_state.Set<AS::gps::status>(GpsStatus::kNoFix);
    }
    // Restarted on all data, so it expires when the GPS goes silent
    m_data_timer = StartTimer(kDataTimeout, [this]() {
        m_state.Set<AS::gps::status>(GpsStatus::kSilent);

        return std::nullopt;
    });
}

void
GpsReader::Publish(const hal::RawGpsData& data)
{
    // At the same time, so that listeners on one of them also see the others
    auto qw = m_state.CheckoutQueuedWriter<AS::gps::status, AS::gps::utc, AS::position>();

    if (data.utc)
    {
        qw.Set<AS::gps::utc>(*data.utc);
    }

    // The speed and heading are kept, since they're in other sentences than some positions. The
    // heading is also missing when standing still
    auto gps_data = *m_state.Get<AS::position>();
    gps_data.speed = data.speed.value_or(gps_data.speed);
    gps_data.heading = data.heading.value_or(gps_data.heading);

    if (data.position)
    {
        gps_data.position = *data.position;
        m_had_fix = true;
        qw.Set<AS::gps::status>(GpsStatus::kPositionValid);

        m_fix_timer = StartTimer(kFixTimeout, [this]() {
            // Not if it went silent
            if (m_state.Get<AS::gps::status>() == GpsStatus::kPositionValid)
            {
                m_state.Set<AS::gps::status>(GpsStatus::kNoFix);
            }

            return std::nullopt;
        });
    }
    qw.Set<AS::position>(gps_data);
}

void
GpsReader::SendHint()
{
    const auto position = *m_state.Get<AS::gps::last_fix>();

    // Zero until a time has been received
    std::optional<uint32_t> utc;
    if (const auto clock = m_state.Get<AS::clock>(); clock != 0)
    {
        utc = clock + kHintTimeOffset.count();
    }

    if (position || utc)
    {
        m_uart->Write(casic::AidIni(position, kHintPositionAccuracy, utc, kHintTimeAccuracy));
    }
}

void
GpsReader::SaveFix()
{
    if (m_had_fix)
    {
        m_state.Set<AS::gps::last_fix>(m_state.Get<AS::position>()->position);
    }
}
