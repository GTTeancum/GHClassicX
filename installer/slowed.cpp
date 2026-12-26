#include "slowed.h"

#include "synth/adpcm.h"

#include <signalsmith-stretch/signalsmith-stretch.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <future>
#include <map>
#include <numbers>
#include <optional>
#include <set>
#include <stdexcept>
#include <thread>

namespace slowed
{
    namespace
    {
        using namespace gh2;
        using Sound = std::vector<float>;

        constexpr uint32_t kHeaderBytes = 0x80u;
        constexpr float kFull = 0.98f; // the loudest sample

        // The rate each speed's file says. Slowed, it plays at the speed's
        // share of that: about 16 kHz, where GH2's play at 12, and an exact
        // step of the sound chip's pitch.
        uint32_t rateOf(int speed) { return speed == 85 ? 18750u : speed == 65 ? 24375u : 31875u; }

        // Sound at another rate, what is too high for it left out: a sinc
        // under a Kaiser window, read from a table between its points.
        class Resampler
        {
        public:
            Resampler(double from, double to) : m_step(from / to), m_scale(std::min(1.0, to / from) * 0.95)
            {
                const double beta = 9.0;
                m_table.resize(kLobes * kPoints + 2u);
                for (size_t i = 0u; i < m_table.size(); ++i)
                {
                    const double x = double(i) / kPoints, in = x / kLobes;
                    const double window = in < 1.0 ? bessel(beta * std::sqrt(1.0 - in * in)) / bessel(beta) : 0.0;
                    m_table[i] = static_cast<float>((i ? std::sin(std::numbers::pi * x) / (std::numbers::pi * x) : 1.0) * window * m_scale);
                }
            }
            Sound operator()(const Sound &in) const
            {
                Sound out(static_cast<size_t>(double(in.size()) / m_step));
                const double reach = kLobes / m_scale;
                for (size_t i = 0u; i < out.size(); ++i)
                {
                    const double at = double(i) * m_step;
                    const auto first = static_cast<int64_t>(std::max(0.0, std::ceil(at - reach)));
                    const auto last = std::min(static_cast<int64_t>(in.size()) - 1, static_cast<int64_t>(at + reach));
                    float sum = 0.0f;
                    for (int64_t k = first; k <= last; ++k)
                    {
                        const auto x = static_cast<float>(std::fabs(double(k) - at) * m_scale * kPoints);
                        const auto p = static_cast<uint32_t>(x);
                        sum += in[static_cast<size_t>(k)] * (m_table[p] + (m_table[p + 1u] - m_table[p]) * (x - float(p)));
                    }
                    out[i] = sum;
                }
                return out;
            }

        private:
            static constexpr uint32_t kLobes = 32u, kPoints = 512u;
            static double bessel(double x)
            {
                double sum = 1.0, term = 1.0;
                for (int k = 1; k < 60; ++k)
                    sum += term *= (x / 2.0 / k) * (x / 2.0 / k);
                return sum;
            }
            double m_step, m_scale;
            Sound m_table;
        };

        // As the PC port plays a slowed song (src/content/song_speed.cpp),
        // and the same every time.
        std::vector<Sound> stretched(const std::vector<Sound> &in, double rate, double speed)
        {
            const size_t channels = in.size(), frames = static_cast<size_t>(double(in[0].size()) / speed);
            signalsmith::stretch::SignalsmithStretch<float> stretch(1L);
            stretch.presetDefault(static_cast<int>(channels), static_cast<float>(rate));
            std::vector<Sound> out(channels, Sound(frames)), from(channels);
            size_t taken = 0u;
            const auto take = [&](size_t through)
            {
                for (size_t c = 0u; c < channels; ++c)
                {
                    from[c].assign(through - taken, 0.0f);
                    if (taken < in[c].size())
                        std::copy(in[c].begin() + std::ptrdiff_t(taken), in[c].begin() + std::ptrdiff_t(std::min(through, in[c].size())), from[c].begin());
                }
                const size_t n = through - taken;
                taken = through;
                return static_cast<int>(n);
            };
            const auto ahead = static_cast<size_t>(stretch.outputSeekLength(static_cast<float>(speed)));
            stretch.outputSeek(from, take(ahead));
            constexpr size_t kAtOnce = 512u * synth::kAdpcmBlockSamples;
            std::vector<float *> to(channels);
            for (size_t at = 0u; at < frames;)
            {
                const size_t n = std::min(kAtOnce, frames - at);
                for (size_t c = 0u; c < channels; ++c)
                    to[c] = out[c].data() + at;
                const int got = take(static_cast<size_t>(std::llround(double(at + n) * speed)) + ahead);
                stretch.process(from, got, to, static_cast<int>(n));
                at += n;
            }
            return out;
        }

        std::vector<uint8_t> encoded(const std::vector<Sound> &sound, uint32_t rate)
        {
            const size_t blocks = (sound[0].size() + synth::kAdpcmBlockSamples - 1u) / synth::kAdpcmBlockSamples + 1u; // the last one silent
            std::vector<uint8_t> out(kHeaderBytes + blocks * sound.size() * synth::kAdpcmBlockBytes, 0u);
            std::memcpy(out.data(), "VgS!\2", 5u);
            const auto count = static_cast<uint32_t>(blocks);
            for (size_t c = 0u; c < sound.size(); ++c)
            {
                std::memcpy(out.data() + 8u + 8u * c, &rate, 4u);
                std::memcpy(out.data() + 12u + 8u * c, &count, 4u);
                synth::AdpcmState state;
                for (size_t b = 0u; b < blocks; ++b)
                {
                    uint8_t *to = out.data() + kHeaderBytes + (b * sound.size() + c) * synth::kAdpcmBlockBytes;
                    if (b + 1u == blocks)
                    {
                        to[1] = static_cast<uint8_t>(0x80u | c);
                        continue;
                    }
                    int16_t samples[synth::kAdpcmBlockSamples] = {};
                    for (size_t i = 0u; i < synth::kAdpcmBlockSamples && b * synth::kAdpcmBlockSamples + i < sound[c].size(); ++i)
                        samples[i] = static_cast<int16_t>(std::lround(std::clamp(sound[c][b * synth::kAdpcmBlockSamples + i], -1.0f, 1.0f) * 32767.0f));
                    synth::encodeAdpcm(samples, state, static_cast<uint8_t>(c), to);
                }
            }
            return out;
        }

        float loudest(const Sound &s)
        {
            float most = 0.0f;
            for (const float x : s)
                most = std::max(most, std::fabs(x));
            return most;
        }

        struct Made
        {
            std::vector<uint8_t> speed[std::size(kSpeeds)];
        };

        // A song's parts, each at its recording's rate.
        Made make(const Song &song, std::vector<std::unique_ptr<vgs::Pcm>> recordings)
        {
            std::vector<Sound> parts(song.parts.size());
            std::vector<double> apart(parts.size(), 0.0), mixed(parts.size(), 0.0); // the power of its channels, and of their mix
            for (size_t r = 0u; r < recordings.size(); ++r)
            {
                vgs::Pcm &from = *recordings[r];
                constexpr uint32_t kAtOnce = 1u << 16;
                std::vector<Sound> chunk(from.channels, Sound(kAtOnce));
                std::vector<float *> to;
                for (Sound &c : chunk)
                    to.push_back(c.data());
                for (uint32_t n; (n = from.fill(to.data(), kAtOnce)) > 0u;)
                    for (size_t p = 0u; p < parts.size(); ++p)
                        if (song.parts[p].recording == r)
                        {
                            const size_t had = parts[p].size();
                            parts[p].resize(had + n, 0.0f);
                            const auto many = float(song.parts[p].channels.size());
                            for (const int c : song.parts[p].channels)
                                for (uint32_t i = 0u; i < n; ++i)
                                {
                                    const float x = chunk.at(static_cast<size_t>(c))[i];
                                    parts[p][had + i] += x / many;
                                    apart[p] += x * x / many;
                                }
                            for (uint32_t i = 0u; i < n; ++i)
                                mixed[p] += parts[p][had + i] * parts[p][had + i];
                        }
            }
            // Mixed, two sides that differ are quieter than they were apart: a
            // part gets that back, up to what two unlike ones lose.
            std::vector<float> by(parts.size(), 1.0f);
            for (size_t p = 0u; p < parts.size() && song.balanced; ++p)
                by[p] = static_cast<float>(std::pow(10.0, song.parts[p].gain / 20.0) *
                                           (mixed[p] > 0.0 ? std::clamp(std::sqrt(apart[p] / mixed[p]), 1.0, std::numbers::sqrt2) : 1.0));
            Made made;
            std::vector<std::future<void>> speeds;
            for (size_t s = 0u; s < std::size(kSpeeds); ++s)
                speeds.push_back(std::async(std::launch::async, [&, s]
                {
                    const double speed = kSpeeds[s] / 100.0, plays = rateOf(kSpeeds[s]) * speed;
                    std::vector<Sound> in;
                    size_t longest = 0u;
                    for (size_t p = 0u; p < parts.size(); ++p)
                    {
                        in.push_back(Resampler(recordings[song.parts[p].recording]->rate, plays)(parts[p]));
                        longest = std::max(longest, in.back().size());
                    }
                    for (Sound &part : in)
                        part.resize(longest, 0.0f);
                    std::vector<Sound> out = stretched(in, plays, speed);
                    float most = 0.0f;
                    for (size_t p = 0u; p < out.size(); ++p)
                        most = std::max(most, loudest(out[p]) * by[p]);
                    for (size_t p = 0u; p < out.size(); ++p)
                    {
                        const float top = song.balanced ? most : loudest(out[p]);
                        const float gain = top > 0.0f ? by[p] * kFull / top : 0.0f;
                        for (float &x : out[p])
                            x *= gain;
                    }
                    made.speed[s] = encoded(out, rateOf(kSpeeds[s]));
                }));
            for (auto &speed : speeds)
                speed.get();
            return made;
        }

        // The songs in the order they are written, a few made ahead.
        using Open = std::function<std::unique_ptr<vgs::Pcm>(const std::string &)>;
        class Queue
        {
        public:
            Queue(std::vector<Song> songs, Open open) : m_songs(std::move(songs)), m_open(std::move(open))
            {
                // Three speeds a song, and some of the computer left alone.
                const unsigned threads = std::thread::hardware_concurrency();
                m_ahead = std::clamp(threads / 5u, 1u, 4u);
            }
            std::vector<uint8_t> get(size_t song, size_t speed)
            {
                for (size_t s = song; s < std::min(song + m_ahead, m_songs.size()); ++s)
                    if (m_begun.insert(s).second)
                    {
                        // Opened here: the discs are read by one thread at a time.
                        std::vector<std::unique_ptr<vgs::Pcm>> recordings;
                        for (const std::string &name : m_songs[s].recordings)
                            if (!recordings.emplace_back(m_open(name)))
                                throw std::runtime_error(name + " could not be read.");
                        m_coming[s] = std::async(std::launch::async, [this, s, r = std::move(recordings)]() mutable
                                                 { return make(m_songs[s], std::move(r)); });
                    }
                if (const auto coming = m_coming.find(song); coming != m_coming.end())
                {
                    m_made[song] = coming->second.get();
                    m_coming.erase(coming);
                }
                Made &made = m_made.at(song);
                std::vector<uint8_t> bytes = std::move(made.speed[speed]);
                made.speed[speed].clear();
                if (std::all_of(std::begin(made.speed), std::end(made.speed), [](const auto &s) { return s.empty(); }))
                    m_made.erase(song);
                return bytes;
            }

        private:
            std::vector<Song> m_songs;
            Open m_open;
            size_t m_ahead;
            std::set<size_t> m_begun;
            std::map<size_t, Made> m_made;
            std::map<size_t, std::future<Made>> m_coming; // last: waited for before what they read goes
        };

        class Decoded final : public vgs::Pcm
        {
        public:
            explicit Decoded(const std::vector<uint8_t> &file)
            {
                for (uint32_t c = 0u; c < 15u && file.size() >= kHeaderBytes && std::memcmp(file.data(), "VgS!", 4u) == 0; ++c)
                {
                    uint32_t its = 0u;
                    std::memcpy(&its, file.data() + 8u + 8u * c, 4u);
                    if (its == 0u)
                        break;
                    if (c && its != rate)
                        throw std::runtime_error("a recording's channels have rates of their own");
                    rate = its;
                    ++channels;
                }
                m_sound.resize(channels);
                std::vector<synth::AdpcmState> states(channels);
                for (size_t at = kHeaderBytes; at + synth::kAdpcmBlockBytes <= file.size(); at += synth::kAdpcmBlockBytes)
                {
                    const uint32_t c = file[at + 1u] & 0x0fu;
                    if (c >= channels || (file[at + 1u] & 0x80u))
                        continue;
                    int16_t samples[synth::kAdpcmBlockSamples];
                    synth::decodeAdpcm(file.data() + at, states[c], samples);
                    m_sound[c].insert(m_sound[c].end(), std::begin(samples), std::end(samples));
                }
                for (const auto &c : m_sound)
                    frames = std::max<uint64_t>(frames, c.size());
            }
            bool seek(uint64_t frame) override
            {
                m_at = frame;
                return true;
            }
            uint32_t read(float *const *out, uint32_t most) override
            {
                const auto n = static_cast<uint32_t>(std::min<uint64_t>(most, frames - std::min(m_at, frames)));
                for (uint32_t c = 0u; c < channels; ++c)
                    for (uint32_t i = 0u; i < n; ++i)
                        out[c][i] = m_at + i < m_sound[c].size() ? m_sound[c][static_cast<size_t>(m_at + i)] / 32768.0f : 0.0f;
                m_at += n;
                return n;
            }

        private:
            std::vector<std::vector<int16_t>> m_sound;
            uint64_t m_at = 0u;
        };
    }

    std::unique_ptr<vgs::Pcm> decoded(const std::vector<uint8_t> &vgs)
    {
        auto made = std::make_unique<Decoded>(vgs);
        return made->channels && made->frames ? std::move(made) : nullptr;
    }

    // GH2's: the song's guitar beside its bass, or beside co-op's rhythm
    // guitar, and drum clicks from its notes. A song of GH1's has neither
    // another instrument of its own nor the clicks, so its band plays along,
    // as it does at full speed.
    Song addTo(dtb::Node &entry)
    {
        const auto need = [&](const dtb::Node *node) -> const dtb::Node &
        {
            if (!node || node->nodes.size() < 2u)
                throw std::runtime_error("a song's entry is not as expected.");
            return *node;
        };
        const auto channels = [&](const dtb::Node &block, const char *instrument)
        {
            std::vector<int> out;
            if (const dtb::Node *of = dtb::find(need(dtb::find(block, "tracks")).nodes[1], instrument); of && of->nodes.size() > 1u)
            {
                if (of->nodes[1].type == dtb::kArray)
                    for (const dtb::Node &c : of->nodes[1].nodes)
                        out.push_back(c.integer);
                else
                    out.push_back(of->nodes[1].integer);
            }
            return out;
        };
        const dtb::Node block = need(dtb::find(entry, "song"));
        const dtb::Node *coop = dtb::find(entry, "song_coop");
        const std::string path = need(dtb::find(block, "name")).nodes[1].text;
        Song song{path, {path + ".vgs"}, {}};
        const std::vector<int> guitar = channels(block, "guitar"), bass = channels(block, "bass");
        const std::vector<int> rhythm = coop ? channels(*coop, "rhythm") : std::vector<int>{};
        const char *beside = nullptr;
        if (!bass.empty())
        {
            beside = "bass";
            song.parts = {{0u, bass, 0.0}, {0u, guitar, 0.0}};
        }
        else if (!rhythm.empty())
        {
            beside = "rhythm";
            song.recordings.push_back(need(dtb::find(*coop, "name")).nodes[1].text + ".vgs");
            song.parts = {{1u, rhythm, 0.0}, {0u, guitar, 0.0}};
        }
        else
        {
            const dtb::Node &vols = need(dtb::find(block, "vols")).nodes[1];
            const auto gain = [&](int c) { return double(dtb::number(vols.nodes.at(static_cast<size_t>(c))).value_or(0.0f)); };
            std::vector<int> band;
            for (int c = 0; c < static_cast<int>(vols.nodes.size()); ++c)
                if (std::find(guitar.begin(), guitar.end(), c) == guitar.end())
                    band.push_back(c);
            if (guitar.empty() || band.empty())
                throw std::runtime_error("a song's entry is not as expected.");
            song.parts = {{0u, band, gain(band[0])}, {0u, guitar, gain(guitar[0])}};
            song.balanced = true;
        }
        const auto named = [](const char *key, dtb::Node value) { return dtb::array({dtb::symbol(key), std::move(value)}); };
        std::vector<dtb::Node> speeds = {dtb::integer(100)};
        for (size_t s = 0u; s < std::size(kSpeeds); ++s)
        {
            speeds.push_back(dtb::integer(kSpeeds[s]));
            std::vector<dtb::Node> tracks;
            if (beside)
                tracks.push_back(named(beside, dtb::integer(0)));
            tracks.push_back(named("guitar", dtb::integer(1)));
            // The rest as the song's own: its notes, its hammer-ons.
            dtb::Node its = dtb::array({dtb::symbol(("song_practice_" + std::to_string(s + 1u)).c_str()),
                                        named("name", dtb::symbol((path + "_p" + std::to_string(kSpeeds[s])).c_str())),
                                        named("tracks", dtb::array(std::move(tracks))),
                                        named("pans", dtb::array({dtb::real(0.0f), dtb::real(0.0f)})),
                                        named("vols", dtb::array({dtb::real(0.0f), dtb::real(0.0f)})),
                                        named("cores", dtb::array({dtb::integer(-1), dtb::integer(-1)}))});
            for (const dtb::Node &node : block.nodes)
                if (!node.nodes.empty())
                    if (const std::string &key = node.nodes[0].text; key != "name" && key != "tracks" && key != "pans" && key != "vols" && key != "cores")
                        its.nodes.push_back(node);
            entry.nodes.push_back(std::move(its));
        }
        entry.nodes.push_back(named("practice_speeds", dtb::array(std::move(speeds))));
        return song;
    }

    std::vector<library::File> files(std::vector<Song> songs, Open open)
    {
        std::sort(songs.begin(), songs.end(), [](const Song &a, const Song &b) { return a.path < b.path; }); // as they are written
        std::vector<std::string> paths;
        for (const Song &song : songs)
            paths.push_back(song.path);
        const auto queue = std::make_shared<Queue>(std::move(songs), std::move(open));
        std::vector<library::File> out;
        for (size_t s = 0u; s < paths.size(); ++s)
            for (size_t i = 0u; i < std::size(kSpeeds); ++i)
                out.push_back({paths[s] + "_p" + std::to_string(kSpeeds[i]) + ".vgs", 0u, 0u, nullptr,
                               [queue, s, i]() -> std::optional<ark::Made> { return ark::held(queue->get(s, i)); }});
        return out;
    }
}
