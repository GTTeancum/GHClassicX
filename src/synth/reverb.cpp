#include "synth/reverb.h"

#include "synth/fixed.h"

#include <algorithm>

namespace gh2::synth
{
    namespace
    {
        // psx-spx, "SPU Reverb Examples": the work area in bytes, then the
        // registers in port order
        //   dAPF1 dAPF2 vIIR vCOMB1 vCOMB2 vCOMB3 vCOMB4 vWALL
        //   vAPF1 vAPF2 mLSAME mRSAME mLCOMB1 mRCOMB1 mLCOMB2 mRCOMB2
        //   dLSAME dRSAME mLDIFF mRDIFF mLCOMB3 mRCOMB3 mLCOMB4 mRCOMB4
        //   dLDIFF dRDIFF mLAPF1 mRAPF1 mLAPF2 mRAPF2 vLIN vRIN
        // indexed by libsd mode. ROOM through HALL are psx-spx's first five;
        // SPACE is Space Echo, ECHO Chaos Echo, DELAY Delay, and PIPE is
        // taken to be Half Echo, the one example left over. GH2 sets only
        // STUDIO_C and ECHO.
        struct Preset
        {
            uint32_t bytes;
            uint16_t r[32];
        };
        constexpr Preset kPresets[10] = {
            {0x10, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1,
                    0, 0, 1, 1, 1, 1, 1, 1, 0, 0, 1, 1, 1, 1, 0, 0}},
            {0x26C0, {0x007D, 0x005B, 0x6D80, 0x54B8, 0xBED0, 0x0000, 0x0000, 0xBA80,
                      0x5800, 0x5300, 0x04D6, 0x0333, 0x03F0, 0x0227, 0x0374, 0x01EF,
                      0x0334, 0x01B5, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
                      0x0000, 0x0000, 0x01B4, 0x0136, 0x00B8, 0x005C, 0x8000, 0x8000}},
            {0x1F40, {0x0033, 0x0025, 0x70F0, 0x4FA8, 0xBCE0, 0x4410, 0xC0F0, 0x9C00,
                      0x5280, 0x4EC0, 0x03E4, 0x031B, 0x03A4, 0x02AF, 0x0372, 0x0266,
                      0x031C, 0x025D, 0x025C, 0x018E, 0x022F, 0x0135, 0x01D2, 0x00B7,
                      0x018F, 0x00B5, 0x00B4, 0x0080, 0x004C, 0x0026, 0x8000, 0x8000}},
            {0x4840, {0x00B1, 0x007F, 0x70F0, 0x4FA8, 0xBCE0, 0x4510, 0xBEF0, 0xB4C0,
                      0x5280, 0x4EC0, 0x0904, 0x076B, 0x0824, 0x065F, 0x07A2, 0x0616,
                      0x076C, 0x05ED, 0x05EC, 0x042E, 0x050F, 0x0305, 0x0462, 0x02B7,
                      0x042F, 0x0265, 0x0264, 0x01B2, 0x0100, 0x0080, 0x8000, 0x8000}},
            {0x6FE0, {0x00E3, 0x00A9, 0x6F60, 0x4FA8, 0xBCE0, 0x4510, 0xBEF0, 0xA680,
                      0x5680, 0x52C0, 0x0DFB, 0x0B58, 0x0D09, 0x0A3C, 0x0BD9, 0x0973,
                      0x0B59, 0x08DA, 0x08D9, 0x05E9, 0x07EC, 0x04B0, 0x06EF, 0x03D2,
                      0x05EA, 0x031D, 0x031C, 0x0238, 0x0154, 0x00AA, 0x8000, 0x8000}},
            {0xADE0, {0x01A5, 0x0139, 0x6000, 0x5000, 0x4C00, 0xB800, 0xBC00, 0xC000,
                      0x6000, 0x5C00, 0x15BA, 0x11BB, 0x14C2, 0x10BD, 0x11BC, 0x0DC1,
                      0x11C0, 0x0DC3, 0x0DC0, 0x09C1, 0x0BC4, 0x07C1, 0x0A00, 0x06CD,
                      0x09C2, 0x05C1, 0x05C0, 0x041A, 0x0274, 0x013A, 0x8000, 0x8000}},
            {0xF6C0, {0x033D, 0x0231, 0x7E00, 0x5000, 0xB400, 0xB000, 0x4C00, 0xB000,
                      0x6000, 0x5400, 0x1ED6, 0x1A31, 0x1D14, 0x183B, 0x1BC2, 0x16B2,
                      0x1A32, 0x15EF, 0x15EE, 0x1055, 0x1334, 0x0F2D, 0x11F6, 0x0C5D,
                      0x1056, 0x0AE1, 0x0AE0, 0x07A2, 0x0464, 0x0232, 0x8000, 0x8000}},
            {0x18040, {0x0001, 0x0001, 0x7FFF, 0x7FFF, 0x0000, 0x0000, 0x0000, 0x8100,
                       0x0000, 0x0000, 0x1FFF, 0x0FFF, 0x1005, 0x0005, 0x0000, 0x0000,
                       0x1005, 0x0005, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
                       0x0000, 0x0000, 0x1004, 0x1002, 0x0004, 0x0002, 0x8000, 0x8000}},
            {0x18040, {0x0001, 0x0001, 0x7FFF, 0x7FFF, 0x0000, 0x0000, 0x0000, 0x0000,
                       0x0000, 0x0000, 0x1FFF, 0x0FFF, 0x1005, 0x0005, 0x0000, 0x0000,
                       0x1005, 0x0005, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
                       0x0000, 0x0000, 0x1004, 0x1002, 0x0004, 0x0002, 0x8000, 0x8000}},
            {0x3C00, {0x0017, 0x0013, 0x70F0, 0x4FA8, 0xBCE0, 0x4510, 0xBEF0, 0x8500,
                      0x5F80, 0x54C0, 0x0371, 0x02AF, 0x02E5, 0x01DF, 0x02B0, 0x01D7,
                      0x0358, 0x026A, 0x01D6, 0x011E, 0x012D, 0x00B1, 0x011F, 0x0059,
                      0x01A0, 0x00E3, 0x0058, 0x0040, 0x0028, 0x0014, 0x8000, 0x8000}},
        };

        // PCSX2's half-band filter (ReverbResample.cpp), for both directions;
        // upsampling doubles it, since every other input is zero.
        constexpr uint32_t kTaps = 39u;
        // One weight of nothing more, to make ten fours of them.
        alignas(8) constexpr int16_t kFilter[kTaps + 1u] = {
            -1, 0, 2, 0, -10, 0, 35, 0, -103, 0, 266, 0, -616, 0, 1332, 0, -2960, 0, 10246, 16384,
            10246, 0, -2960, 0, 1332, 0, -616, 0, 266, 0, -103, 0, 35, 0, -10, 0, 2, 0, -1, 0,
        };
        alignas(8) constexpr int16_t kUpFilter[kTaps + 1u] = {
            -2, 0, 4, 0, -20, 0, 70, 0, -206, 0, 532, 0, -1232, 0, 2664, 0, -5920, 0, 20492, 32767,
            20492, 0, -5920, 0, 2664, 0, -1232, 0, 532, 0, -206, 0, 70, 0, -20, 0, 4, 0, -2, 0,
        };

        // Forty samples by their weights, added up. By hand: the compiler
        // has no way to say this for a Pentium III. doneFiltering() must
        // follow before anything uses floating point.
        inline int32_t filter(const int16_t *x, const int16_t *weights)
        {
#if defined(__i386__) || defined(__x86_64__)
            int32_t sum;
            __asm__("movq (%1), %%mm0\n pmaddwd (%2), %%mm0\n movq 8(%1), %%mm1\n pmaddwd 8(%2), %%mm1\n"
                    "movq 16(%1), %%mm2\n pmaddwd 16(%2), %%mm2\n movq 24(%1), %%mm3\n pmaddwd 24(%2), %%mm3\n"
                    "paddd %%mm2, %%mm0\n paddd %%mm3, %%mm1\n"
                    "movq 32(%1), %%mm2\n pmaddwd 32(%2), %%mm2\n movq 40(%1), %%mm3\n pmaddwd 40(%2), %%mm3\n"
                    "paddd %%mm2, %%mm0\n paddd %%mm3, %%mm1\n"
                    "movq 48(%1), %%mm2\n pmaddwd 48(%2), %%mm2\n movq 56(%1), %%mm3\n pmaddwd 56(%2), %%mm3\n"
                    "paddd %%mm2, %%mm0\n paddd %%mm3, %%mm1\n"
                    "movq 64(%1), %%mm2\n pmaddwd 64(%2), %%mm2\n movq 72(%1), %%mm3\n pmaddwd 72(%2), %%mm3\n"
                    "paddd %%mm2, %%mm0\n paddd %%mm3, %%mm1\n paddd %%mm1, %%mm0\n"
                    "movq %%mm0, %%mm1\n psrlq $32, %%mm1\n paddd %%mm1, %%mm0\n movd %%mm0, %0"
                    : "=r"(sum)
                    : "r"(x), "r"(weights)
                    : "mm0", "mm1", "mm2", "mm3", "memory");
            return sum;
#else
            uint32_t sum = 0u;
            for (uint32_t i = 0; i < kTaps + 1u; ++i)
                sum += static_cast<uint32_t>(x[i] * weights[i]);
            return static_cast<int32_t>(sum);
#endif
        }
        inline void doneFiltering()
        {
#if defined(__i386__) || defined(__x86_64__)
            __asm__("emms");
#endif
        }
    }

    // Always clears the work area: the module ORs SD_REV_MODE_CLEAR_WA
    // (0x100) into every mode it sets (0x7dc), the same mode or not.
    void Reverb::setMode(uint32_t mode)
    {
        mode &= 0xffu;
        if (mode >= 10u)
            mode = 0u;
        m_mode = mode;
        std::copy(std::begin(kPresets[mode].r), std::end(kPresets[mode].r), m_r.begin());
        m_buffer.assign(std::max<uint32_t>(kPresets[mode].bytes / 2u, 8u), 0);
        m_pos = 0;
        m_down = {};
        m_up = {};
        findTaps();
    }

    void Reverb::setDepth(int16_t left, int16_t right)
    {
        m_depthL = left;
        m_depthR = right;
    }

    // sceSdSetEffectAttr, as ps2sdk's libsd has it (effect.c): for ECHO and
    // DELAY the feedback becomes vWALL and the delay moves the taps it reads
    // from. The presets hold these for a delay of 0x7f, and ECHO's for a
    // feedback of 0x80.
    void Reverb::setEcho(int32_t delay, int32_t feedback)
    {
        if (m_mode != 7u && m_mode != 8u)
            return;
        const uint16_t taps = static_cast<uint16_t>((delay + 1) << 5);
        m_r[7] = static_cast<uint16_t>(feedback * 258);
        m_r[10] = static_cast<uint16_t>((taps << 1) - m_r[0]);
        m_r[11] = static_cast<uint16_t>(taps - m_r[1]);
        m_r[16] = static_cast<uint16_t>(m_r[17] + taps);
        m_r[12] = static_cast<uint16_t>(m_r[13] + taps);
        m_r[27] = static_cast<uint16_t>(m_r[29] + taps);
        m_r[26] = static_cast<uint16_t>(m_r[28] + taps);
        findTaps();
    }

    bool Reverb::active() const
    {
        return m_mode != 0u && (m_depthL != 0 || m_depthR != 0);
    }

    // Offsets are relative to the buffer address and wrap within the work
    // area, all in samples: a register's 8-byte units are four, and psx-spx's
    // [m-2] (bytes) is one sample back.
    void Reverb::findTaps()
    {
        const int32_t size = static_cast<int32_t>(m_buffer.size());
        auto m = [this](int i) { return static_cast<int32_t>(m_r[i]) * 4; };
        auto place = [size](int32_t offset) { return static_cast<uint32_t>(wrap(offset, size)); };
        for (int right = 0; right < 2; ++right)
        {
            Taps &t = m_taps[right];
            const int32_t same = m(right ? 11 : 10);              // mRSAME : mLSAME
            const int32_t diff = m(right ? 19 : 18);              // mRDIFF : mLDIFF
            const int32_t apf1 = m(right ? 27 : 26), apf2 = m(right ? 29 : 28);
            t.same = place(same);
            t.sameBefore = place(same - 1);
            t.sameFrom = place(m(right ? 17 : 16));               // dRSAME : dLSAME
            t.diff = place(diff);
            t.diffBefore = place(diff - 1);
            t.diffFrom = place(m(right ? 24 : 25));               // dLDIFF : dRDIFF
            t.comb[0] = place(m(right ? 13 : 12));
            t.comb[1] = place(m(right ? 15 : 14));
            t.comb[2] = place(m(right ? 21 : 20));
            t.comb[3] = place(m(right ? 23 : 22));
            t.apf1 = place(apf1);
            t.apf1From = place(apf1 - m(0));
            t.apf2 = place(apf2);
            t.apf2From = place(apf2 - m(1));
        }
    }

    // One side's step, as PCSX2's DoReverb runs it: the same-side and
    // other-side reflections, the combs and the two all-pass filters, with
    // what it writes back saturated.
    int32_t Reverb::step(bool right, int32_t in)
    {
        auto v = [this](int i) { return static_cast<int32_t>(static_cast<int16_t>(m_r[i])); };
        const int32_t vIIR = v(2), vWALL = v(7), vAPF1 = v(8), vAPF2 = v(9);
        const Taps &t = m_taps[right];
        int16_t *const buffer = m_buffer.data();
        const uint32_t size = static_cast<uint32_t>(m_buffer.size()), pos = m_pos;
        auto at = [=](uint32_t tap) -> int16_t & {
            const uint32_t i = pos + tap;
            return buffer[i >= size ? i - size : i];
        };

        in = mul15(v(right ? 31 : 30), in);
        const int32_t sameWas = at(t.sameBefore), diffWas = at(t.diffBefore);
        const int32_t same = mul15(vIIR, in + mul15(vWALL, at(t.sameFrom)) - sameWas) + sameWas;
        const int32_t diff = mul15(vIIR, in + mul15(vWALL, at(t.diffFrom)) - diffWas) + diffWas;
        int32_t out = 0;
        for (int i = 0; i < 4; ++i)
            out += mul15(v(3 + i), at(t.comb[i]));
        const int32_t from1 = at(t.apf1From), from2 = at(t.apf2From);
        const int32_t a1 = out - mul15(vAPF1, from1);
        out = from1 + mul15(vAPF1, a1);
        const int32_t a2 = out - mul15(vAPF2, from2);
        out = from2 + mul15(vAPF2, a2);
        at(t.same) = static_cast<int16_t>(clamp16(same));
        at(t.diff) = static_cast<int16_t>(clamp16(diff));
        at(t.apf1) = static_cast<int16_t>(clamp16(a1));
        at(t.apf2) = static_cast<int16_t>(clamp16(a2));
        return clamp16(out);
    }

    // Every cycle the input goes into the down filter's history; one side
    // steps on its filtered input, and its output goes into the up filter's
    // history with a zero for the other side. The buffer address moves on
    // after the right side.
    void Reverb::process(const int32_t *send, int32_t *out, size_t frames)
    {
        for (size_t f = 0; f < frames; ++f)
        {
            for (uint32_t side = 0; side < 2u; ++side)
            {
                const int16_t in = static_cast<int16_t>(clamp16(send[f * 2u + side]));
                m_down[side][m_bufPos] = in;
                m_down[side][m_bufPos | 64u] = in;
            }
            const bool right = m_cycle & 1u;
            const uint32_t first = (m_bufPos + 64u - kTaps) & 63u; // the 39 before this one
            const int32_t down = filter(&m_down[right][first], kFilter);
            const int32_t wet = step(right, clamp16(down >> 15));

            m_up[right][m_bufPos] = m_up[right][m_bufPos | 64u] = static_cast<int16_t>(wet);
            m_up[!right][m_bufPos] = m_up[!right][m_bufPos | 64u] = 0;
            const int32_t l = filter(&m_up[0][first], kUpFilter);
            const int32_t r = filter(&m_up[1][first], kUpFilter);
            out[f * 2u] += mul15(clamp16(l >> 15), m_depthL);
            out[f * 2u + 1u] += mul15(clamp16(r >> 15), m_depthR);

            if (right && ++m_pos == m_buffer.size())
                m_pos = 0u;
            m_bufPos = (m_bufPos + 1u) & 63u;
            ++m_cycle;
        }
        doneFiltering();
    }
}
