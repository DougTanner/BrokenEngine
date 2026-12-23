# Debug Shaders - Wireframe Visualization

These shaders render the `DebugRender` wireframe boxes, spheres, circles, and
lines. Boxes, spheres, and lines share a world-space path; circles discard
instance orientation and use a camera-facing basis while preserving center and
uniform scale.

Circles face the unshaken camera by design. `MainUniforms.cpp`
(`../../../Source/Graphics/Render/MainUniforms.cpp`) derives their basis and
owns the reference-axis fallback that keeps it from degenerating when the view
is nearly vertical.

The C++ Debug documentation (`../../../Source/Graphics/Debug/AGENTS.md`) owns
primitive submission, buffers, and lifetime.
