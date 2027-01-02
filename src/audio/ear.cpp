#include "audio/ear.h"

#include <algorithm>
#include <cmath>

namespace audio {

namespace {

constexpr float kOpen = 20000.0f;
constexpr float kRoomSend = 0.30f;              // quanto do som de dentro da base volta das paredes

float mix_hz(float from, float to, float t) { return from*std::pow(to/from, std::clamp(t, 0.0f, 1.0f)); }

}  // namespace

float loudness(float distance, Reach reach) {
    if (distance >= reach.far_m) return 0.0f;
    if (distance <= reach.near_m) return 1.0f;
    const float edge = 1.0f - (distance - reach.near_m)/(reach.far_m - reach.near_m);
    return reach.near_m/distance*std::min(1.0f, edge*2.5f);     // cai como no ar livre e some sem degrau no limite
}

float pan_of(const Ear& ear, float x, float z, float near_m) {
    const float dx = x - ear.x, dz = z - ear.z, distance = std::sqrt(dx*dx + dz*dz);
    if (distance < 0.05f) return 0.0f;
    const float side = (dx*ear.right_x + dz*ear.right_z)/distance;
    return side*std::min(1.0f, distance/std::max(near_m, 0.5f));    // colado no jogador, o som esta' em volta dele
}

Shape hear(const Ear& ear, float x, float y, float z, Reach reach, bool outside, float gain, float pitch) {
    const float dx = x - ear.x, dy = y - ear.y, dz = z - ear.z;
    const float distance = std::sqrt(dx*dx + dy*dy + dz*dz);
    float level = gain*loudness(distance, reach);
    float cutoff = mix_hz(kOpen, 2600.0f, (distance - reach.near_m)/(reach.far_m - reach.near_m));
    if (outside) cutoff = std::min(cutoff, mix_hz(kThinAirCutoff, kOpen, ear.air));
    if (outside && ear.indoors) {
        cutoff = std::min(cutoff, kWallCutoff);
        level *= kWallGain;
    }
    if (ear.underwater) {
        cutoff = std::min(cutoff, kWaterCutoff);
        level *= kWaterGain;
    }
    // O lado oposto nunca emudece: a cabeca deixa passar um pouco.
    const float angle = (0.5f + 0.4f*pan_of(ear, x, z, reach.near_m))*1.57079633f;
    Shape shape;
    shape.left = level*1.41421356f*std::cos(angle);
    shape.right = level*1.41421356f*std::sin(angle);
    shape.pitch = pitch;
    shape.cutoff = cutoff;
    shape.room = ear.indoors && !outside ? kRoomSend : 0.0f;
    return shape;
}

Shape hear_self(const Ear& ear, float gain, float pitch) {
    Shape shape;
    shape.left = shape.right = gain*(ear.underwater ? kWaterGain : 1.0f);
    shape.pitch = pitch;
    shape.cutoff = ear.underwater ? kWaterCutoff*2.0f : kOpen;
    shape.room = ear.indoors ? kRoomSend : 0.0f;
    return shape;
}

}  // namespace audio
