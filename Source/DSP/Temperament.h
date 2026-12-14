#pragma once

// How the tuner sets the twelve notes of the octave: each temperament is the
// cents each pitch class stands from equal temperament, with a at 0, so the
// Pitch control means a1 in every one of them. A mutation or mixture pipe is
// tuned pure to its own key's note, as a tuner tunes it, so the temperament
// moves a whole key, never one rank of it.
//
// Werckmeister III (Andreas Werckmeister, Musicalische Temperatur, 1691) and
// Kirnberger III (Johann Philipp Kirnberger, 1779) are the two usually set on
// organs for Bach; Vallotti spreads the comma over six fifths; quarter-comma
// meantone is the tuning of the organs before him, with eight pure thirds
// and a wolf between g sharp and e flat.

#include "ProtocodusDSP/Control/Temperament.h"

#include <array>

namespace oregana {

using Temperament = protocodus::dsp::control::TemperamentSpec;

inline constexpr std::array<Temperament, 5> kTemperaments { {
    protocodus::dsp::control::GetHistoricalTemperament(protocodus::dsp::control::HistoricalTemperament::Equal),
    protocodus::dsp::control::GetHistoricalTemperament(protocodus::dsp::control::HistoricalTemperament::WerckmeisterIII),
    protocodus::dsp::control::GetHistoricalTemperament(protocodus::dsp::control::HistoricalTemperament::KirnbergerIII),
    protocodus::dsp::control::GetHistoricalTemperament(protocodus::dsp::control::HistoricalTemperament::Vallotti),
    { "Meantone",
      protocodus::dsp::control::GetHistoricalTemperament(protocodus::dsp::control::HistoricalTemperament::QuarterCommaMeantone).cents },
} };

} // namespace oregana
