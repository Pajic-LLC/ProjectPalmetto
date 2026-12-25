#pragma once
// Synthetic input snapshots only. Not an actual native device provider.
#include "palmetto/context_controls.hpp"
namespace synthetic_commerce {inline palmetto::PadSample pad{};}
inline palmetto::PadSample sample_palmetto_native_pad() noexcept {return synthetic_commerce::pad;}
