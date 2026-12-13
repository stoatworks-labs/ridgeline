#pragma once

#include <initializer_list>
#include <string>

/**
    The passes, as GLSL source.

    The history is two textures of kGrid (1024) columns by 257 rows, a ring:
    row Head is the ridge being taken, Head - 1 - i the i-th finished one.
    AudioHist (R32F) holds each point's power, uploaded from the CPU; the
    Over's ClipHist (RGBA32F) holds the clip row each ridge read (rgb, luma),
    written on the GPU by the scan pass.

        ground    the Background (or, under Composite Over, the clip) into the
                  layer, and nothing into the lines layer
        terrain   one instanced draw, back to front: per ridge its silhouette
                  (fill, the ground's own colour at Fill's opacity, from the
                  ridge down to its baseline) and then its line (an
                  antialiased quad a segment, coverage by the distance to
                  the segment). Instance 0 is the oldest; the ridge being
                  taken is last. No depth test: the painter's order IS the
                  hidden-line removal.
        blur      a separable Gaussian of the lines layer at half resolution (Glow)
        composite the layer, the glow and the grain into the host's
                  framebuffer; the Over mixes with the clip (Mix 0: the clip)
        scan      the Over: one row of the clip into ClipHist's row Head,
                  `texelFetch` at 1024 columns, rgb and Rec. 709 luma
        probe     the harness only: the heights and colours the terrain draws
                  (the same functions), or the projection of given points

    The Over compiles terrain, composite and probe with `RIDGELINE_OVER`
    defined. Every literal is under 15,000 bytes (MSVC C2026).
*/
namespace ridgeline::shaders
{
extern const char* const kVersion;
extern const char* const kOverDefine;
extern const char* const kQuadVertex;
extern const char* const kHash;
extern const char* const kGround;
extern const char* const kTerrain;
extern const char* const kTerrainVertex;
extern const char* const kTerrainFragment;
extern const char* const kGroundFragment;
extern const char* const kBlurFragment;
extern const char* const kCompositeFragment;
extern const char* const kScanFragment;
extern const char* const kProbeFragment;

/// kVersion, the Over's define when asked, then the pieces.
std::string Assemble( bool over, std::initializer_list< const char* > pieces );

} // namespace ridgeline::shaders
