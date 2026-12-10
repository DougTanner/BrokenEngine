#pragma once

#include "Frame/Alignments.h"

namespace game
{

// Arrival grace period: arriving entities are skipped in targeting/behavior scans (not collision)
inline constexpr std::chrono::duration<float> kArrivalGracePeriod(1.0f);

inline constexpr float kfFighterBeamDamage = kfBlasterDamage;
inline constexpr std::chrono::duration<float> kMissileLifetime(10.0f);

namespace CollisionCategory
{

inline constexpr uint16_t kuiBlaster    = 0x0001;
inline constexpr uint16_t kuiFighter    = 0x0002;
inline constexpr uint16_t kuiOmni       = 0x0004;
inline constexpr uint16_t kuiBattleship = 0x0008;
inline constexpr uint16_t kuiMissile    = 0x0010;

inline constexpr uint16_t kuiShips = kuiFighter | kuiOmni | kuiBattleship;

} // namespace CollisionCategory

namespace CollidesWith
{

// Alignment filters same-team collisions.
inline constexpr uint16_t kuiBlaster = CollisionCategory::kuiShips;

inline constexpr uint16_t kuiMissile = CollisionCategory::kuiShips;

inline constexpr uint16_t kuiFighter = CollisionCategory::kuiBlaster | CollisionCategory::kuiMissile;

inline constexpr uint16_t kuiOmni = CollisionCategory::kuiBlaster | CollisionCategory::kuiMissile;

inline constexpr uint16_t kuiBattleship = CollisionCategory::kuiBlaster | CollisionCategory::kuiMissile;

} // namespace CollidesWith

// engine::AreaDamage categories of a missile blast, tagged by the side that fired it. They share no space with
// CollisionCategory: only the missile explosion registers a blast.

namespace BlastCategory
{

inline constexpr uint16_t kuiFleetFired  = 0x0001;
inline constexpr uint16_t kuiRandomFired = 0x0002;

} // namespace BlastCategory

inline constexpr uint16_t FiredBlastCategory(engine::AlignmentIdentifier alignment, engine::AlignmentIdentifier fleetAlignment)
{
	return alignment == fleetAlignment ? BlastCategory::kuiFleetFired : BlastCategory::kuiRandomFired;
}

// A blast hurts only the side opposing the one that fired it.
inline constexpr uint16_t OpposingBlastCategory(engine::AlignmentIdentifier alignment, engine::AlignmentIdentifier fleetAlignment)
{
	return alignment == fleetAlignment ? BlastCategory::kuiRandomFired : BlastCategory::kuiFleetFired;
}

} // namespace game
