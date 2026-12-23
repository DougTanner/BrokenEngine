# Water Shaders - Precision-Stable Ocean Rendering

Water renders a visible-area ocean grid whose fragment stage combines depth
color, sampled normals, reflections, lighting, shadows, and smoke. Quality-tier
compute and vertex behavior belongs to
[Geometry and Shore Contracts](#geometry-and-shore-contracts), and
command-buffer recording belongs to
[CommandBufferManager](../../../Source/Graphics/Managers/AGENTS.md#commandbuffermanager).

## Geometry and Shore Contracts

- Active LOD grid dimensions must match both displacement textures. Water-mesh
  recreation recreates the grid and textures together.
- Water quality selects wave bands without changing their tuned counts: Low
  issues no compute work and keeps the vertex stage flat without sampling
  displacement textures; above Low, `WaterDisplacement.comp` runs the
  low-frequency Gerstner band and shore-directed beach waves (`WaterBeach.h`,
  consuming composite elevation B/A per
  [Terrain Elevation Contract](../Terrain/AGENTS.md#elevation-contract)) to
  write `displacementImage` and `normalImage`
  (`shaders::kVkFormatWaterDisplacement` in `ShaderLayoutsBase.h`), and
  `WaterFftActiveCascadeCount` selects which cascades of the medium-frequency
  FFT band are recorded, with presets applied by `ApplyWaterLevel`.
  `WaterDisplacement.comp` owns the beach-to-open-ocean handoff, beach normal
  stencil, the beach slide, and the shore taper; surf-zone foam compression
  belongs to [Retained Foam](#retained-foam).
  `fWaterBeachSteepness` bounds only the slope the slide's component phase
  gradients contribute; the position-varying component weights add slope it
  does not bound (`EvaluateBeachDisplacement` owns the per-component horizontal
  amplitude). The slide fades to zero at the mesh border ring, so the beach
  slide never pulls the border inward (the low-frequency Gerstner and
  medium-frequency FFT bands still move it).
  `Water.vert` owns only the dry-land gate and the multi-band displacement
  fetch gate.
- Low-frequency Gerstner amplitudes come directly from the base values in
  `MainLayout.pf4LowWavesTwo[i].y`; displacement applies no depth-based
  Green's-law shoaling multiplier.
- The low-frequency Gerstner band's final weight (`ComputeLowWaveWeight` in
  `WaterBeach.h`, which `WaterDisplacement.comp` and, inside the visible-area
  elevation crop, `WaterFoam.comp` both call) scales both its displacement and
  its foam compression. Water outside the beach-wave shore area
  (`BeachShoreAreaWeight` in `WaterBeach.h`, zero where the offshore fade or
  crop weight is zero) keeps full low-wave weight whether or not beach waves are
  enabled; inside it, the depth break curve set by `Water Break Start Depth`,
  `Water Break End Depth`, and `Water Break Blend Curve` governs
  (`ComputeBreakWeight`), becoming a hard step at End Depth when Start Depth is
  at or beyond End Depth.
- The medium-frequency FFT band starts at weight `1` across the ocean and is
  multiplied by one smooth shore envelope (`fMediumWeight`) that reaches zero
  as depth approaches zero over physical depth
  `[0, Water Medium Shore Softness]` (`0` bypasses the envelope). The two shore
  weights are independent, neither reads beach amplitude, and beach
  displacement is added separately; [Retained Foam](#retained-foam) owns the
  visual camera fade. The shallow-reef wave response fades over composite
  (undersea-compressed) depth, independent of the break depths, and the
  combined beach envelope is capped at the waterline fade
  (`kfBeachReefDepthMeters` and `EvaluateBeachCrest` in `WaterBeach.h` own the
  ramp and envelope). Both weights remain bounded. After those band weights,
  `WaterDisplacement.comp` tapers toward the shore at the undisplaced position
  over `Water Terrain Height` (`ShoreTaper`): the summed Z of every band,
  followed by a trough clamp against the terrain elevation, and each beach
  normal stencil tap's Z at that tap's own elevation, so the beach normal
  follows the tapered beach height but not the trough clamp, which applies
  only to the summed Z. The surf foam crest stays untapered. Dry land stays
  flat, and `Water.frag` discards where `fWaterDepth <= 0` while driving depth
  color, specular, and alpha from `fWaterDepth`; the alpha also feathers foam
  opacity by that depth across the thin waterline edge.
- Compute accumulates tangent and bitangent derivatives and uses their cross
  product for the wave normal. Do not replace that full cross-product form with
  the simplified first-order normal: as a band's summed steepness x frequency x
  amplitude approaches 1 — the point where Gerstner waves start folding over on
  themselves — the simplified normal drifts away from the true one and
  eventually tilts the wrong way, while the cross product stays correct.
- `WaterDisplacement.comp` writes the unblended combined beach and low-wave
  Gerstner unit normal; `Water.frag` applies the flat-normal dampener
  (`fWaterWaveNormalBlend`) once to that base normal, blends flat-space
  normal-map and per-pixel FFT detail normals, and tilts the blended detail
  normal onto the damped base normal with RNM (`TiltNormal`). Do not damp that
  normal in the compute or vertex stage.
- The `shaders::kiWaterFftCascadeCount`-cascade FFT pipeline
  (`WaterFftSpectrum.comp`, `WaterFftTimeStep.comp`, `WaterFftInverse.comp`,
  `WaterFftMerge.comp`) evaluates H0 spectra only when dirty, time-evolves the
  Hermitian spectrum, runs horizontal and vertical Stockham radix-2 IFFTs, and
  merges displacement and derivatives into mipmapped per-cascade outputs. All
  four compute shaders query each cascade's power-of-two resolution (up to
  `shaders::kiWaterFftMaxSize`) from their bound storage image via `imageSize`;
  `WaterFftInverse.comp` keeps a `kiWaterFftMaxSize`-thread workgroup so every
  invocation reaches every `barrier()` while `bActive` gates lane work.
  `WaterFftSpectrum.comp` relies on CPU-clamped
  `MainLayout.fWaterFftDirectionalSpread` (`PopulateWaterFft` in
  `WaterFftUniforms.cpp`). The two shader-side FFT sampling gates are distinct:
  `WaterDisplacement.comp` displacement sampling requires positive
  `MainLayout.fWaterMediumAmplitudeScale` and shore medium weight, and
  `Water.frag` per-pixel normal reconstruction requires positive
  `fWaterMediumAmplitudeScale` and `fWaterMediumNormalBlend`; both loops skip
  inactive cascades dynamically uniformly via
  `MainLayout.pfWaterFftCascadeWeight` (`ShaderMainLayout.h`). CPU indirect
  compute dispatch and zero-fade publication belong to
  [Render Precision and History](../../../Source/Graphics/Render/AGENTS.md#precision-and-history).

## Retained Foam

- Foam is bounded coverage in fixed world-space tiles
  ([Render Area Roles](../../../Source/Graphics/Render/AGENTS.md#area-roles)).
  `WaterFoam.comp` evaluates each tile texel's source at its own position
  relative to `fWaterOriginX/Y`: it sums the low-wave compression terms from
  `MainLayout.pf4LowWavesOne`, whose coefficient carries a tile-texel Nyquist
  weight instead of the mesh-quad filter or the camera-framing fade
  (`PopulateGerstnerBand` owns it), and thresholds the Jacobian per texel.
  Inside the visible-area elevation crop dry land gives zero source, and beach
  surf compression uses the positive beach crest from `EvaluateBeachCrest`
  (`WaterBeach.h`) at the texel spacing's Nyquist reference, scaled by
  `MainLayout.fWaterBeachSurfFoamScale` and gated on positive
  `fWaterBeachWaveAmplitude`; it fades through its own camera-faded emission,
  independent of the beach displacement fade (`PopulateWaterParameters` owns
  the emission fade). Outside the crop water is open ocean with no surf, and
  the `Water.frag` dry-land discard
  ([Geometry and Shore Contracts](#geometry-and-shore-contracts)) keeps foam
  off dry land. Visual displacement and normals additionally apply the
  mesh-quad filter and the camera-framing fade (`MainLayout`, `PopulateWaves`,
  and `PopulateGerstnerBand` own the filtered fields and amplitude-scale
  publication). Retained coverage keeps decaying while the emission rate is
  zero.
- One workgroup layer per kept tile, dispatched indirectly over kept tiles
  only, updates that tile's layer at mip 0 in place; each invocation reads and
  writes only its own texel, and a tile outside the previous kept rectangle, or
  any tile on reset, starts empty, including one kept again after leaving.
  Adjacent tiles simulate their shared edge separately, so a tile that enters
  beside a retained one starts with a seam along that edge, which lies on the
  previous kept rectangle's boundary. The seam can be visible wherever the view
  reaches past that boundary: when storage clamps the rectangle, or when the
  pan or zoom between two published updates, such as across a render gap,
  moves the view past it. It fades with the foam half-life, and the edges
  converge to within the coverage format's rounding once both tiles have been
  kept long enough for that decay, so a faint difference can persist under
  steady foam.
  Each layer simulates a border of `uiWaterFoamTileBorder` texels at their own
  world positions, so filtered reads near a tile edge reach simulated texels
  within that layer. Each layer's mips are regenerated after the update
  ([CommandBufferManager](../../../Source/Graphics/Managers/AGENTS.md#commandbuffermanager)).
  Integrate emission toward saturation and half-life decay with the exact
  exponential update when foam time advances. A
  dispatch publishing zero active quads (`ClearWaterMain` on hidden water)
  instead writes zero coverage to every kept tile, whether or not foam time
  advances. Inactive retained foam skips the coverage pass and its fragment
  read. Beach foam exists only as retained foam; `WaterFoamPresentation.h` owns
  fragment foam presentation while `Water.frag` retains pre-discard derivative
  capture and downstream lighting. Activation and reset policy belongs to
  [Render Precision and History](../../../Source/Graphics/Render/AGENTS.md#precision-and-history).
- Presentation derives the kept tile, its layer, and the layer UV from the
  undisplaced camera-relative position, caps the sampling footprint
  (`EvaluateWaterFoamPresentation` in `WaterFoamPresentation.h` owns the cap
  and its reason), shows no foam outside the kept rectangle, fades coverage
  across the rectangle's outer tile ring so a storage-clamped edge shows no
  hard boundary, and scales coverage by
  `fWaterFoamPresentationWeight`, which fades the whole view above the gameplay
  framing ceiling. It evaluates one material set, returning straight
  (non-premultiplied) linear `f3Color` with its `fShade` before lighting.
  Independently selected BC7 UNORM primary color and BC4 UNORM secondary noise
  each have their own tile size independent of color noise: the primary read
  supplies RGB albedo and a linear alpha erosion heightfield (with `.a == 1` for
  opaque textures), and the secondary read supplies linear red breakup. Decode
  primary RGB with `pow(rgb, 2.2)`, matching Model materials; primary alpha and
  secondary red remain undecoded. Primary RGB does not affect opacity. Erosion
  and opacity (`WaterFoamPresentation.h`) must consume UV gradients captured
  before terrain discard in `Water.frag` for RTS-altitude mip safety (no
  post-discard derivatives). Blend separately lit water and foam after
  attenuating only the water base by reflection; foam opacity also suppresses
  skybox specular. Keep mixed water/foam albedo for downstream EWNS lighting.
  Breakup amount selects the noise blend. Sample both in undisplaced material
  coordinates with no time scroll, so Gerstner geometry stretches and squeezes
  the pattern. Material controls do not change coverage.

## Precision Contracts

- Fragment normal and color noise sampling uses camera-relative positions,
  `textureGrad`, and `fract`-wrapped UVs. Foam passes material UVs directly to
  the mirrored sampler without `fract`, preserving odd-tile reflections.
  Derivatives come from camera-relative positions before scaling and wrapping
  so mip selection remains stable.
- CPU code supplies reduced time offsets and pre-rotates normal origins before
  reduction; do not rotate those origins again in the shader. Normal-map octave
  multipliers must preserve the integer-product modulus contract documented by
  Render (`../../../Source/Graphics/Render/AGENTS.md`). Beach noise consumes the
  CPU-reduced cell-anchored lattice origin (`BeachLatticeHash` and
  `BeachWrappedNoise` in `WaterBeach.h` own the wrap and split-origin
  continuity).
- Independently rotated normal samples are transformed back into world
  orientation before weighted composition. Guard a zero weighted sum before
  normalization so fully faded samples cannot produce NaN.

## Lighting Contracts

- Skybox One extra sampling: capture position and geometry-normal derivatives
  before terrain rejection and sample branches; every normal sample uses the
  original full-pixel unwrapped gradients; the extra samples read the fragment's
  patch triangles while `iWaterNormalExtraSamplePatchBlend` is set and plain
  octave One reads otherwise. Nonpositive factors contribute zero and stay in
  the denominator. Only Skybox One samples extra.
- Each skybox lobe's `Beach Reduction` setting removes that fraction of the
  lobe's intensity, scaled by the beach-wave shore-area weight and the depth
  term in `ComposeWaterSpecular` (`WaterSpecular.h`), leaving one minus the
  removed fraction: zero keeps full intensity, and full removal needs full
  shore-area weight at zero depth. Intensity stays full outside the shore area
  and at or beyond `Water Break End Depth`, which alone sets the lighting depth
  cutoff, independent of the displacement blend interval and
  `Water Medium Shore Softness`.
- The eye vector for skybox reflection and specular reads
  `MainLayout.f4WaterEyePosition`, never `f4EyePosition`; base-height lighting,
  smoke projections, and the reflected light and its Fresnel keep the true eye
  line (`ToEyeLine`), with `ProjectWaterReflection` owning the reflected-light
  details.
- Directional and base-height ambient lighting sample at `BaseHeightPosition`,
  which derives from the undisplaced world position so those reads and smoke
  coordinates stay stable under wave animation; `Water.frag` owns the reads,
  and smoke lighting follows Smoke (`../Smoke/AGENTS.md`).
- Sun-driven energy and skybox sun/moon specular use full effective shadow. Sky
  ambient uses the separately controlled ambient-shadow mix; EWNS (defined in
  the shader hub) and ambient emitter deposits remain unshadowed.
- Terrain ray-march shadow attenuates the sun component but not moon light.
  Object shadow and smoke attenuation apply to both.
