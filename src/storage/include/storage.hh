#pragma once

#include "application_state.hh"
#include "hal/i_nvm.hh"
#include "pooled_thread_base.hh"

#include <optional>

/**
 * @brief Keeps AS::persistent_parameters in the NVM, by their kNameHash
 *
 * They are loaded on construction, i.e., before the threads are started, so the others see the
 * stored values from the start. Missing and invalid values (e.g., a corrupt NVM) keep their
 * defaults. Changes are stored when they are seen, so write related ones together (e.g., with a
 * queued writer) to store them together. Empty std::optional values are erased from the NVM.
 */
class Storage : public PooledThreadBase
{
public:
    Storage(ApplicationState& application_state, hal::INvm& nvm);

private:
    std::optional<milliseconds> OnActivation() final;

    void LoadFromNvm();
    void StoreChanged();

    ApplicationState& m_state;
    hal::INvm& m_nvm;
    ListenerCookie m_state_listener;

    // The values when last loaded or stored, to find the changed ones
    ApplicationState::PartialReadOnlyCache<AS::persistent_parameters> m_state_cache;
};
