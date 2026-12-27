#include "application_validator.hh"

ApplicationValidator::ApplicationValidator(PostOffice<MSG::AllMessages>& post_office)
    : m_post_office(post_office)
{
}

void
ApplicationValidator::OnStartup()
{
    m_timer = StartTimer(kValidAfter, [this]() {
        m_post_office.Send<MSG::application_is_valid>();
        // Nothing more to do, so remove this
        Stop();

        return std::nullopt;
    });
}

std::optional<milliseconds>
ApplicationValidator::OnActivation()
{
    return std::nullopt;
}
