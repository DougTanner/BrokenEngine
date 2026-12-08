# Add a Collection Worker

The variant, wiring, version, and verification steps, and the judgment rules the
runner applies. The purpose and the triggers live in
[`../SKILL.md`](../SKILL.md).

## Steps

### Choose the variant

1. Read the applicable root, Frame, and Collections `AGENTS.md` files. Done when
   each of those has been read.
2. Decide ownership and reachability before choosing files:
   - game-owned and server-visible;
   - game-owned, whole-file client-only;
   - engine-owned and server-visible;
   - engine-owned, whole-file client-only;
   - shared layout with additional client-owned objects.

   Done when one of those five is chosen.
3. Read every file listed for the selected exemplar:

   | Requested variant | Live exemplar files and symbols | Pattern to preserve |
   |---|---|---|
   | Shared-only game collection struct | `Projects/BrokenEngineSandbox/Source/Frame/Collections/Blasters/Blasters.h`: `BlastersPostRender`; sibling `.cpp` files | `SharedMembers()` plus `Members()` returning it, so a later client-only field cannot silently join the CRC; no special frame dispatch |
   | Shared game state plus client-owned state | `Projects/BrokenEngineSandbox/Source/Frame/Collections/Missiles/Missiles.h`: both structs; `Missiles.cpp`: `ClientInitialize`, `ClientInitializeAll`, `Transfer`; `MissilesUpdate.cpp` | guarded `ClientMembers()`, client `tuple_cat`, hydration, `OwnedHandles()` on both structs, transfer payload |
   | Game-owned whole-file client-only collection | `Projects/BrokenEngineSandbox/Source/Frame/Collections/Wrecks/Wrecks.h`: both structs; `Wrecks.cpp`; game `Frame.h`, `Frame.cpp`, `FrameCollections.h` | outer `BT_CLIENT` guard, `Members()` only, guarded `Frame.h` members and constructors, build-local tuple entries only (absent from `GameServerInterpolateCollections()`/`GameServerPostRenderCollections()`), no `kiVersion` |
   | Server-visible engine collection | `Engine/Source/Frame/Collections/Pushers/Pushers.h`: both structs; sibling `.cpp` files; `Engine/Source/Frame/FrameBase.h` | direct FrameBase storage, server tuple registration, index helpers, per-struct `kiVersion` declarations folded through server tuple registration |
   | Owner-synchronized whole-file client-only collection | `Engine/Source/Frame/Collections/Sounds/Sounds.h`: both structs; sibling `.cpp` files; `FrameBase.h` | outer `BT_CLIENT` guard, `Members()` only, owner `Sync`/Add, owner releases the row through its `OwnedHandles()` or `ReleaseIndexableElementAndClearHandle`, custom client-only identity only when required |
   | Controller-driven fire-and-forget client-only collection | `Engine/Source/Frame/Collections/Puffs/Puffs.h`: both structs; `Puffs.cpp`, `PuffsUpdate.cpp`, `PuffsRender.cpp`; `FrameBase.h` | `Members()` only, controller metadata copy, paired Add/Destroy, no owner handle or persisted version |

   Done when every listed file has been read.
4. Inspect that exemplar's frame registration, project membership, and harness
   query exposure. Done when each of those three surfaces has been inspected.
5. Stop and report the stale guidance instead of substituting another pattern
   silently if the named symbols no longer demonstrate the stated variant. Done
   when the named symbols are confirmed to demonstrate the variant or the stale
   guidance is reported.

### Write the pair

6. Explicitly invoke `add-collection-member`
   (`../../add-collection-member/SKILL.md`) for each new SOA `* __restrict`
   column and complete its layout checklist.

   - This skill owns collection-level wiring; that skill owns every column.

   Done when every new column has completed that checklist.
7. Use the tuple shape that matches reachability:
   - Shared-only game: define `SharedMembers()` and return it from `Members()`.
   - Shared/client split: define guarded `ClientMembers()`; client `Members()`
     returns `std::tuple_cat(SharedMembers(), ClientMembers())`, while server
     `Members()` returns `SharedMembers()`.
   - Server-visible engine collections whose whole layout is shared may expose
     `Members()` only; shared CRC/read helpers fall back to it.
   - Pure client-only collections expose `Members()` only and guard the entire
     header and implementation.

   Done when the pair's accessors match the reachability case chosen in step 2.
8. Create Interpolate/PostRender structs and their implementation files beside
   the chosen exemplar.

   - Give the PostRender the standard `pLifecycleFlags` column, and declare
     `OwnedHandles()` on each struct holding handles to rows it owns, per the
     row-lifecycle bullet of `Engine/Source/Frame/Collections/AGENTS.md`
     `## Core Contract`.

   Done when both structs and their implementation files are in place, the
   PostRender carries `pLifecycleFlags`, and every owning struct declares
   `OwnedHandles()`.
9. Give the mandatory `Update` its generic dispatch signature. Done when
   `Update` uses that signature and no no-op hook boilerplate was added.
10. Declare `extern template struct Collection<...>` for both structs and
    explicitly instantiate both in one implementation file. Done when both
    declarations and both explicit instantiations are in place.

### Register and version

11. For a game-owned pair:
    - Add forward declarations and paired `std::unique_ptr` members to game
      `Frame.h`.
    - Construct both pointers in the matching `Frame.cpp` constructors.
    - Include the header and add both objects to `GameInterpolateCollections()`
      and `GamePostRenderCollections()` in `FrameCollections.h`.
    - For server-visible state, also add both objects to
      `GameServerInterpolateCollections()` and
      `GameServerPostRenderCollections()`. For pure client-only state, guard
      the forward declarations, members, constructions, include, and tuple
      entries with `BT_CLIENT` and omit it from those two server tuples.
    - Preserve producer-before-consumer tuple order. A collection that produces
      state consumed later in the same phase must precede that consumer.

    Done when each of those five is in place.
12. For an engine-owned pair:
    - Include the header in `Engine/Source/Frame/FrameBase.h`.
    - Add direct members to both FrameBase structs, entries at matching
      positions in both `Collections()` tuples, and update both
      `kiCollectionCount` values.
    - For server-visible state, also add both structs to the corresponding
      `ServerCollections()` tuples. For pure client-only state, guard include,
      members, tuple entries, and client counts with `BT_CLIENT` and omit it
      from `ServerCollections()`.
    - Preserve producer-before-consumer order in both tuples.

    Done when each of those four is in place.
13. Define `static constexpr int64_t kiVersion` on both structs for every
    server-visible game or engine pair.

    - `game::Frame::kiVersion` folds the versions of every collection in the
      game `GameServerInterpolateTypes`/`GameServerPostRenderTypes` lists and
      the engine `ServerCollections()` lists, so the registration in step 11
      or 12 adds both terms; add none by hand.

    Done when both declarations exist, or the pair is client-only and declares
    none.

### Settle and verify

14. Settle transfer and hydration, the first of the two decisions the
    collection-layout auditor cannot make. It checks tuple membership, subset
    and guard relations (step 17); it cannot reach these
    two decisions, so settle them before finishing:

    - [ ] Transferable state has matching send and receive wiring; the source
      row's owned rows leave with it through its `OwnedHandles()` (step 8), and
      destination objects are recreated. Shared collections with client-owned
      objects initialize them at local spawn and after server state arrives
      (`ClientInitialize`/`ClientInitializeAll` pattern), adding the
      `ClientInitializeAll` call to
      `ClientSession::HydrateReceivedFullState` in
      `/Projects/BrokenEngineSandbox/Source/Network/Client/ClientSession.cpp`.

    Done when that box holds.
15. Settle the harness exposure decision, the second decision that auditor
    cannot reach:

    - [ ] Inspect
      `Projects/BrokenEngineSandbox/Source/Agent/AgentCommandsServerQueries.cpp`
      for server-visible state.
      - If scenarios need it, add the include, `Extract*`, `query_frame` count,
        `query_collection` arm, and allowed-name error text.
      - If not, record the deliberate exclusion. Pure client-only collections
        have no server query.
    - [ ] For a server-visible collection, add the `FrameCollection`
      specialization and column list the server build demands, per the
      `edit_frame` rule in
      [`Projects/BrokenEngineSandbox/Source/Agent/AGENTS.md`](../../../../Projects/BrokenEngineSandbox/Source/Agent/AGENTS.md)
      `## Contracts`.

    Done when both boxes hold.
16. Resolve every cited path and symbol against the final tree. Done when each
    resolves.
17. Run the collection-layout auditor from the repository root and clear every
    violation:

    ```powershell
    pwsh -NoProfile -NonInteractive -File .agents/scripts/Invoke-CollectionLayoutCheck.ps1
    ```

    Sweeps, shell-specific invocation, exit codes, truncation, JSON shape, and
    the blocking rule:
    [`../../../references/collection-layout-auditor.md`](../../../references/collection-layout-auditor.md).
    Done when the run reports no violation.
18. Return an exact `Build required` request naming every affected client/server
    target and that target's configuration/platform inline; when the field would
    push the handoff past the shared character cap, only the per-`.cpp` selected
    project-member path and each changed header's consuming targets move with
    the overflow, on the shared form's terms, and the request stays executable
    without rediscovery wherever that detail sits. Main schedules `/compile`
    after the C++ and project-membership stages are complete. Done when every
    affected target is present in that request.
19. Return each runtime-observable acceptance criterion as an exact runtime
    request naming the setup, action, observation, and required evidence. Main
    schedules `/agent-harness` at the owning verification stage. Done when all
    required runtime acceptance is present in the handoff, or none is required.

## Rules

- Follow the live exemplar closest to the requested ownership model; do not
  synthesize a collection from a generic full-header template.
- Keep client-only pointers out of `SharedMembers()`. Keep `SharedMembers()` a
  subset of `Members()` and any `SharedCrcMembers()` a subset of
  `SharedMembers()`.
- Register server-visible state in both tuple sets (steps 11 and 12); what
  each set drives is owned by
  [`Projects/BrokenEngineSandbox/Source/Frame/AGENTS.md`](../../../../Projects/BrokenEngineSandbox/Source/Frame/AGENTS.md)
  `## Invariants` for game tuples and
  [`Engine/Source/Frame/AGENTS.md`](../../../../Engine/Source/Frame/AGENTS.md)
  `## Collection and Serialization Invariants` for `ServerCollections()`.
- Pure client-only collections do not alter persisted shared layout and do not
  contribute version terms. Sounds and Puffs are the live engine examples;
  Wrecks is the game example.
- Use `CollectionFlags::kIdToIndex` only when external owners need a stable
  handle. Add rows with `AddIndexableElement`, which maintains the map. Call
  `DestroyElement` only as the `DestroyElement()` bullet of
  `Engine/Source/Frame/Collections/AGENTS.md`
  `## Identity, Serialization, and CRC` allows; remove any other row by
  releasing it from its owner or marking it with `engine::MarkDestroy`, as that
  file's `## Core Contract` row-lifecycle bullet directs. Manual identity
  wiring is conditional on a real alternate ID source or lifecycle, such as
  Sounds' client-only UUID stream, not on the flag itself.
- Optional hooks merged into the surrounding phase need no no-op boilerplate:
  absent hooks or hooks that cannot be called skip silently, while `Update` and
  direct/manual calls remain compile-checked.

### Framework references

Consult as needed, each owning one topic:

- `Engine/Source/Frame/Collections/Collection.h` — shared-member fallbacks,
  serialization/CRC, and indexable helpers
- `Engine/Source/Frame/Collections/AGENTS.md` — generic SOA invariants
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/AGENTS.md` — game
  lifecycle invariants
- `Engine/Source/Frame/AGENTS.md` — tuple ordering and frame serialization
