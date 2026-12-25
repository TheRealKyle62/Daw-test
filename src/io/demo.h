#pragma once
// The demo session: a minute of original music made in code, so there is always something to play with.
#include "core/model.h"
#include "engine/pcm.h"
namespace daw {
// Fills the pool with generated audio (ids match the session's media) and returns the finished session.
// 24 bars at 96 BPM, so a beat is exactly 30,000 samples and a bar 120,000.
Session makeDemoSession(MediaPool& pool);
} // namespace daw
