#include "storage.hh"

#include <type_traits>
#include <utility>

namespace
{

/// The stored value, or nullopt if there is none, or it's invalid
template <typename T>
std::optional<T>
Read(hal::INvm& nvm, uint32_t key)
{
    if constexpr (std::is_same_v<T, bool>)
    {
        // Not read as a bool, since that can't be checked
        if (auto raw = nvm.Get<uint32_t>(key); raw && *raw <= 1)
        {
            return *raw == 1;
        }

        return std::nullopt;
    }
    else if constexpr (std::is_enum_v<T>)
    {
        auto raw = nvm.Get<uint32_t>(key);
        if (!raw)
        {
            return std::nullopt;
        }
        if constexpr (requires { T::kValueCount; })
        {
            if (*raw >= static_cast<uint32_t>(std::to_underlying(T::kValueCount)))
            {
                return std::nullopt;
            }
        }

        return static_cast<T>(*raw);
    }
    else
    {
        return nvm.Get<T>(key);
    }
}

template <typename... P>
void
Load(ApplicationState& state, hal::INvm& nvm, AS::parameter_list<P...>)
{
    auto qw = state.CheckoutQueuedWriter<P...>();

    (
        [&qw, &nvm]() {
            if (auto value = Read<AS::storage::value_type_of<P>>(nvm, P::kNameHash))
            {
                qw.template Set<P>(std::move(*value));
            }
        }(),
        ...);
}

/// Store the changed parameters. @return true if any was
template <typename... P>
bool
Store(const auto& checkout, hal::INvm& nvm, AS::parameter_list<P...>)
{
    auto stored = false;

    (checkout.template OnNewValue<P>([&nvm, &stored](const auto& value) {
        nvm.Set<AS::storage::value_type_of<P>>(P::kNameHash, value);
        stored = true;
    }),
     ...);

    return stored;
}

} // namespace

Storage::Storage(ApplicationState& application_state, hal::INvm& nvm)
    : m_state(application_state)
    , m_nvm(nvm)
    , m_state_listener(m_state.AttachListener<AS::persistent_parameters>(GetNotifier()))
    , m_state_cache(application_state)
{
    LoadFromNvm();

    // The loaded values aren't changes
    m_state_cache.Pull();
}

std::optional<milliseconds>
Storage::OnActivation()
{
    StoreChanged();

    return std::nullopt;
}

void
Storage::LoadFromNvm()
{
    Load(m_state, m_nvm, AS::persistent_parameters {});
}

void
Storage::StoreChanged()
{
    if (Store(m_state_cache.Pull(), m_nvm, AS::persistent_parameters {}))
    {
        m_nvm.Commit();
    }
}
