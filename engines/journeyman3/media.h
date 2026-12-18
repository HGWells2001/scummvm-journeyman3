/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef JOURNEYMAN3_MEDIA_H
#define JOURNEYMAN3_MEDIA_H

#include "common/error.h"
#include "common/func.h"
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
	uint32 decodedVideoFrames = 0;
	uint decodedMovieAudioTracks = 0;
	uint64 decodedMovieAudioSamples = 0;
	uint visualRanges = 0;
	uint audioRanges = 0;
	uint rangesWithClippedEnd = 0;
};

struct MoviePlayback {
	uint32 totalFrames = 0;
	uint32 shownFrames = 0;
	uint32 elapsedMs = 0;
	uint32 captionFrames = 0;
	int lastShownFrame = -1;
	bool skipped = false;
	bool canceled = false;
	bool mouseButtonChanged = false;
	bool mouseButtonDown = false;
	Common::Point mouseButtonPosition;
};

struct MovieCaption {
	NarrativeCue cue;
	Graphics::ManagedSurface image;
};

struct MovieWalk {
	const MovieSegment *segments;
	uint count;
	uint start;
	bool loop;
	bool buttonHeld;
	const Common::Functor1<const MovieSegment &, bool> *forceStop;
};

struct MoviePresentation {
	int left = -1;
	int top = -1;
	Common::Rect sourceRect;
	const Common::Array<MovieCaption> *captions = nullptr;
	Graphics::ManagedSurface *lastFrameImage = nullptr;
	int firstFrame = 0;
	int lastFrame = -1;
	uint segmentFrameRate = 0;
	bool preserveScreen = false;
	bool unpaced = false;
	bool enableAlternateAudio = false;
	uint alternateAudioTrack = 0;
	bool allowAudioOnly = false;
	const MovieWalk *walk = nullptr;
	const Common::Functor0<void> *onTick = nullptr;
	const Common::Functor0<void> *onFirstFrame = nullptr;
	const Common::Functor1<int, void> *onFrame = nullptr;
};

Common::Error playMovie(const Common::FSNode &node, OSystem &system, MoviePlayback &playback,
                        const MoviePresentation &presentation = MoviePresentation());
Common::Error verifyGogMedia(const Common::FSNode &root, const Common::Array<Room> &rooms,
                            MediaSummary &summary, bool decodeAllFrames);

} // namespace Journeyman3

#endif
