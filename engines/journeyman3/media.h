/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef JOURNEYMAN3_MEDIA_H
#define JOURNEYMAN3_MEDIA_H

#include "common/error.h"

namespace Common {
class FSNode;
}

namespace Journeyman3 {

struct MediaSummary {
	uint aiff = 0;
	uint aiffSamples = 0;
	uint moviesWithVideo = 0;
	uint moviesWithoutVideo = 0;
	uint moviesMissingHeader = 0;
};

Common::Error verifyGogMedia(const Common::FSNode &root, MediaSummary &summary);

} // namespace Journeyman3

#endif
