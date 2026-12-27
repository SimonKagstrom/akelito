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
    if (m_uart)
    {
        ReadData();
    }
    RunStateMachine();

    return std::nullopt;
}


// State machine implementation
void
GpsReader::Enter(Off&)
{
    SaveFix();

    m_uart_listener.Reset();
    m_uart.reset();
    m_power.SetState(false);

    m_data_timer = nullptr;
    m_fix_timer = nullptr;
    m_state.Set<AS::gps::status>(GpsStatus::kSilent);
}

GpsReader::Off::Next
GpsReader::Evaluate(Off&)
{
    if (IsEnabled())
    {
        return State::kSilent;
    }

    return kStay;
}

void
GpsReader::Exit(Off&)
{
    // Power first, since the UART line isn't driven without it
    m_power.SetState(true);
    m_uart = m_uart_power.Lock();
    m_uart_listener = m_uart->AttachRxListener(*this);
    m_had_fix = false;
}


void
GpsReader::Enter(Silent&)
{
    m_state.Set<AS::gps::status>(GpsStatus::kSilent);
}

GpsReader::Silent::Next
GpsReader::Evaluate(Silent&)
{
    if (!IsEnabled())
    {
        return State::kOff;
    }

    // First, since no hint is needed then
    if (HasPosition())
    {
        return State::kFix;
    }

    if (HasData())
    {
        return State::kSendingHint;
    }

    return kStay;
}


void
GpsReader::Enter(SendingHint&)
{
    SendHint();
}

GpsReader::SendingHint::Next
GpsReader::Evaluate(SendingHint&)
{
    return State::kNoFix;
}


void
GpsReader::Enter(NoFix&)
{
    m_state.Set<AS::gps::status>(GpsStatus::kNoFix);
}

GpsReader::NoFix::Next
GpsReader::Evaluate(NoFix&)
{
    if (!IsEnabled())
    {
        return State::kLingering;
    }

    if (!HasData())
    {
        return State::kSilent;
    }

    if (HasPosition())
    {
        return State::kFix;
    }

    return kStay;
}


void
GpsReader::Enter(Fix&)
{
    m_state.Set<AS::gps::status>(GpsStatus::kPositionValid);
}

GpsReader::Fix::Next
GpsReader::Evaluate(Fix&)
{
    if (!IsEnabled())
    {
        return State::kLingering;
    }

    if (!HasData())
    {
        return State::kSilent;
    }

    if (!HasPosition())
    {
        return State::kNoFix;
    }

    return kStay;
}


void
GpsReader::Enter(Lingering& lingering)
{
    lingering.timeout = StartTimer(kLingerTime);
    m_state.Set<AS::gps::status>(GpsStatus::kSilent);
}

GpsReader::Lingering::Next
GpsReader::Evaluate(Lingering& lingering)
{
    if (IsEnabled())
    {
        return State::kNoFix;
    }

    if (lingering.timeout->IsExpired())
    {
        return State::kOff;
    }

    return kStay;
}


bool
GpsReader::IsEnabled() const
{
    return m_state.Get<AS::gps::enabled>();
}

bool
GpsReader::HasData() const
{
    return m_data_timer && !m_data_timer->IsExpired();
}

bool
GpsReader::HasPosition() const
{
    return m_fix_timer && !m_fix_timer->IsExpired();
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

    if (received)
    {
        m_data_timer = StartTimer(kDataTimeout);
    }
}

void
GpsReader::Publish(const hal::RawGpsData& data)
{
    // At the same time, so that listeners on one of them also see the other. The status is set by
    // the state machine after this, so there's a position when it's valid
    auto qw = m_state.CheckoutQueuedWriter<AS::gps::utc, AS::gps::position>();

    if (data.utc)
    {
        qw.Set<AS::gps::utc>(*data.utc);
    }

    // The others are kept, since they're in different sentences. The heading is also missing when
    // standing still
    auto gps_data = *m_state.Get<AS::gps::position>();
    gps_data.speed = data.speed.value_or(gps_data.speed);
    gps_data.heading = data.heading.value_or(gps_data.heading);
    gps_data.altitude = data.altitude ? data.altitude : gps_data.altitude;
    gps_data.hdop = data.hdop ? data.hdop : gps_data.hdop;

    if (data.position)
    {
        gps_data.position = *data.position;
        m_had_fix = true;
        m_fix_timer = StartTimer(kFixTimeout);
    }
    qw.Set<AS::gps::position>(gps_data);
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
        m_state.Set<AS::gps::last_fix>(m_state.Get<AS::gps::position>()->position);
    }
}
