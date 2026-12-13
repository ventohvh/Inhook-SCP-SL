#pragma once
#include <algorithm>
#include <cmath>

// Recovered layout arithmetic, not coordinates estimated from a screenshot.
// Native addresses refer to nl.bin loaded at 0x412A0000.
namespace recovered_layout {
inline constexpr float WindowWidth = 835.f; // style +0x694, ctor 0x41C69840
inline constexpr float WindowMinimumHeight = 500.f; // style +0x698
inline constexpr float SidebarRowHeight = 30.f; // 0x4160B81D -> 0x4205A620
inline constexpr float SidebarRowSpacing = 5.f; // 0x420A4810 style override
inline constexpr float SidebarHeadingFont = 14.f; // native font slot 11
inline constexpr float SidebarSectionGap = 15.f; // 0x4160B884 -> 0x4206CE24
inline constexpr float SidebarLogoHorizontalPadding = 15.f; // style +0xC8
inline constexpr float SidebarOuterPadding = 20.f; // 0x420A47F0
inline constexpr float CardHeadingFont = 12.f; // 0x41C76225 pushes font slot 4
inline constexpr float CardHeadingIndent = 15.f; // 0x41C7614C, style.Scale * 15
inline constexpr float CardHeadingSpacing = 7.f; // 0x41C762A9 -> 0x4206FCB8
inline constexpr float CardRounding = 7.5f; // 0x41C76973: FrameRounding(5)*1.5

// 0x41C5AB60 rounds the measured advance with int(width + .95f).
// Pass an unrounded native-font-slot-6 measurement at 30*scale pixels.
inline float SidebarWidth(float logoTextAdvance, float scale = 1.f) {
    return std::floor(logoTextAdvance + .95f) + 2.f * SidebarLogoHorizontalPadding * scale;
}

// 0x4160B570: root categories and visible page children determine the height.
// The native param_1=true branch reserves one extra row before favorites.
inline float SidebarTargetHeight(unsigned sectionCount, unsigned visiblePageCount,
                                 bool reserveExtraRow, unsigned favorites = 0,
                                 float scale = 1.f) {
    float rows = float(visiblePageCount) * (SidebarRowHeight + SidebarRowSpacing);
    if (reserveExtraRow && visiblePageCount != 0) rows += SidebarRowHeight + SidebarRowSpacing;
    const float headings = float(sectionCount) * (SidebarHeadingFont + SidebarRowSpacing);
    const float gaps = sectionCount ? float(sectionCount - 1) * SidebarSectionGap : 0.f;
    float content = 2.f * SidebarOuterPadding + headings + rows + gaps;
    if (!reserveExtraRow && favorites) {
        content += float(std::min(favorites, 3u)) * (SidebarRowHeight + SidebarRowSpacing);
        content += SidebarSectionGap + SidebarHeadingFont + SidebarRowSpacing;
    }
    // Two footer offsets, logo, reserved footer row, bottom padding, trailing spacing.
    const float chrome = 2.f * (20.f + 1.f - 8.5f) + 30.f + 37.f + 20.f - 5.f;
    return (content + chrome) * scale;
}

inline float WindowTargetHeight(unsigned favorites = 0, float scale = 1.f) {
    return std::max(SidebarTargetHeight(3, 9, true, 0, scale),
                    SidebarTargetHeight(3, 9, false, favorites, scale));
}
} // namespace recovered_layout
