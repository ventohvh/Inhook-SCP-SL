#pragma once
// Read from the original binary's font setup and ImGuiStyle constructor.
// Font setup: 0x41C4E4B0. Style constructor: 0x41C69840.
namespace original_metrics {
inline constexpr float BodyFont=16.f;
inline constexpr float HeadingFont=14.f;
// 0x41C760D0 temporarily pushes native font slot 4 for card captions.
inline constexpr float CardHeadingFont=12.f;
inline constexpr float LogoFont=30.f;
inline constexpr float WindowWidth=835.f;
// 0x4160B570 evaluated with the recovered tree gives 549 / 584 pixels.
// 0x4160CE30 takes their maximum; favorites can increase the target height.
// The style's separate 586-pixel value at +0x6A0 is not the default height.
inline constexpr float WindowHeight=584.f;
inline constexpr float WindowRounding=8.f;
inline constexpr float FrameRounding=5.f;
inline constexpr float PopupRounding=6.f;
inline constexpr float HorizontalPadding=15.f;
inline constexpr float VerticalPadding=20.f;
inline constexpr float AnimationRate=20.f;
}
