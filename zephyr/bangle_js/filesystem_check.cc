#include "filesystem_check.hh"

#include <algorithm>
#include <array>
#include <cstdio>

namespace
{

constexpr auto kBootsFile = "check/boots.txt";
constexpr auto kDataFile = "check/data.bin";

// Together about a minute of a track
constexpr auto kChunkSize = 256uz;
constexpr auto kChunks = 10;

std::array<std::byte, kChunkSize>
CreateChunk(int index)
{
    std::array<std::byte, kChunkSize> out;
    for (auto i = 0u; i < out.size(); i++)
    {
        out[i] = static_cast<std::byte>(i * 7 + index);
    }

    return out;
}

unsigned
MillisecondsSince(milliseconds start)
{
    return static_cast<unsigned>((os::GetTimeStamp() - start).count());
}

} // namespace

FilesystemCheck::FilesystemCheck(Filesystem& filesystem)
    : m_filesystem(filesystem)
{
}

void
FilesystemCheck::OnStartup()
{
    const auto start = os::GetTimeStamp();
    const auto space = m_filesystem.FreeSpace();

    if (!space)
    {
        printf("FS check: FAILED, not mounted\n");
        return;
    }
    printf("FS check: %u KB free, calculated in %u ms\n",
           static_cast<unsigned>(*space / 1024),
           MillisecondsSince(start));

    CountBoots();
    WriteAndReadBack();
}

std::optional<milliseconds>
FilesystemCheck::OnActivation()
{
    return std::nullopt;
}

void
FilesystemCheck::CountBoots()
{
    // One byte per boot
    constexpr auto kBoot = std::array {std::byte {'.'}};

    const auto start = os::GetTimeStamp();
    auto file = m_filesystem.OpenWritable(kBootsFile);
    if (!file || !file->Write(kBoot) || !file->Sync())
    {
        printf("FS check: FAILED to write %s\n", kBootsFile);
        return;
    }

    printf("FS check: boot number %u, stored in %u ms\n",
           static_cast<unsigned>(file->Size().value_or(0)),
           MillisecondsSince(start));
}

void
FilesystemCheck::WriteAndReadBack()
{
    auto start = os::GetTimeStamp();
    {
        auto file = m_filesystem.OpenWritable(kDataFile, Filesystem::WriteMode::kTruncate);
        auto written = file.has_value();

        for (auto i = 0; i < kChunks && written; i++)
        {
            written = file->Write(CreateChunk(i));
        }
        if (!written || !file->Sync())
        {
            printf("FS check: FAILED to write %s\n", kDataFile);
            return;
        }
    }
    const auto write_time = MillisecondsSince(start);

    start = os::GetTimeStamp();
    auto file = m_filesystem.OpenReadOnly(kDataFile);
    auto correct = file.has_value();
    for (auto i = 0; i < kChunks && correct; i++)
    {
        std::array<std::byte, kChunkSize> chunk;

        correct = file->Read(chunk) == chunk.size() && chunk == CreateChunk(i);
    }

    printf("FS check: %s, %u bytes written in %u ms and read in %u ms\n",
           correct ? "OK" : "FAILED to read back",
           static_cast<unsigned>(kChunks * kChunkSize),
           write_time,
           MillisecondsSince(start));
}
