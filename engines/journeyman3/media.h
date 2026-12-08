/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef JOURNEYMAN3_MEDIA_H
#define JOURNEYMAN3_MEDIA_H

#include "common/error.h"
#include "graphics/managed_surface.h"
#include "journeyman3/script.h"

namespace Common {
class FSNode;
}

class OSystem;

namespace Journeyman3 {

struct MediaSummary {
	uint aiff = 0;
	uint aiffSamples = 0;
	uint moviesWithVideo = 0;
	uint moviesWithoutVideo = 0;
	uint moviesMissingHeader = 0;
};

struct MoviePlayback {
	uint32 totalFrames = 0;
	uint32 shownFrames = 0;
	uint32 elapsedMs = 0;
	uint32 captionFrames = 0;
	bool skipped = false;
	bool canceled = false;
	bool releasedWalk = false;
	Common::Point walkReleasePosition;
};

struct MovieCaption {
	NarrativeCue cue;
	Graphics::ManagedSurface image;
};

struct MoviePresentation {
	int left = -1;
	int top = -1;
	const Common::Array<MovieCaption> *captions = nullptr;
	Graphics::ManagedSurface *lastFrameImage = nullptr;
	int firstFrame = 0;
	int lastFrame = -1;
	bool preserveScreen = false;
	bool unpaced = false;
	const MovieSegment *walkSegments = nullptr;
	uint walkCount = 0;
	bool walkButtonHeld = false;
};

Common::Error playMovie(const Common::FSNode &node, OSystem &system, MoviePlayback &playback,
                        const MoviePresentation &presentation = MoviePresentation());
Common::Error verifyGogMedia(const Common::FSNode &root, MediaSummary &summary);

} // namespace Journeyman3

#endif
