#pragma once
#include <juce_graphics/juce_graphics.h>

namespace ts9::colours
{
inline const juce::Colour background     { 0xff15171a };
inline const juce::Colour panel          { 0xff1c1f23 };
inline const juce::Colour stripPanel     { 0xff1a1d21 };
inline const juce::Colour headerBg       { 0xff20242a };
inline const juce::Colour headerSelected { 0xff3b5470 };   // the selected track: clearly lighter and bluer than the others
inline const juce::Colour lane           { 0xff191b1f };
inline const juce::Colour laneSelected   { 0xff27303b };
inline const juce::Colour takeHeader     { 0xff30363f };   // the Takes block: lighter than the track
inline const juce::Colour takeLane       { 0xff272c33 };
inline const juce::Colour grid           { 0xff2a2e35 };
inline const juce::Colour border         { 0xff30343b };
inline const juce::Colour text           { 0xffe6e9ee };
inline const juce::Colour mutedText      { 0xff9aa1ab };
inline const juce::Colour accent         { 0xffe8a23a };
inline const juce::Colour record         { 0xffc93a3f };
inline const juce::Colour mute           { 0xff2f6bc4 };
inline const juce::Colour solo           { 0xffe8c13a };
inline const juce::Colour monitor        { 0xff3f9e6b };
// Every second track lane gets a hint of yellow (the Solo yellow) so the tracks are easy to tell apart.
inline const juce::Colour laneAlt         = lane.interpolatedWith (solo, 0.05f);
inline const juce::Colour laneAltSelected = laneSelected.interpolatedWith (solo, 0.05f);
inline const juce::Colour playhead       { 0xfff2f4f7 };
inline const juce::Colour clip           { 0xff2b4a5f };
inline const juce::Colour clipBorder     { 0xff4f86a8 };
inline const juce::Colour waveform       { 0xffbcd9ec };
inline const juce::Colour clipSelected   { 0xff3a6a8a };
inline const juce::Colour clipBorderSelected { 0xffe8a23a };
inline const juce::Colour clipLocked         { 0xff5a2a2e };   // a locked clip: a red shade
inline const juce::Colour clipLockedSelected { 0xff7a3338 };
inline const juce::Colour clipBorderLocked   { 0xffb04a50 };
} // namespace ts9::colours
