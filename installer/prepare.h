#pragma once
// Makes the folder the player copies to their Xbox from their own discs.
#include <atomic>
#include <filesystem>
#include <mutex>
#include <string>

namespace prepare
{
    enum Disc { kGh2, kGh2x, kGh1, kGh80s, kDiscs };
    inline constexpr const wchar_t *kNames[kDiscs] = {L"Guitar Hero II (PS2)", L"Guitar Hero II (Xbox 360)", L"Guitar Hero (PS2)",
                                                      L"Rocks the 80s (PS2)"};

    struct Job
    {
        std::filesystem::path to, disc[kDiscs];
        std::filesystem::path program; // default.xbe, which comes with the installer

        std::atomic<int> done{0}; // of 1000
        std::atomic<bool> stop{false};
        void say(const std::wstring &text) { const std::lock_guard lock(m_mutex); m_text = text; }
        std::wstring text() { const std::lock_guard lock(m_mutex); return m_text; }

    private:
        std::mutex m_mutex;
        std::wstring m_text;
    };

    // Which game a disc image is, or kDiscs and why it is none.
    Disc identify(const std::filesystem::path &image, std::wstring &why);

    // What went wrong, in words for the player; empty when all is ready.
    // Returned by run once, on the thread it is called from.
    std::wstring run(Job &job);
}
