#pragma once

#include "base_thread.hh"
#include "filesystem.hh"

/**
 * @brief Temporary, to check the filesystem on the external flash. Prints the result at startup
 *
 * Counts the boots in a file, which shows if data is kept, and measures how long things take.
 */
class FilesystemCheck : public os::BaseThread
{
public:
    explicit FilesystemCheck(Filesystem& filesystem);

private:
    void OnStartup() final;
    std::optional<milliseconds> OnActivation() final;

    void CountBoots();
    void WriteAndReadBack();

    Filesystem& m_filesystem;
};
