// A song for a pack, from a Rock Band one's notes and its audio, as GH2 plays
// songs: song <notes.mid> <audio.f32> <channels> <rate> <what each is> <folder> <prefix> <blinks.voc> [calm]
// calm is for a ballad: its band moves at the song's own beat, not twice it. What each channel is, a letter each: g guitar, b bass, . the rest. Writes
// notes.mid, song.vgs, song_p85/65/50.vgs, voice.voc (its mouth, over GH2's own blinks) and
// sections.txt (each section's words). tools/dlc/pack.py runs it.

#include "content/vgs.h"
#include "custom/gh2_chart.h"
#include "slowed.h"
#include "synth/adpcm.h"

#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <thread>

namespace gh2::ark
{
    Made held(std::vector<uint8_t> bytes)
    {
        const auto kept = std::make_shared<std::vector<uint8_t>>(std::move(bytes));
        return {static_cast<uint32_t>(kept->size()), [kept](uint64_t at, uint8_t *to, size_t n)
                {
                    n = at < kept->size() ? std::min<size_t>(n, kept->size() - at) : 0u;
                    std::copy_n(kept->begin() + static_cast<std::ptrdiff_t>(at), n, to);
                    return n;
                }};
    }
}

using namespace gh2;
using Bytes = std::vector<uint8_t>;

static Bytes whole(const std::string &path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error("cannot open " + path);
    return {std::istreambuf_iterator<char>(in), {}};
}
static void save(const std::string &path, const void *from, size_t n)
{
    std::ofstream out(path, std::ios::binary);
    out.write(static_cast<const char *>(from), static_cast<std::streamsize>(n));
    if (!out)
        throw std::runtime_error("cannot write " + path);
}

// A .vgs: "VgS!", 2, a rate and a count of blocks each channel, then a block
// of each channel in turn, the channel in its flags' byte as GH2's.
static Bytes vgsOf(const std::vector<std::vector<int16_t>> &channels, uint32_t rate)
{
    const uint32_t blocks = static_cast<uint32_t>((channels[0].size() + synth::kAdpcmBlockSamples - 1u) / synth::kAdpcmBlockSamples);
    const size_t round = channels.size() * synth::kAdpcmBlockBytes;
    Bytes out(128u + round * blocks);
    const auto put = [&](size_t at, uint32_t v) { std::memcpy(&out[at], &v, 4u); };
    put(0u, 0x21536756u);
    put(4u, 2u);
    std::vector<std::thread> work;
    for (size_t c = 0u; c < channels.size(); ++c)
    {
        put(8u + c * 8u, rate);
        put(12u + c * 8u, blocks);
        work.emplace_back([&, c]
                          {
            synth::AdpcmState state;
            for (uint32_t b = 0u; b < blocks; ++b)
            {
                int16_t in[synth::kAdpcmBlockSamples] = {};
                for (uint32_t i = 0u; i < synth::kAdpcmBlockSamples && b * size_t(synth::kAdpcmBlockSamples) + i < channels[c].size(); ++i)
                    in[i] = channels[c][b * size_t(synth::kAdpcmBlockSamples) + i];
                synth::encodeAdpcm(in, state, static_cast<uint8_t>(c), &out[128u + b * round + c * synth::kAdpcmBlockBytes]);
            } });
    }
    for (std::thread &t : work)
        t.join();
    return out;
}

// Where [end] is, in seconds.
static double endOf(const midi::File &file)
{
    const midi::TempoMap tempos(file);
    for (const midi::Track &track : file.tracks)
        for (const midi::Event &e : track.events)
            if (e.status == midi::kMeta && std::string(e.data.begin(), e.data.end()) == "[end]")
                return tempos.seconds(e.tick);
    throw std::runtime_error("the notes made have no end");
}

int main(int argc, char **argv)
try
{
    if (argc != 9 && !(argc == 10 && std::string(argv[9]) == "calm"))
        throw std::runtime_error("song <notes.mid> <audio.f32> <channels> <rate> <what each is> <folder> <prefix> <blinks.voc> [calm]");
    const std::string folder = std::string(argv[6]) + "/", what = argv[5], prefix = argv[7];
    const size_t channels = std::stoul(argv[3]);
    const uint32_t rate = static_cast<uint32_t>(std::stoul(argv[4]));
    const Bytes raw = whole(argv[2]);
    const size_t frames = raw.size() / 4u / channels;
    if (what.size() != channels || !frames)
        throw std::runtime_error("the audio is not of so many channels");

    std::string why;
    auto chart = custom::parseMid(whole(argv[1]), {}, why);
    if (!chart)
        throw std::runtime_error("the notes: " + why);
    chart->calm = argc == 10; // a ballad's band keeps to its own slow beat
    auto made = custom::toGh2(*chart, double(frames) / rate);
    if (!made)
        throw std::runtime_error("the notes have no part to play");
    // What only the PC game adds goes by GH2's name for it, and each
    // section by the pack's.
    auto file = midi::parse(made->mid);
    if (!file)
        throw std::runtime_error("the notes made cannot be read");
    for (midi::Track &track : file->tracks)
        for (midi::Event &e : track.events)
        {
            if (e.status != midi::kMeta)
                continue;
            std::string text(e.data.begin(), e.data.end());
            if (const size_t at = text.find("_Open]"); at != std::string::npos)
                text.erase(at, 5u);
            if (const size_t at = text.find("custom_section_"); at != std::string::npos)
                text.replace(at, 15u, prefix + "_s");
            e.data.assign(text.begin(), text.end());
        }
    const Bytes mid = midi::write(*file);
    save(folder + "notes.mid", mid.data(), mid.size());
    {
        std::ofstream out(folder + "sections.txt");
        std::vector<std::string> names;
        for (const auto &[tick, name] : chart->sections)
            if (std::find(names.begin(), names.end(), name) == names.end())
                names.push_back(name);
        for (size_t i = 0u; i < names.size(); ++i)
            out << prefix << "_s" << i << "\t" << names[i] << "\n";
    }
    const Bytes voice = custom::withMouth(whole(argv[8]), custom::mouthShapes(made->sung));
    save(folder + "voice.voc", voice.data(), voice.size());

    // The band but its guitar and bass on 0 and 1, the guitar on 2 and 3,
    // the bass on 4: all by one gain, as loud as goes.
    // Then silence: the game's clock stops with the sound, so the song's
    // [end], where the recording ends, is reached only with sound past it.
    const size_t withEnd = std::max(frames, static_cast<size_t>(std::ceil(endOf(*file) * rate))) + 3u * rate;
    std::vector<std::vector<float>> mix(5u, std::vector<float>(withEnd));
    std::string of[3] = {"", "", ""};
    for (size_t c = 0u; c < channels; ++c)
        of[what[c] == 'g' ? 1 : what[c] == 'b' ? 2 : 0] += static_cast<char>(c);
    const float *in = reinterpret_cast<const float *>(raw.data());
    // Channels of a kind go left, right, left, right.
    for (int k = 0; k < 3; ++k)
        for (size_t n = 0u; n < of[k].size(); ++n)
        {
            const size_t c = static_cast<size_t>(of[k][n]);
            const bool one = of[k].size() == 1u;
            for (size_t f = 0u; f < frames; ++f)
            {
                const float v = in[f * channels + c];
                if (k == 2)
                    mix[4][f] += one ? v : v * 0.5f;
                else
                {
                    if (one || n % 2u == 0u)
                        mix[size_t(k) * 2u][f] += v;
                    if (one || n % 2u == 1u)
                        mix[size_t(k) * 2u + 1u][f] += v;
                }
            }
        }
    float peak = 0.0f;
    for (const auto &c : mix)
        for (const float v : c)
            peak = std::max(peak, std::abs(v));
    const float gain = peak > 0.0f ? std::min(32000.0f / peak, 32000.0f * 2.0f) : 0.0f;
    std::vector<std::vector<int16_t>> pcm;
    for (const auto &c : mix)
    {
        pcm.emplace_back(withEnd);
        for (size_t f = 0u; f < withEnd; ++f)
            pcm.back()[f] = static_cast<int16_t>(std::lround(c[f] * gain));
    }
    const Bytes vgs = vgsOf(pcm, rate);
    save(folder + "song.vgs", vgs.data(), vgs.size());
    std::cout << "gain " << 20.0f * std::log10(gain / 32768.0f) << " dB, " << frames / double(rate) << " s\n";

    // Practice's slowed recordings, as GH2's: the bass, then the guitar.
    const slowed::Song slow{"song", {"song"}, {{0u, {4}, 0.0}, {0u, {2, 3}, 0.0}}};
    for (const library::File &f : slowed::files({slow}, [&](const std::string &) { return slowed::decoded(vgs); }))
    {
        const auto bytes = f.make();
        if (!bytes)
            throw std::runtime_error("no slowed recording");
        Bytes out(bytes->size);
        bytes->read(0u, out.data(), out.size());
        save(folder + f.name, out.data(), out.size());
    }
    return 0;
}
catch (const std::exception &e)
{
    std::cerr << "song: " << e.what() << std::endl;
    return 1;
}
