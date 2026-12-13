#include "Camera.h"

#include <algorithm>
#include <cmath>

namespace ridgeline::camera
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
}

Setup Make( bool flat, double tiltDegrees, double camHeight, double fovDegrees, double swayX, double aspect )
{
	Setup s;
	s.flat    = flat;
	s.aspect  = aspect;
	s.sway    = swayX;
	s.theta   = tiltDegrees * kPi / 180.0;
	s.tanHalf = std::tan( 0.5 * fovDegrees * kPi / 180.0 );
	s.sinT    = std::sin( s.theta );
	s.cosT    = std::cos( s.theta );
	const double alpha      = std::atan( -kFrontNdc * s.tanHalf );
	const double depression = std::min( s.theta + alpha, kMaxDepression * kPi / 180.0 );
	s.position[ 0 ]         = swayX;
	s.position[ 1 ]         = camHeight;
	s.position[ 2 ]         = -camHeight / std::tan( depression );
	return s;
}

void Project( const Setup& s, const double p[ 3 ], double& ndcX, double& ndcY, double& depth )
{
	if( s.flat )
	{
		ndcX  = kFlatWidth * ( p[ 0 ] - s.sway ) / ( 0.5 * kWidth );
		ndcY  = kFrontNdc + kFlatDepth * p[ 2 ] / kDepth + kFlatRise * p[ 1 ];
		depth = 1.0;
		return;
	}
	const double d[ 3 ] = { p[ 0 ] - s.position[ 0 ], p[ 1 ] - s.position[ 1 ], p[ 2 ] - s.position[ 2 ] };
	const double x      = d[ 0 ];
	const double y      = d[ 1 ] * s.cosT + d[ 2 ] * s.sinT;
	const double z      = -d[ 1 ] * s.sinT + d[ 2 ] * s.cosT;
	depth               = z;
	ndcX                = x / ( z * s.tanHalf * s.aspect );
	ndcY                = y / ( z * s.tanHalf );
}

} // namespace ridgeline::camera
