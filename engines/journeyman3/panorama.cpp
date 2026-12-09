/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "journeyman3/panorama.h"
#include "common/util.h"
#include "graphics/managed_surface.h"
#include <cmath>

namespace Journeyman3 {

namespace {

const double kPi = 3.14159265358979323846;
const double kRadians = kPi / 180.0;

} // namespace

PanoramaProjection::PanoramaProjection(int sourceWidth, int sourceHeight, int viewWidth, int viewHeight,
                                       double pitch, double yaw, double fov, double roll,
                                       double panoramaPitch, double panoramaYaw)
    : _sourceWidth(sourceWidth), _sourceHeight(sourceHeight),
      _halfWidth(viewWidth / 2), _halfHeight(viewHeight / 2),
      _focal(viewWidth / (2 * tan(fov * kRadians / 2))), _yaw((yaw - 90) * kRadians),
      _cosPitch(cos(pitch * kRadians)), _sinPitch(sin(pitch * kRadians)),
      _cosRoll(cos(roll * kRadians)), _sinRoll(sin(roll * kRadians)),
      _rotated(panoramaPitch != 0 || panoramaYaw != 0), _cosYaw(cos(_yaw)), _sinYaw(sin(_yaw)),
      _cosPanoramaPitch(cos(panoramaPitch * kRadians)), _sinPanoramaPitch(sin(panoramaPitch * kRadians)),
      _cosPanoramaYaw(cos(panoramaYaw * kRadians)), _sinPanoramaYaw(sin(panoramaYaw * kRadians)) {}

ProjectionPoint PanoramaProjection::texturePoint(double x, double y) const {
	const double centeredX = x - _halfWidth;
	const double centeredY = y - _halfHeight;
	const double dx = _cosRoll * centeredX - _sinRoll * centeredY;
	const double dy = _sinRoll * centeredX + _cosRoll * centeredY;
	const double vertical = _cosPitch * dy + _sinPitch * _focal;
	const double forward = _cosPitch * _focal - _sinPitch * dy;
	double longitude, latitude;
	if (_rotated) {
		const double worldX = _cosYaw * dx + _sinYaw * forward;
		const double worldZ = _cosYaw * forward - _sinYaw * dx;
		const double rotatedY = _cosPanoramaPitch * vertical + _sinPanoramaPitch * worldZ;
		const double pitchedZ = _cosPanoramaPitch * worldZ - _sinPanoramaPitch * vertical;
		const double rotatedX = _cosPanoramaYaw * worldX + _sinPanoramaYaw * pitchedZ;
		const double rotatedZ = _cosPanoramaYaw * pitchedZ - _sinPanoramaYaw * worldX;
		longitude = atan2(rotatedX, rotatedZ);
		latitude = atan2(rotatedY, sqrt(rotatedX * rotatedX + rotatedZ * rotatedZ));
	} else {
		longitude = _yaw + atan2(dx, forward);
		latitude = atan2(vertical, sqrt(dx * dx + forward * forward));
	}
	const double u = 0.5 + longitude / (2 * kPi);
	return ProjectionPoint{_sourceWidth * (u - floor(u)), _sourceHeight * (0.5 + latitude / kPi)};
}

PanoramaProjection::Direction PanoramaProjection::textureDirection(double u, double v) const {
	const double longitude = (u / _sourceWidth - 0.5) * 2 * kPi;
	const double latitude = (v / _sourceHeight - 0.5) * kPi;
	const double distance = cos(latitude);
	const double x = distance * sin(longitude);
	const double y = sin(latitude);
	const double z = distance * cos(longitude);
	const double worldX = _cosPanoramaYaw * x - _sinPanoramaYaw * z;
	const double pitchedZ = _sinPanoramaYaw * x + _cosPanoramaYaw * z;
	return Direction{worldX, _cosPanoramaPitch * y - _sinPanoramaPitch * pitchedZ,
	                 _sinPanoramaPitch * y + _cosPanoramaPitch * pitchedZ};
}

bool PanoramaProjection::screenPoint(double u, double v, ProjectionPoint &point) const {
	const Direction world = textureDirection(u, v);
	const double x = _cosYaw * world.x - _sinYaw * world.z;
	const double z = _sinYaw * world.x + _cosYaw * world.z;
	const double vertical = _cosPitch * world.y - _sinPitch * z;
	const double forward = _sinPitch * world.y + _cosPitch * z;
	if (forward <= 0.0)
		return false;
	point = ProjectionPoint{_halfWidth + _focal * (_cosRoll * x + _sinRoll * vertical) / forward,
	                        _halfHeight + _focal * (_cosRoll * vertical - _sinRoll * x) / forward};
	return true;
}

void PanoramaProjection::aimAt(double u, double v, double &pitch, double &yaw) const {
	const Direction world = textureDirection(u, v);
	pitch = atan2(world.y, sqrt(world.x * world.x + world.z * world.z)) / kRadians;
	yaw = fmod(atan2(world.x, world.z) / kRadians + 450, 360);
}

void PanoramaProjection::render(const Graphics::ManagedSurface &source, Graphics::ManagedSurface &view,
                                int brightness) const {
	const auto &format = source.format;
	for (int y = 0; y < view.h; ++y) {
		uint16 *row = static_cast<uint16 *>(view.getBasePtr(0, y));
		for (int x = 0; x < view.w; ++x) {
			const auto point = texturePoint(x, y);
			const int u = MIN<int>(point.x, _sourceWidth - 1);
			const int v = CLIP<int>(point.y, 0, _sourceHeight - 1);
			const uint16 pixel = source.getPixel(u, v);
			if (brightness == 100) {
				row[x] = pixel;
			} else {
				byte r, g, b;
				format.colorToRGB(pixel, r, g, b);
				row[x] = format.RGBToColor(MIN<int>(r * brightness / 100, 255),
				                           MIN<int>(g * brightness / 100, 255),
				                           MIN<int>(b * brightness / 100, 255));
			}
		}
	}
}

bool testPanoramaProjection() {
	const PanoramaProjection projection(1536, 768, 640, 280, 20, 92, 90);
	const ProjectionPoint center = projection.texturePoint(320, 140);
	const ProjectionPoint edge = projection.texturePoint(0, 140);
	// Coordinates observed from the original x86 routine for these synthetic angles.
	if (fabs(center.x - 776.5333333) > 0.001 || fabs(center.y - 469.3333333) > 0.001 ||
	    fabs(edge.x - 576.94) > 0.01 || fabs(edge.y - 443.71) > 0.01)
		return false;
	ProjectionPoint restored;
	if (!projection.screenPoint(edge.x, edge.y, restored) ||
	    fabs(restored.x) > 0.001 || fabs(restored.y - 140) > 0.001)
		return false;
	const PanoramaProjection tilted(1536, 768, 640, 280, -80, -90, 45, 3);
	const ProjectionPoint corner = tilted.texturePoint(0, 0);
	if (fabs(corner.x - 1136.342529) > 0.002 || fabs(corner.y - 92.397461) > 0.002 ||
	    !tilted.screenPoint(corner.x, corner.y, restored) ||
	    fabs(restored.x) > 0.001 || fabs(restored.y) > 0.001)
		return false;
	const PanoramaProjection seam(1536, 768, 640, 280, 20, 270, 90);
	if (seam.texturePoint(319, 140).x <= 1534 || seam.texturePoint(321, 140).x >= 2)
		return false;
	const PanoramaProjection rotated(1536, 768, 640, 280, -40, 92, 75, 3, 27, 90);
	const ProjectionPoint rotatedPoint = rotated.texturePoint(560, 40);
	if (fabs(rotatedPoint.x - 1296.330758) > 0.002 || fabs(rotatedPoint.y - 290.813199) > 0.002 ||
	    !rotated.screenPoint(rotatedPoint.x, rotatedPoint.y, restored) ||
	    fabs(restored.x - 560) > 0.001 || fabs(restored.y - 40) > 0.001)
		return false;
	double pitch, yaw;
	rotated.aimAt(rotatedPoint.x, rotatedPoint.y, pitch, yaw);
	const PanoramaProjection aimed(1536, 768, 640, 280, pitch, yaw, 75, 0, 27, 90);
	const ProjectionPoint aimedPoint = aimed.texturePoint(320, 140);
	return fabs(rotatedPoint.x - aimedPoint.x) < 0.001 && fabs(rotatedPoint.y - aimedPoint.y) < 0.001;
}

} // namespace Journeyman3
