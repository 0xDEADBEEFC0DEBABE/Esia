// Extended grapheme boundaries, Unicode 16.0.0, UAX #29 revision 45, section 3.1.
// https://www.unicode.org/reports/tr29/tr29-45.html#Grapheme_Cluster_Boundary_Rules
#pragma once
#include <algorithm>
#include <cstdint>
#include <iterator>

namespace esia::text::detail
{
    // One pass per paragraph. Carry context across font and shaping runs, including missing glyphs.
    class GraphemeState
    {
        enum Kind : std::uint8_t
        {
            Other, CR, LF, Control, Extend, ZWJ, RegionalIndicator, Prepend, SpacingMark, L, V, T, LV, LVT
        };
        enum : unsigned { Consonant = 0x10, IndicExtend = 0x20, Linker = 0x40, Pictographic = 0x80 };

        static unsigned Properties(char32_t cp)
        {
            if ((cp >= 0x20 && cp <= 0x7E) || (cp >= 0x4E00 && cp <= 0x9FFF))
                return Other;
            if (cp >= 0xAC00 && cp <= 0xD7A3)
                return (cp - 0xAC00) % 28 == 0 ? LV : LVT;
            static constexpr std::uint32_t ranges[] = {
#include "unicode/grapheme_data.inc"
            };
            const auto* end = std::upper_bound(std::begin(ranges), std::end(ranges), ((std::uint32_t)cp << 8) | 255u);
            return end[-1] & 255u;   // the first range starts at U+0000
        }

        Kind prev_ = Control;   // GB1, start of text
        bool oddRI_ = false;
        bool consonant_ = false, linked_ = false;
        bool pictograph_ = false, emojiJoiner_ = false;

        bool Boundary(Kind cur, unsigned props) const
        {
            if (prev_ == Other && cur == Other && !(props & (Consonant | Pictographic)))
                return true;
            if (prev_ == CR && cur == LF)
                return false;
            if ((prev_ >= CR && prev_ <= Control) || (cur >= CR && cur <= Control))
                return true;   // GB3..5
            if ((prev_ == L && (cur == L || cur == V || cur == LV || cur == LVT)) ||
                ((prev_ == LV || prev_ == V) && (cur == V || cur == T)) ||
                ((prev_ == LVT || prev_ == T) && cur == T))
                return false;   // GB6..8, Hangul
            if (cur == Extend || cur == ZWJ || cur == SpacingMark || prev_ == Prepend)
                return false;   // GB9..9b
            if (linked_ && (props & Consonant))
                return false;   // GB9c, Indic consonants connected by at least one linker
            if (emojiJoiner_ && (props & Pictographic))
                return false;   // GB11, Extended_Pictographic Extend* ZWJ before a pictograph
            return !(oddRI_ && cur == RegionalIndicator);   // GB12/13, then GB999
        }

    public:
        bool BreakBefore(char32_t cp)
        {
            const unsigned props = Properties(cp);
            const Kind cur = (Kind)(props & 15u);
            const bool boundary = Boundary(cur, props);
            oddRI_ = cur == RegionalIndicator && !oddRI_;
            emojiJoiner_ = pictograph_ && cur == ZWJ;
            pictograph_ = (props & Pictographic) || (pictograph_ && cur == Extend);
            if (props & Linker)
                linked_ = consonant_;
            else if (!(props & IndicExtend))
            {
                consonant_ = (props & Consonant) != 0;
                linked_ = false;
            }
            prev_ = cur;
            return boundary;
        }
    };
}
