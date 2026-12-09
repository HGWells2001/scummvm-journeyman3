/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef JOURNEYMAN3_PANORAMA_H
#define JOURNEYMAN3_PANORAMA_H

namespace Graphics {
class ManagedSurface;
}

namespace Journeyman3 {

struct ProjectionPoint {
	double x;
	double y;
};

class PanoramaProjection {
public:
	PanoramaProjection(int sourceWidth, int sourceHeight, int viewWidth, int viewHeight,
	                   double pitch, double yaw, double fov, double roll = 0,
	                   double panoramaPitch = 0, double panoramaYaw = 0);

	ProjectionPoint texturePoint(double x, double y) const;
	bool screenPoint(double u, double v, ProjectionPoint &point) const;
	void aimAt(double u, double v, double &pitch, double &yaw) const;
	void render(const Graphics::ManagedSurface &source, Graphics::ManagedSurface &view,
	            int brightness = 100) const;

private:
	struct Direction {
		double x, y, z;
	};

	Direction textureDirection(double u, double v) const;

	int _sourceWidth;
	int _sourceHeight;
	int _halfWidth;
	int _halfHeight;
	double _focal;
	double _yaw;
	double _cosPitch;
	double _sinPitch;
	double _cosRoll;
	double _sinRoll;
	bool _rotated;
	double _cosYaw, _sinYaw;
	double _cosPanoramaPitch, _sinPanoramaPitch;
	double _cosPanoramaYaw, _sinPanoramaYaw;
};

bool testPanoramaProjection();

} // namespace Journeyman3

#endif
