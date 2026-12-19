#ifndef MISSION_MOTION_CLASSIFIER_H
#define MISSION_MOTION_CLASSIFIER_H

#include "MissionConfig.h"
#include "MissionTypes.h"

// Turns accepted wheel output into what the child is doing: forward, backward, turning, or resting.
// Wheel sign convention as the motion gate: positive = forward; the right wheel faster = turning left.

namespace mission
{
enum class Motion : uint8_t { REST, FORWARD, BACKWARD, LEFT, RIGHT, OTHER };

inline int16_t absOut(int16_t v) { return v < 0 ? (int16_t)-v : v; }

inline Motion classifyMotion(int16_t left, int16_t right)
{
    if (absOut(left) <= cfg::REST_MAX_OUT && absOut(right) <= cfg::REST_MAX_OUT)
        return Motion::REST;
    const int avg = ((int)left + (int)right) / 2;
    const int diff = (int)right - (int)left;
    const int aAvg = avg < 0 ? -avg : avg;
    const int aDiff = diff < 0 ? -diff : diff;
    if (aAvg >= cfg::ACTION_MIN_OUT && aDiff < aAvg)
        return avg > 0 ? Motion::FORWARD : Motion::BACKWARD;
    const int fastest = absOut(left) > absOut(right) ? absOut(left) : absOut(right);
    if (aDiff >= cfg::ACTION_MIN_OUT && fastest >= cfg::ACTION_MIN_OUT)
        return diff > 0 ? Motion::LEFT : Motion::RIGHT;
    return Motion::OTHER;
}

// Turning on the spot: the wheels run in opposite directions, both hard enough.
inline bool isSpotTurn(int16_t left, int16_t right)
{
    return ((left > 0 && right < 0) || (left < 0 && right > 0)) && absOut(left) >= cfg::ACTION_MIN_OUT &&
           absOut(right) >= cfg::ACTION_MIN_OUT;
}
} // namespace mission

#endif // MISSION_MOTION_CLASSIFIER_H
