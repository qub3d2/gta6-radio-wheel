// Reads pictures out of the game's own texture file, data\ttdb\ui\ttdb_ui.ttpf.
//
// The file is a list of packed pieces: "RDS5", the number of entries, then 8 bytes each: where the piece is in the file
// (24 bits, in steps of 256 bytes), 3 bits that say how it is packed (0: zlib), and where it goes in memory (16 bits, in
// steps of 16 KB). A logo is one piece: a 256 x 256 picture in BC1 (32 KB) or BC7 (64 KB), in tiles of 4 KB.
#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace gametex {

using Bytes = std::vector<uint8_t>;
constexpr int kSide = 256;

// ---- zlib --------------------------------------------------------------------------------------------------------

// Unpacks one zlib stream of a known size. Empty: it isn't one, or its size or checksum is another.
class Inflate {
public:
    static Bytes run(const uint8_t* in, size_t n, size_t size) {
        if (n < 6 || (in[0] & 15) != 8 || (in[0] << 8 | in[1]) % 31 || in[1] & 32) return {};
        Inflate z(in + 2, n - 2, size);
        if (!z.blocks() || z.out_.size() != size) return {};
        z.count_ -= z.count_ % 8;
        uint32_t sum = 0, a = 1, b = 0;
        for (int i = 0; i < 4; ++i) sum = sum << 8 | z.bits(8);
        for (uint8_t c : z.out_) a = (a + c) % 65521, b = (b + a) % 65521;
        return z.bad_ || sum != (b << 16 | a) ? Bytes{} : z.out_;
    }

private:
    struct Codes {
        uint16_t count[16] = {}, symbol[288] = {};
        bool set(const uint8_t* length, int n) {
            memset(count, 0, sizeof count);
            for (int i = 0; i < n; ++i) ++count[length[i]];
            count[0] = 0;
            int left = 1;
            uint16_t at[16] = {};
            for (int l = 1; l < 16; ++l) {
                left = left * 2 - count[l];
                if (left < 0) return false;
                if (l < 15) at[l + 1] = static_cast<uint16_t>(at[l] + count[l]);
            }
            for (int i = 0; i < n; ++i)
                if (length[i]) symbol[at[length[i]]++] = static_cast<uint16_t>(i);
            return true;
        }
    };
    Inflate(const uint8_t* in, size_t n, size_t size) : in_(in), end_(in + n), size_(size) { out_.reserve(size); }

    uint32_t bits(int n) {
        while (count_ < n) {
            if (in_ == end_) {
                bad_ = true;
                return 0;
            }
            hold_ |= static_cast<uint64_t>(*in_++) << count_;
            count_ += 8;
        }
        const uint32_t v = static_cast<uint32_t>(hold_ & ((1ull << n) - 1));
        hold_ >>= n;
        count_ -= n;
        return v;
    }
    int symbol(const Codes& c) {
        int code = 0, first = 0, at = 0;
        for (int l = 1; l < 16; ++l) {
            code |= static_cast<int>(bits(1));
            if (bad_) return -1;
            const int n = c.count[l];
            if (code - n < first) return c.symbol[at + code - first];
            at += n;
            first = (first + n) * 2;
            code *= 2;
        }
        return -1;
    }
    bool blocks() {
        for (bool last = false; !last;) {
            last = bits(1) != 0;
            const uint32_t kind = bits(2);
            if (bad_ || kind == 3) return false;
            if (kind == 0) {
                bits(count_ % 8);
                const uint32_t n = bits(16), not_n = bits(16);
                if (bad_ || (n ^ not_n) != 0xFFFF || out_.size() + n > size_) return false;
                for (uint32_t i = 0; i < n; ++i) out_.push_back(static_cast<uint8_t>(bits(8)));
                if (bad_) return false;
                continue;
            }
            uint8_t length[320] = {};
            Codes text, away;
            if (kind == 1) {
                for (int i = 0; i < 288; ++i) length[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
                for (int i = 288; i < 318; ++i) length[i] = 5;
                if (!text.set(length, 288) || !away.set(length + 288, 30)) return false;
            } else {
                static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
                const int texts = static_cast<int>(bits(5)) + 257, aways = static_cast<int>(bits(5)) + 1, n = static_cast<int>(bits(4)) + 4;
                if (bad_ || texts > 286 || aways > 30) return false;
                uint8_t brief[19] = {};
                for (int i = 0; i < n; ++i) brief[order[i]] = static_cast<uint8_t>(bits(3));
                Codes lengths;
                if (bad_ || !lengths.set(brief, 19)) return false;
                for (int i = 0; i < texts + aways;) {
                    const int s = symbol(lengths);
                    if (s < 0) return false;
                    if (s < 16) {
                        length[i++] = static_cast<uint8_t>(s);
                        continue;
                    }
                    if (s == 16 && !i) return false;
                    const uint8_t v = s == 16 ? length[i - 1] : 0;
                    int again = s == 16 ? 3 + static_cast<int>(bits(2)) : s == 17 ? 3 + static_cast<int>(bits(3)) : 11 + static_cast<int>(bits(7));
                    if (bad_ || i + again > texts + aways) return false;
                    while (again--) length[i++] = v;
                }
                if (!text.set(length, texts) || !away.set(length + texts, aways)) return false;
            }
            if (!codes(text, away)) return false;
        }
        return true;
    }
    bool codes(const Codes& text, const Codes& away) {
        static const uint16_t base[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        static const uint8_t more[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
        static const uint16_t awayBase[30] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                                             193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
        for (;;) {
            int s = symbol(text);
            if (s < 0) return false;
            if (s == 256) return true;
            if (s < 256) {
                if (out_.size() == size_) return false;
                out_.push_back(static_cast<uint8_t>(s));
                continue;
            }
            if ((s -= 257) >= 29) return false;
            const size_t n = base[s] + bits(more[s]);
            const int d = symbol(away);
            if (d < 0 || d >= 30) return false;
            const size_t back = awayBase[d] + bits(d < 2 ? 0 : d / 2 - 1);
            if (bad_ || back > out_.size() || out_.size() + n > size_) return false;
            for (size_t i = 0; i < n; ++i) out_.push_back(out_[out_.size() - back]);
        }
    }

    const uint8_t *in_, *end_;
    size_t size_;
    uint64_t hold_ = 0;
    int count_ = 0;
    bool bad_ = false;
    Bytes out_;
};

// ---- the picture formats -----------------------------------------------------------------------------------------

// The tiles of 4 KB put in rows. Each bit of a block's place in its tile is a bit of its x (1, 2, 4...) or, below, of its
// y (16, 32, 64...), 0 being the x of 16; worked out from logos whose picture was known.
inline Bytes untile(const Bytes& in, int blockBytes) {
    static const uint8_t bits8[9] = {1, 16, 32, 2, 4, 64, 8, 128, 0}, bits16[8] = {16, 32, 1, 2, 64, 4, 128, 8};
    const bool wide = blockBytes == 8;  // tiles of 32 x 16 blocks, else 16 x 16
    const int bits = wide ? 9 : 8, across = wide ? 5 : 4, n = kSide / 4;
    Bytes out(in.size());
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            int at = ((y >> 4) * (n >> across) + (x >> across)) << bits;
            for (int b = 0; b < bits; ++b) {
                const int from = wide ? bits8[b] : bits16[b];
                if (!from ? x & 16 : from < 16 ? x & from : y & from >> 4) at |= 1 << b;
            }
            memcpy(&out[static_cast<size_t>(y * n + x) * blockBytes], &in[static_cast<size_t>(at) * blockBytes], blockBytes);
        }
    return out;
}

inline void bc1(const uint8_t* b, uint8_t (*px)[3]) {
    int c[4][3];
    const int raw[2] = {b[0] | b[1] << 8, b[2] | b[3] << 8};
    for (int i = 0; i < 2; ++i) {
        const int r = raw[i] >> 11, g = raw[i] >> 5 & 63, bl = raw[i] & 31;
        c[i][0] = r << 3 | r >> 2;
        c[i][1] = g << 2 | g >> 4;
        c[i][2] = bl << 3 | bl >> 2;
    }
    for (int k = 0; k < 3; ++k) {
        const bool four = raw[0] > raw[1];
        c[2][k] = four ? (2 * c[0][k] + c[1][k]) / 3 : (c[0][k] + c[1][k]) / 2;
        c[3][k] = four ? (c[0][k] + 2 * c[1][k]) / 3 : 0;
    }
    for (int i = 0; i < 16; ++i)
        for (int k = 0; k < 3; ++k) px[i][k] = static_cast<uint8_t>(c[b[4 + i / 4] >> (i % 4 * 2) & 3][k]);
}

// BC7, as Microsoft's description of the format has it. The alpha is read past: logos have none.
inline void bc7(const uint8_t* b, uint8_t (*px)[3]) {
    struct Mode {
        int subsets, partBits, rotBits, selBits, colour, alpha, ownP, sharedP, index, index2;
    };
    static const Mode modes[8] = {{3, 4, 0, 0, 4, 0, 1, 0, 3, 0}, {2, 6, 0, 0, 6, 0, 0, 1, 3, 0}, {3, 6, 0, 0, 5, 0, 0, 0, 2, 0}, {2, 6, 0, 0, 7, 0, 1, 0, 2, 0},
                                  {1, 0, 2, 1, 5, 6, 0, 0, 2, 3}, {1, 0, 2, 0, 7, 8, 0, 0, 2, 2}, {1, 0, 0, 0, 7, 7, 1, 0, 4, 0}, {2, 6, 0, 0, 5, 5, 1, 0, 2, 0}};
    // which of two subsets a pixel is in, a bit each
    static const uint16_t two[64] = {
        0xCCCC, 0x8888, 0xEEEE, 0xECC8, 0xC880, 0xFEEC, 0xFEC8, 0xEC80, 0xC800, 0xFFEC, 0xFE80, 0xE800, 0xFFE8, 0xFF00, 0xFFF0, 0xF000,
        0xF710, 0x008E, 0x7100, 0x08CE, 0x008C, 0x7310, 0x3100, 0x8CCE, 0x088C, 0x3110, 0x6666, 0x366C, 0x17E8, 0x0FF0, 0x718E, 0x399C,
        0xAAAA, 0xF0F0, 0x5A5A, 0x33CC, 0x3C3C, 0x55AA, 0x9696, 0xA55A, 0x73CE, 0x13C8, 0x324C, 0x3BDC, 0x6996, 0xC33C, 0x9966, 0x0660,
        0x0272, 0x04E4, 0x4E40, 0x2720, 0xC936, 0x936C, 0x39C6, 0x639C, 0x9336, 0x9CC6, 0x817E, 0xE718, 0xCCF0, 0x0FCC, 0x7744, 0xEE22};
    // of three, two bits each
    static const uint32_t three[64] = {
        0xAA685050, 0x6A5A5040, 0x5A5A4200, 0x5450A0A8, 0xA5A50000, 0xA0A05050, 0x5555A0A0, 0x5A5A5050, 0xAA550000, 0xAA555500, 0xAAAA5500,
        0x90909090, 0x94949494, 0xA4A4A4A4, 0xA9A59450, 0x2A0A4250, 0xA5945040, 0x0A425054, 0xA5A5A500, 0x55A0A0A0, 0xA8A85454, 0x6A6A4040,
        0xA4A45000, 0x1A1A0500, 0x0050A4A4, 0xAAA59090, 0x14696914, 0x69691400, 0xA08585A0, 0xAA821414, 0x50A4A450, 0x6A5A0200, 0xA9A58000,
        0x5090A0A8, 0xA8A09050, 0x24242424, 0x00AA5500, 0x24924924, 0x24499224, 0x50A50A50, 0x500AA550, 0xAAAA4444, 0x66660000, 0xA5A0A5A0,
        0x50A050A0, 0x69286928, 0x44AAAA44, 0x66666600, 0xAA444444, 0x54A854A8, 0x95809580, 0x96969600, 0xA85454A8, 0x80959580, 0xAA141414,
        0x96960000, 0xAAAA1414, 0xA05050A0, 0xA0A5A5A0, 0x96000000, 0x40804080, 0xA9A8A9A8, 0xAAAAAA44, 0x2A4A5254};
    // the pixel of the second and third subset whose index has a bit less
    static const uint8_t anchor2[64] = {15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2, 8,  2,  2, 8, 8, 15, 2,  8,  2,  2, 8, 8, 2,  2,
                                        15, 15, 6,  8,  2,  8,  15, 15, 2,  8,  2,  2,  2,  15, 15, 6,  6,  2, 6,  8,  15, 15, 2, 2, 15, 15, 15, 15, 15, 2, 2, 15};
    static const uint8_t anchor3a[64] = {3, 3,  15, 15, 8, 3, 15, 15, 8,  8,  6, 6,  6, 5,  3,  3,  3, 3, 8,  15, 3, 3, 6, 10, 5, 8,  8, 6,  8,  5,  15, 15,
                                         8, 15, 3,  5,  6, 10, 8, 15, 15, 3, 15, 5, 15, 15, 15, 15, 3, 15, 5, 5,  5, 8, 5, 10, 5, 10, 8, 13, 15, 12, 3,  3};
    static const uint8_t anchor3b[64] = {15, 8, 8,  3,  15, 15, 3, 8,  15, 15, 15, 15, 15, 15, 15, 8, 15, 8, 15, 3,  15, 8,  15, 8,  3,  15, 6,  10, 15, 15, 10, 8,
                                         15, 3, 15, 10, 10, 8,  9, 10, 6,  15, 8,  15, 3,  6,  6,  8, 15, 3, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 3,  15, 15, 8};
    static const uint8_t weights[5][16] = {{}, {}, {0, 21, 43, 64}, {0, 9, 18, 27, 37, 46, 55, 64}, {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64}};

    int m = 0;
    while (m < 8 && !(b[0] >> m & 1)) ++m;
    if (m == 8) {
        memset(px, 0, 48);
        return;
    }
    const Mode& d = modes[m];
    int at = m + 1;
    const auto take = [&](int n) {
        int v = 0;
        for (int i = 0; i < n; ++i, ++at) v |= (b[at >> 3] >> (at & 7) & 1) << i;
        return v;
    };
    const int part = take(d.partBits), rot = take(d.rotBits), sel = take(d.selBits), ends = d.subsets * 2;
    int e[6][4];
    for (int k = 0; k < 3; ++k)
        for (int i = 0; i < ends; ++i) e[i][k] = take(d.colour);
    for (int i = 0; i < ends; ++i) e[i][3] = d.alpha ? take(d.alpha) : 255;
    int cBits = d.colour, aBits = d.alpha;
    if (d.ownP || d.sharedP) {
        int p[6];
        for (int i = 0; i < ends; ++i) p[i] = d.ownP || i % 2 == 0 ? take(1) : p[i - 1];
        for (int i = 0; i < ends; ++i)
            for (int k = 0; k < (d.alpha ? 4 : 3); ++k) e[i][k] = e[i][k] << 1 | p[i];
        ++cBits;
        if (aBits) ++aBits;
    }
    for (int i = 0; i < ends; ++i)
        for (int k = 0; k < (d.alpha ? 4 : 3); ++k) {
            const int n = k < 3 ? cBits : aBits;
            e[i][k] = e[i][k] << (8 - n) | e[i][k] >> (2 * n - 8);
        }
    int subset[16], first[16], second[16] = {};
    for (int i = 0; i < 16; ++i) subset[i] = d.subsets == 1 ? 0 : d.subsets == 2 ? two[part] >> i & 1 : three[part] >> (2 * i) & 3;
    for (int i = 0; i < 16; ++i) {
        const bool less = i == 0 || (d.subsets == 2 && i == anchor2[part]) || (d.subsets == 3 && (i == anchor3a[part] || i == anchor3b[part]));
        first[i] = take(d.index - less);
    }
    if (d.index2)
        for (int i = 0; i < 16; ++i) second[i] = take(d.index2 - (i == 0));
    for (int i = 0; i < 16; ++i) {
        const int *lo = e[subset[i] * 2], *hi = e[subset[i] * 2 + 1];
        int wc = weights[d.index][first[i]], wa = d.index2 ? weights[d.index2][second[i]] : wc;
        if (sel) std::swap(wc, wa);
        int c[4];
        for (int k = 0; k < 4; ++k) c[k] = (lo[k] * (64 - (k < 3 ? wc : wa)) + hi[k] * (k < 3 ? wc : wa) + 32) >> 6;
        if (rot) std::swap(c[rot - 1], c[3]);
        for (int k = 0; k < 3; ++k) px[i][k] = static_cast<uint8_t>(c[k]);
    }
}

// A piece's bytes as a 256 x 256 picture, 3 bytes a pixel.
inline Bytes picture(const Bytes& piece) {
    const int blockBytes = piece.size() == 32768 ? 8 : 16, n = kSide / 4;
    if (piece.size() != static_cast<size_t>(n) * n * blockBytes) return {};
    const Bytes rows = untile(piece, blockBytes);
    Bytes out(static_cast<size_t>(kSide) * kSide * 3);
    for (int by = 0; by < n; ++by)
        for (int bx = 0; bx < n; ++bx) {
            uint8_t px[16][3];
            (blockBytes == 8 ? bc1 : bc7)(&rows[static_cast<size_t>(by * n + bx) * blockBytes], px);
            for (int i = 0; i < 16; ++i) memcpy(&out[(static_cast<size_t>(by * 4 + i / 4) * kSide + bx * 4 + i % 4) * 3], px[i], 3);
        }
    return out;
}

// How solid each pixel of an icon is, a byte a pixel. An icon is one piece in BC3, white with the shape in its alpha: 64
// or 128 pixels a side, in the same tiles. Empty: it isn't one.
inline Bytes icon(const Bytes& piece, int* side) {
    static const uint8_t bits16[8] = {16, 32, 1, 2, 64, 4, 128, 8};
    const int s = piece.size() == 4096 ? 64 : piece.size() == 16384 ? 128 : 0, n = s / 4;
    if (!s) return {};
    *side = s;
    Bytes out(static_cast<size_t>(s) * s);
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            int at = ((y >> 4) * (n >> 4) + (x >> 4)) << 8;
            for (int b = 0; b < 8; ++b)
                if (bits16[b] < 16 ? x & bits16[b] : y & bits16[b] >> 4) at |= 1 << b;
            const uint8_t* p = &piece[static_cast<size_t>(at) * 16];
            int a[8] = {p[0], p[1]};
            for (int i = 2; i < 8; ++i)
                a[i] = a[0] > a[1] ? ((8 - i) * a[0] + (i - 1) * a[1]) / 7 : i < 6 ? ((6 - i) * a[0] + (i - 1) * a[1]) / 5 : i == 6 ? 0 : 255;
            uint64_t v = 0;
            memcpy(&v, p + 2, 6);
            for (int i = 0; i < 16; ++i) out[static_cast<size_t>(y * 4 + i / 4) * s + x * 4 + i % 4] = static_cast<uint8_t>(a[v >> 3 * i & 7]);
        }
    return out;
}

}  // namespace gametex
