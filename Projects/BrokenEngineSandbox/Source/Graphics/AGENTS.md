# Graphics - Game Camera

Client-only `game::Camera` is the only concrete camera and is `final`.
`engine::CameraBase` (`../../../../Engine/Source/Graphics/CameraBase.h`) owns
everything generic — the display-rate update, matrices, visible-area snapping,
LOD latching, texel-grid references, zoom, jump, shake, sun angle, and the
`engine::gpCamera` global. This layer supplies only game policy.

## Game Policy

- `PullTarget` casts the engine's `FrameInterpolateBase` back to
  `game::FrameInterpolate`, relying on the `GameBase` contract that the concrete
  render interpolate is the game frame type.
- `PullTarget` returns one of the three closed engine target values: the
  canonical menu pose (`CameraTarget::Direct`) for the main menu or an invalid
  client owned entity, the raw focused owned-entity position paired with the
  inherited visual-error offset (`CameraTarget::Tracked`), or
  `CameraTarget::Extrapolate` after the missing-owned-entity diagnostic. The
  Tracked value's flag (`CameraTarget::Tracked`) marks a focus change: a
  different owned entity, leaving the menu, or regaining a valid client owned
  entity. Menu target constants stay game-owned.
- Owned-entity focus (`Camera::PullTarget`) resolves the focused entity
  (`Game::ClientOwnedEntityIdentifier`) into the camera basis
  (`engine::Rebase`), surviving spawn and transfer (`PullTarget` owns the
  per-cell lookup and fallback sequence). Brief lookup failures extrapolate the
  last focus within the engine's bounded window; an absent owned-entity
  identity uses the main-menu pose.
- `PullSubscriptionCenter` gets the focused fleet's live flagship identity from
  `Game::FindLiveFlagshipOwnedEntity`, looks up its interpolated position in
  `renderInterpolates`, falls back to its retained cell-local position across
  transient lookup misses (rebased into `basisCoordinate`), and clears the
  anchor (`ClearSubscriptionAnchor`) when the flagship is missing or changes;
  session reset (`Game::ResetGameState`) and server load
  (`ClientSession::OnServerLoad`) call `ClearSubscriptionAnchor` directly.
- Network reconciliation contributes a decaying camera-target offset only;
  authoritative simulation state is unchanged. Keep this integration consistent
  with `../../../../Documents/Architecture/GameReconciliation.md`.
- The main menu and gameplay keep separate poses: entering or leaving the menu
  stores the live pose for the mode being left (`StorePose`) and applies the one
  for the mode being entered (`ApplyPose`). Gameplay keeps only its zoom. With
  `kbFreeCamera` the menu pose — position in the origin cell and zoom — is
  remembered and saved, and Backspace on the menu resets it to the default;
  without it the menu pose is never stored, so the menu always opens at the
  default.
- `SunAngle` returns the Graphics Sun Angle Override
  (`engine::gSunAngleOverride`) in place of the engine's angle only while the
  Graphics settings screen is up. The raw angle, its reset value, and its pauses
  stay engine-owned.

## See Also

- `../../../../Engine/Source/Graphics/AGENTS.md` - `engine::CameraBase` and
  renderer grids
- Engine Input (`../../../../Engine/Source/Input/AGENTS.md`) - Per-frame scroll
  delta
