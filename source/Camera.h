#pragma once

/**
    The terrain's world and the camera that looks at it.

    **World.** x runs across the terrain, low frequency (or the clip's left)
    at -1 and high at +1: the terrain is kWidth = 2 units wide. z is depth,
    the age of a ridge: the newest at z = 0, the oldest kDepth back. y is up:
    a ridge rises from y = 0 (its level at Floor) to kMaxHeight * Height at
    0 dB. Ridge i (0 the newest finished one) stands at z = (i + phase) *
    kDepth / Ridges, phase the elapsed fraction of the current slice; the ridge
    still being taken stands at (phase - 1) * kDepth / Ridges, in front of the
    front edge, and rises into view as its slice runs.

    **Perspective** (Tilt under its top): a pinhole camera at height h (Cam
    Height) above the terrain's floor, pitched down by theta (Tilt) with a
    vertical field of view phi (Field of View), and placed back from the front
    edge so that the front edge's centre is seen at kFrontNdc (near the bottom
    of the frame): the depression to that point is theta + atan( |kFrontNdc|
    tan( phi / 2 ) ), so the camera stands h / tan of it in front (at most
    89 degrees, where it would be overhead). Fly Sway moves it along x.

        forward f = ( 0, -sin theta, cos theta ),  up u = ( 0, cos theta, sin theta ),  right = ( 1, 0, 0 )
        d = P - C;  X = d.right,  Y = d.u,  Z = d.f
        ndc = ( X / ( Z tan( phi / 2 ) aspect ),  Y / ( Z tan( phi / 2 ) ) )

    The basis is not a right-handed GL camera (right x up = +forward, not
    -forward): x is FREQUENCY by definition and is meant to read left to
    right, low to high, so the picture is not a mirror of anything; dice's
    trap is a picture that should match a world, and this one has none.

    **Flat** (Tilt at its top): the classic stacked plot, orthographic:

        ndc = ( kFlatWidth ( x - sway ) / ( kWidth / 2 ),  kFrontNdc + kFlatDepth z / kDepth + kFlatRise y )

    x is the same at every depth and every height, and y is affine in z and
    y: `rjtest --camera` holds both exactly.
*/
namespace ridgeline::camera
{
constexpr double kWidth     = 2.0;
constexpr double kDepth     = 3.0;
constexpr double kMaxHeight = 0.6;
constexpr double kFrontNdc  = -0.85;
constexpr double kFlatDepth = 1.1;
constexpr double kFlatRise  = 1.3;
constexpr double kFlatWidth = 0.9;///< Flat: the terrain's width, of the frame's
constexpr double kMaxDepression = 89.0;///< degrees

struct Setup
{
	bool flat     = false;
	double aspect = 16.0 / 9.0;
	double sway   = 0.0;///< the camera's x
	double theta  = 0.0;///< radians
	double tanHalf = 0.0;
	double position[ 3 ] = { 0, 0, 0 };
	double sinT = 0.0, cosT = 1.0;
};

/// From the controls in their units: degrees, terrain units, a 0..1 sway phase.
Setup Make( bool flat, double tiltDegrees, double camHeight, double fovDegrees, double swayX, double aspect );

/// Where a world point lands: ndc x, y and the camera depth Z (1 in Flat).
void Project( const Setup& s, const double p[ 3 ], double& ndcX, double& ndcY, double& depth );

} // namespace ridgeline::camera
