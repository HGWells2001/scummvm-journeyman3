/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "journeyman3/media.h"
#include "audio/audiostream.h"
#include "audio/decoders/aiff.h"
#include "common/endian.h"
#include "common/events.h"
#include "common/file.h"
#include "common/fs.h"
#include "common/hash-ptr.h"
#include "common/hash-str.h"
#include "common/memstream.h"
#include "common/ptr.h"
#include "common/system.h"
#include "common/util.h"
#include "engines/engine.h"
#include "graphics/surface.h"
#include "image/codecs/cinepak.h"
#include "video/qt_decoder.h"

namespace Journeyman3 {

namespace {

constexpr uint32 kCinepak = MKTAG('c', 'v', 'i', 'd');
constexpr uint32 kMovie = MKTAG('m', 'o', 'o', 'v');
constexpr uint32 kTrack = MKTAG('t', 'r', 'a', 'k');
constexpr uint32 kTrackHeader = MKTAG('t', 'k', 'h', 'd');

struct MovieAtom {
	uint32 type;
	int64 data;
	int64 end;
};

bool readMovieAtom(Common::SeekableReadStream &stream, int64 start, int64 limit, MovieAtom &atom) {
	if (limit - start < 8 || !stream.seek(start))
		return false;
	uint64 size = stream.readUint32BE();
	atom.type = stream.readUint32BE();
	if (size == 1) {
		if (limit - start < 16)
			return false;
		size = stream.readUint64BE();
	} else if (size == 0) {
		size = limit - start;
	}
	atom.data = stream.pos();
	if (size < uint64(atom.data - start) || size > uint64(limit - start) || stream.err() || stream.eos())
		return false;
	atom.end = start + size;
	return true;
}

class GogMovieStream : public Common::SeekableReadStream {
public:
	explicit GogMovieStream(Common::SeekableReadStream *source) : _source(source) {}

	uint32 read(void *data, uint32 size) override {
		const int64 offset = size >= 20 && !_cinepakSamples.empty() ? pos() : -1;
		const uint32 count = _source->read(data, size);
		if (offset < 0 || count != size || size > 0xffffff ||
		    _cinepakSamples.getValOrDefault(offset) != size)
			return count;

		byte *frame = static_cast<byte *>(data);
		const uint32 length = READ_BE_UINT24(frame + 1);
		// The trailer follows the last strip. Include it in the declared
		// sample length so Cinepak does not look for a Sega frame prefix.
		if (length >= 10 && size - 10 == length && !memcmp(frame + length, "AqNcQsfTup", 10))
			WRITE_BE_UINT24(frame + 1, size);
		return count;
	}

	bool eos() const override { return _source->eos(); }
	bool err() const override { return _source->err(); }
	void clearErr() override { _source->clearErr(); }
	int64 pos() const override { return _source->pos(); }
	int64 size() const override { return _source->size(); }
	bool seek(int64 offset, int whence = SEEK_SET) override { return _source->seek(offset, whence); }

	void registerCinepakSample(int64 offset, uint32 size) { _cinepakSamples[offset] = size; }

private:
	Common::ScopedPtr<Common::SeekableReadStream> _source;
	Common::HashMap<int64, uint32> _cinepakSamples;
};

class GogMovieDecoder : public Video::QuickTimeDecoder {
	using MovieTrack = Common::QuickTimeParser::Track;

public:
	bool loadStream(Common::SeekableReadStream *source) override {
		_enabledTracks.clear();
		_trackHeaders.clear();
		Common::ScopedPtr<GogMovieStream> stream(new GogMovieStream(source));
		readTrackHeaders(*stream);
		if (!stream->seek(0))
			return false;
		// Comparing stream identity also excludes positions in decompressed metadata.
		_headerStream = stream.get();
		const bool loaded = Video::QuickTimeDecoder::loadStream(stream.release());
		_headerStream = nullptr;
		_trackHeaders.clear();
		if (loaded)
			for (const MovieTrack *track : Common::QuickTimeParser::_tracks)
				if (track->codecType == CODEC_TYPE_VIDEO)
					registerCinepakSamples(*static_cast<GogMovieStream *>(_fd), *track);
		return loaded;
	}

	bool verifyAudioTracks(MediaSummary &summary) {
		int16 buffer[4096];
		for (auto *track : _audioTracks) {
			if (track->getRate() <= 0 || !track->seek(Audio::Timestamp()))
				return false;
			uint64 samples = 0;
			while (!track->endOfData()) {
				if (!track->hasDataInQueue())
					track->queueAudio();
				const int count = track->readBuffer(buffer, ARRAYSIZE(buffer));
				if (count < 0 || (count == 0 && !track->endOfData()))
					return false;
				samples += count;
			}
			if (!samples)
				return false;
			summary.decodedMovieAudioSamples += samples;
			++summary.decodedMovieAudioTracks;
		}
		return true;
	}

	bool selectAudio(uint alternateTrack, int firstFrame, int lastFrame) {
		Audio::Timestamp start, end;
		if (firstFrame >= 0 && lastFrame >= firstFrame) {
			// QuickTimeDecoder registers video after the audio tracks.
			const auto *video = static_cast<const VideoTrack *>(getTrack(_audioTracks.size()));
			start = video->getFrameTime(firstFrame);
			end = video->getFrameTime(lastFrame + 1);
		}
		uint disabledTracks = 0;
		for (uint i = 0; i < _audioTracks.size(); ++i) {
			const auto &source = *_audioTracks[i]->getParent();
			const bool originallyEnabled = _enabledTracks.getValOrDefault(&source, true);
			const bool enableAlternate = !originallyEnabled && ++disabledTracks == alternateTrack;
			auto *track = static_cast<AudioTrack *>(getTrack(i));
			// Seeking into an empty QuickTime edit can advance the shared decoder
			// to later audio. Keep tracks with no media in this clip silent.
			bool hasMedia = source.editList.empty() || start < 0 || end <= start;
			for (const auto &edit : source.editList) {
				if (edit.mediaTime < 0)
					continue;
				const Audio::Timestamp editStart(0, edit.timeOffset, getTimeScale());
				const Audio::Timestamp editEnd = editStart.addFrames(edit.trackDuration);
				hasMedia |= start < editEnd && end > editStart;
			}
			track->setMute((!originallyEnabled && !enableAlternate) || !hasMedia);
			if (enableAlternate && hasMedia)
				debug("Journeyman 3 movie alternate audio: track %u", i);
		}
		return alternateTrack <= disabledTracks;
	}

	bool verifySuitAudio() {
		if (_audioTracks.size() != 2 || !selectAudio(0, 711, 785))
			return false;
		auto *materialization = static_cast<AudioTrack *>(getTrack(0));
		auto *laterScene = static_cast<AudioTrack *>(getTrack(1));
		if (materialization->getMute() || !laterScene->getMute() || !selectAudio(0, 1322, 1880))
			return false;
		return materialization->getMute() && !laterScene->getMute();
	}

protected:
	SampleDesc *readSampleDesc(MovieTrack *track, uint32 format, uint32 size) override {
		if (_fd == _headerStream && track->codecType == CODEC_TYPE_AUDIO) {
			// Match the enclosing trak even if ScummVM drops unsupported tracks.
			const int64 position = _fd->pos();
			for (const TrackHeader &header : _trackHeaders)
				if (position >= header.start && position < header.end) {
					_enabledTracks[track] = header.enabled;
					break;
				}
		}
		return Video::QuickTimeDecoder::readSampleDesc(track, format, size);
	}

private:
	struct TrackHeader {
		int64 start;
		int64 end;
		bool enabled;
	};

	void readTrackHeaders(Common::SeekableReadStream &stream) {
		MovieAtom movie, track, header;
		int64 offset = 0;
		while (readMovieAtom(stream, offset, stream.size(), movie)) {
			offset = movie.end;
			if (movie.type != kMovie)
				continue;
			int64 trackOffset = movie.data;
			while (readMovieAtom(stream, trackOffset, movie.end, track)) {
				trackOffset = track.end;
				if (track.type != kTrack)
					continue;
				int64 headerOffset = track.data;
				while (readMovieAtom(stream, headerOffset, track.end, header)) {
					headerOffset = header.end;
					if (header.type == kTrackHeader && header.end - header.data >= 4) {
						const bool enabled = (stream.readUint32BE() & 1) != 0;
						_trackHeaders.push_back({track.data, track.end, enabled});
						break;
					}
				}
			}
			break;
		}
	}

	void registerCinepakSamples(GogMovieStream &stream, const MovieTrack &track) {
		bool hasCinepak = false;
		for (const SampleDesc *desc : track.sampleDescs)
			hasCinepak |= desc && desc->getCodecTag() == kCinepak;
		if (!hasCinepak || !track.chunkOffsets || !track.sampleToChunkCount ||
		    (!track.sampleSize && !track.sampleSizes))
			return;

		const int64 streamSize = stream.size();
		uint32 entry = 0;
		uint32 sample = 0;
		for (uint32 chunk = 0; chunk < track.chunkCount && sample < track.sampleCount; ++chunk) {
			if (entry + 1 < track.sampleToChunkCount && chunk == track.sampleToChunk[entry + 1].first)
				++entry;
			const SampleToChunkEntry &layout = track.sampleToChunk[entry];
			const SampleDesc *desc = layout.id && layout.id <= track.sampleDescs.size()
			                         ? track.sampleDescs[layout.id - 1] : nullptr;
			int64 offset = track.chunkOffsets[chunk];
			for (uint32 i = 0; i < layout.count && sample < track.sampleCount; ++i, ++sample) {
				const uint32 size = track.sampleSize ? track.sampleSize : track.sampleSizes[sample];
				if (size > streamSize - offset)
					return;
				if (desc && desc->getCodecTag() == kCinepak && size >= 20 && size <= 0xffffff)
					stream.registerCinepakSample(offset, size);
				offset += size;
			}
		}
	}

	Common::SeekableReadStream *_headerStream = nullptr;
	Common::Array<TrackHeader> _trackHeaders;
	Common::HashMap<const MovieTrack *, bool> _enabledTracks;
};

bool testCinepakTrailer() {
	// One synthetic 4x4 Cinepak strip, one grayscale codebook entry and a V1 vector.
	const byte packet[] = {
		0, 0, 0, 35, 0, 4, 0, 4, 0, 1,
		0x10, 0, 0, 25, 0, 0, 0, 0, 0, 4, 0, 4,
		0x26, 0, 0, 8, 8, 19, 64, 149,
		0x32, 0, 0, 5, 0,
		'A', 'q', 'N', 'c', 'Q', 's', 'f', 'T', 'u', 'p'
	};
	const uint frameSize = 35;
	byte sega[frameSize + 6];
	memcpy(sega, packet, 10);
	memset(sega + 10, 0, 6);
	sega[10] = 0xfe;
	memcpy(sega + 16, packet + 10, frameSize - 10);

	Common::MemoryReadStream plain(packet, frameSize);
	Image::CinepakDecoder ordinary;
	const Graphics::Surface *expected = ordinary.decodeFrame(plain);
	if (!expected || expected->w != 4 || expected->h != 4 ||
	    expected->getPixel(0, 0) == expected->getPixel(3, 3))
		return false;

	GogMovieStream compatible(new Common::MemoryReadStream(packet, sizeof(packet)));
	if (compatible.readUint32BE() != frameSize || !compatible.seek(0))
		return false;
	compatible.registerCinepakSample(0, sizeof(packet));
	Common::ScopedPtr<Common::SeekableReadStream> padded(compatible.readStream(sizeof(packet)));
	if (padded->readUint32BE() != sizeof(packet) || !padded->seek(0))
		return false;
	Common::MemoryReadStream withSegaHeader(sega, sizeof(sega));
	Common::SeekableReadStream *variants[] = {padded.get(), &withSegaHeader};
	for (Common::SeekableReadStream *variant : variants) {
		Image::CinepakDecoder decoder;
		const Graphics::Surface *actual = decoder.decodeFrame(*variant);
		if (!actual || actual->w != 4 || actual->h != 4 || actual->format != expected->format)
			return false;
		for (int y = 0; y < 4; ++y)
			if (memcmp(expected->getBasePtr(0, y), actual->getBasePtr(0, y), 4 * expected->format.bytesPerPixel) != 0)
				return false;
	}
	return true;
}

Common::Error invalidMedia(const Common::FSNode &node) {
	return Common::Error(Common::kReadingFailed, node.getPath().toString());
}

Common::Error verifyAiff(const Common::FSNode &node, MediaSummary &summary) {
	Common::ScopedPtr<Common::SeekableReadStream> file(node.createReadStream());
	if (!file)
		return invalidMedia(node);
	Common::ScopedPtr<Audio::RewindableAudioStream> sound(
	    Audio::makeAIFFStream(file.get(), DisposeAfterUse::NO));
	if (!sound || sound->getRate() <= 0)
		return invalidMedia(node);

	uint samples = 0;
	int16 buffer[2048];
	while (!sound->endOfData()) {
		const int count = sound->readBuffer(buffer, ARRAYSIZE(buffer));
		if (count <= 0)
			return invalidMedia(node);
		samples += count;
	}
	if (!samples || file->err())
		return invalidMedia(node);
	summary.aiffSamples += samples;
	++summary.aiff;
	return Common::kNoError;
}

Common::Error verifyMovie(const Common::FSNode &node, bool expectedMissingHeader, MediaSummary &summary, bool decodeAllFrames) {
	Common::ScopedPtr<Common::SeekableReadStream> file(node.createReadStream());
	if (!file)
		return invalidMedia(node);

	// The English GOG TD walk file has a zero-length mdat covering EOF and
	// no movie header in this fork. Keep it visible in the verification report.
	if (expectedMissingHeader && file->size() == 34988 && file->readUint32BE() == 0 &&
	    file->readUint32BE() == MKTAG('m', 'd', 'a', 't')) {
		++summary.moviesMissingHeader;
		return Common::kNoError;
	}
	if (!file->seek(0))
		return invalidMedia(node);

	GogMovieDecoder movie;
	if (!movie.loadStream(file.release()))
		return invalidMedia(node);
	if (decodeAllFrames && !movie.verifyAudioTracks(summary))
		return Common::Error(Common::kReadingFailed, Common::String::format("%s, movie audio track", node.getName().c_str()));
	const uint32 frames = movie.getFrameCount();
	if (!frames) {
		++summary.moviesWithoutVideo;
		return Common::kNoError;
	}
	const uint32 frameLimit = decodeAllFrames ? frames : 1;
	for (uint32 frame = 0; frame < frameLimit; ++frame) {
		if (!movie.decodeNextFrame() || movie.getCurFrame() != int32(frame)) {
			return Common::Error(Common::kReadingFailed,
			                     Common::String::format("%s, video frame %u of %u", node.getName().c_str(), frame, frames));
		}
	}
	summary.decodedVideoFrames += frameLimit;
	if (decodeAllFrames)
		debug("Journeyman 3 decoded all video frames: %s (%u)", node.getName().c_str(), frames);
	++summary.moviesWithVideo;
	return Common::kNoError;
}

Common::Error verifyDirectory(const Common::FSNode &directory, bool tdWalkDirectory, MediaSummary &summary, bool decodeAllFrames) {
	Common::FSList entries;
	if (!directory.getChildren(entries, Common::FSNode::kListAll, false))
		return invalidMedia(directory);

	for (const Common::FSNode &node : entries) {
		const Common::String name = node.getName();
		Common::Error result = Common::kNoError;
		if (node.isDirectory())
			result = verifyDirectory(node, name.equalsIgnoreCase("TD"), summary, decodeAllFrames);
		else if (name.hasSuffixIgnoreCase(".aif"))
			result = verifyAiff(node, summary);
		else if (name.hasSuffixIgnoreCase(".mov"))
			result = verifyMovie(node, tdWalkDirectory && name.equalsIgnoreCase("TDwalk.mov"), summary, decodeAllFrames);
		if (result.getCode() != Common::kNoError)
			return result;
	}
	return Common::kNoError;
}

struct MovieRange {
	int first;
	int last;
};

Common::Error verifyMovieRanges(const Common::FSNode &node, const Common::Array<MovieRange> &ranges,
                                bool walk, MediaSummary &summary) {
	Common::ScopedPtr<Common::SeekableReadStream> file(node.createReadStream());
	if (!file)
		return invalidMedia(node);
	GogMovieDecoder movie;
	if (!movie.loadStream(file.release()))
		return invalidMedia(node);
	const int frames = movie.getFrameCount();
	if (!frames && (walk || !movie.getAudioTrackCount()))
		return invalidMedia(node);

	for (const MovieRange &range : ranges) {
		if (range.first < 0 || range.last < range.first)
			return invalidMedia(node);
		if (frames) {
			// A walk may end one frame beyond its last visual sample.
			if (range.first >= frames || (walk && range.last > frames))
				return invalidMedia(node);
			++summary.visualRanges;
			if (range.last >= frames)
				++summary.rangesWithClippedEnd;
		} else {
			if (Audio::Timestamp(0, range.first, 15) >= movie.getDuration())
				return invalidMedia(node);
			++summary.audioRanges;
		}
	}
	return Common::kNoError;
}

Common::Error verifyAuthoredMovieRanges(const Common::FSNode &data, const Common::Array<Room> &rooms, MediaSummary &summary) {
	Common::HashMap<Common::String, Common::Array<MovieRange>> ranges;
	for (const Room &room : rooms) {
		for (const MovieSegment &segment : room.movieSegments) {
			const char *stem = segment.key < 1000 ? "walk" : "anim";
			const Common::String path = Common::String::format("%s/%s%s.mov", room.archiveTag, room.archiveTag, stem);
			ranges[path].push_back({segment.firstFrame, segment.lastFrame});
		}
		for (const Conversation &actor : room.conversations) {
			const Common::String path = Common::String::format("%s/%s%s.mov",
			                                                  room.archiveTag, room.archiveTag, actor.stem.c_str());
			for (const ConversationClip &clip : actor.clips)
				if (clip.key > 0)
					ranges[path].push_back({clip.firstFrame, clip.lastFrame});
		}
	}
	for (const auto &entry : ranges) {
		const Common::String &path = entry._key;
		const Common::FSNode movie = data.getChild(path.substr(0, 2)).getChild(path.substr(3));
		const Common::Error result = verifyMovieRanges(
		    movie, entry._value, path.hasSuffix("walk.mov"), summary);
		if (result.getCode() != Common::kNoError)
			return result;
	}
	return Common::kNoError;
}

// The original selects caption phases against the QuickTime clock at 15 ticks per second.
int captionBrightness(const NarrativeCue &cue, int tick) {
	const int age = tick - cue.start;
	if (age < 0)
		return -1;
	if (age < cue.fadeIn)
		return age * 100 / cue.fadeIn;
	const int fadeAge = age - cue.fadeIn - cue.hold;
	if (fadeAge < 0)
		return 100;
	if (fadeAge < cue.fadeOut)
		return (cue.fadeOut - fadeAge) * 100 / cue.fadeOut;
	return -1;
}

bool drawCaption(OSystem &system, const Common::Array<MovieCaption> &captions, int tick,
                 Graphics::ManagedSurface &shade, bool &wasVisible) {
	const int top = 344;
	for (const MovieCaption &caption : captions) {
		const int brightness = captionBrightness(caption.cue, tick);
		if (brightness < 0)
			continue;
		const Graphics::Surface &source = caption.image.rawSurface();
		shade.copyFrom(caption.image);
		for (int y = 0; y < shade.h; ++y) {
			for (int x = 0; x < shade.w; ++x) {
				byte r, g, b;
				source.format.colorToRGB(source.getPixel(x, y), r, g, b);
				shade.setPixel(x, y, shade.format.RGBToColor(r * brightness / 100, g * brightness / 100, b * brightness / 100));
			}
		}
		system.copyRectToScreen(shade.getPixels(), shade.pitch, 0, top, shade.w, shade.h);
		wasVisible = true;
		return true;
	}
	if (wasVisible) {
		system.fillScreen(Common::Rect(0, top, shade.w, top + shade.h), shade.format.RGBToColor(0, 0, 0));
		wasVisible = false;
	}
	return false;
}

} // namespace

Common::Error playMovie(const Common::FSNode &node, OSystem &system, MoviePlayback &playback,
                        const MoviePresentation &presentation) {
	Common::ScopedPtr<Common::SeekableReadStream> file(node.createReadStream());
	if (!file || presentation.left >= system.getWidth() || presentation.top >= system.getHeight())
		return invalidMedia(node);
	GogMovieDecoder movie;
	if (!movie.loadStream(file.release()))
		return invalidMedia(node);
	if (!movie.getFrameCount())
		return presentation.allowAudioOnly && movie.getAudioTrackCount() ? Common::kNoError : invalidMedia(node);
	playback = MoviePlayback();
	const uint32 frameCount = movie.getFrameCount();
	playback.totalFrames = frameCount;
	const Graphics::PixelFormat target = system.getScreenFormat();
	movie.setOutputPixelFormat(target);
	const MovieWalk *walk = presentation.walk;
	const int firstFrame = walk ? walk->segments[walk->start].firstFrame : presentation.firstFrame;
	int lastFrame = presentation.lastFrame;
	bool includesAudioTail = false;
	// An original walk record can mark the end of the movie one frame past the last sample.
	if (walk && uint(lastFrame) == frameCount)
		--lastFrame;
	if (!walk && lastFrame >= 0 && uint(lastFrame) >= frameCount && presentation.segmentFrameRate) {
		const uint rate = presentation.segmentFrameRate;
		const Audio::Timestamp end(0, lastFrame + 1, rate);
		const Audio::Timestamp endTolerance(0, lastFrame, rate);
		const Audio::Timestamp visualEnd(0, frameCount, rate);
		const Audio::Timestamp duration = movie.getDuration();
		// The native player finishes at the movie's end when the scripted segment runs longer.
		if (duration < endTolerance)
			debug("Journeyman 3 movie segment: %s ends before scripted frame %d; final visual frame %u",
			      node.getName().c_str(), lastFrame, frameCount - 1);
		if (duration > visualEnd) {
			if (end < duration)
				movie.setEndTime(end);
			includesAudioTail = true;
		}
		lastFrame = frameCount - 1;
	}
	if (lastFrame >= 0) {
		if (firstFrame < 0 || lastFrame < firstFrame || uint(lastFrame) >= frameCount ||
		    (firstFrame && !movie.seekToFrame(firstFrame)))
			return invalidMedia(node);
		playback.totalFrames = lastFrame - presentation.firstFrame + 1;
		if (uint(lastFrame + 1) < frameCount)
			movie.setEndFrame(lastFrame);
	}
	const uint alternateAudioTrack = presentation.alternateAudioTrack;
	const bool selectedAudio = movie.selectAudio(alternateAudioTrack ? alternateAudioTrack : uint(presentation.enableAlternateAudio),
	                                              firstFrame, lastFrame);
	if (alternateAudioTrack && !selectedAudio)
		return invalidMedia(node);
	const uint32 startTime = movie.getTime();
	const uint32 wallStart = system.getMillis();
	Graphics::ManagedSurface captionShade;
	bool captionWasVisible = false;
	bool walkButtonHeld = walk && walk->buttonHeld;
	bool stoppedAtWaypoint = false;
	uint waypoint = walk ? walk->start : 0;
	int expectedFrame = firstFrame;
	if (!presentation.unpaced)
		movie.start();
	while (presentation.unpaced ? playback.shownFrames < playback.totalFrames : !movie.endOfVideo()) {
		Common::Event event;
		while (system.getEventManager()->pollEvent(event)) {
			if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)
				playback.skipped = true;
			if (event.type == Common::EVENT_LBUTTONDOWN || event.type == Common::EVENT_LBUTTONUP) {
				walkButtonHeld = event.type == Common::EVENT_LBUTTONDOWN;
				playback.mouseButtonChanged = true;
				playback.mouseButtonDown = walkButtonHeld;
				playback.mouseButtonPosition = event.mouse;
			}
		}
		playback.canceled = Engine::shouldQuit();
		if (playback.skipped || playback.canceled)
			break;
		if (presentation.onTick)
			(*presentation.onTick)();
		if (!presentation.unpaced && !movie.needsUpdate()) {
			system.delayMillis(CLIP<uint32>(movie.getTimeToNextFrame(), 1, 10));
			continue;
		}

		const Graphics::Surface *frame = movie.decodeNextFrame();
		if (!frame) {
			if (presentation.unpaced)
				return invalidMedia(node);
			system.delayMillis(1);
			continue;
		}
		playback.lastShownFrame = movie.getCurFrame();
		if (lastFrame >= 0 && playback.lastShownFrame != expectedFrame)
			return invalidMedia(node);
		++expectedFrame;
		if (presentation.onFrame)
			(*presentation.onFrame)(playback.lastShownFrame);
		Graphics::Surface *converted = nullptr;
		if (frame->format != target) {
			converted = frame->convertTo(target, frame->format.bytesPerPixel == 1 ? movie.getPalette() : nullptr);
			if (!converted)
				return invalidMedia(node);
			frame = converted;
		}
		if (presentation.lastFrameImage)
			presentation.lastFrameImage->copyFrom(*frame);
		const Graphics::Surface *display = frame;
		Graphics::Surface crop;
		if (!presentation.sourceRect.isEmpty()) {
			Common::Rect area = presentation.sourceRect;
			area.clip(frame->w, frame->h);
			if (!area.isEmpty())
				crop = frame->getSubArea(area);
			display = &crop;
		}
		const int left = MAX<int>(presentation.left, 0);
		const int width = MIN<int>(system.getWidth() - left, display->w);
		const int top = MAX<int>(presentation.top, 0);
		const int height = MIN<int>(system.getHeight() - top, display->h);
		const int x = presentation.left < 0 ? (system.getWidth() - width) / 2 : left;
		const int y = presentation.top < 0 ? (system.getHeight() - height) / 2 : presentation.top;
		if (!playback.shownFrames) {
			// Publish the cleared margins and the first decoded image together.
			if (!presentation.preserveScreen)
				system.fillScreen(target.RGBToColor(0, 0, 0));
			if (presentation.onFirstFrame)
				(*presentation.onFirstFrame)();
		}
		if (width > 0 && height > 0)
			system.copyRectToScreen(display->getBasePtr((display->w - width) / 2, (display->h - height) / 2),
			                        display->pitch, x, y, width, height);
		const int tick = presentation.unpaced ? playback.shownFrames : uint64(movie.getTime()) * 15 / 1000;
		if (presentation.captions && drawCaption(system, *presentation.captions, tick, captionShade, captionWasVisible))
			++playback.captionFrames;
		system.updateScreen();
		if (converted) {
			converted->free();
			delete converted;
		}
		++playback.shownFrames;
		if (walk && playback.lastShownFrame == MIN<int>(walk->segments[waypoint].lastFrame, lastFrame) &&
		    (waypoint + 1 < walk->count || walk->loop)) {
			if (!walkButtonHeld || (walk->forceStop && (*walk->forceStop)(walk->segments[waypoint]))) {
				stoppedAtWaypoint = true;
				break;
			}
			waypoint = (waypoint + 1) % walk->count;
			if (!waypoint) {
				expectedFrame = walk->segments[0].firstFrame;
				if (!movie.seekToFrame(expectedFrame))
					return invalidMedia(node);
			}
		}
	}
	if (presentation.unpaced)
		playback.elapsedMs = uint64(playback.shownFrames) * 1000 / 15;
	else
		playback.elapsedMs = walk && walk->loop ? system.getMillis() - wallStart : movie.getTime() - startTime;
	movie.stop();
	if (includesAudioTail && !playback.skipped && !playback.canceled)
		debug("Journeyman 3 movie audio tail: %u visual frames, %u ms playback",
		      playback.shownFrames, playback.elapsedMs);
	if (!playback.skipped && !playback.canceled && !stoppedAtWaypoint &&
	    (!playback.shownFrames || (lastFrame >= 0 && playback.shownFrames != playback.totalFrames)))
		return invalidMedia(node);
	return Common::kNoError;
}

Common::Error verifyGogMedia(const Common::FSNode &root, const Common::Array<Room> &rooms,
                            MediaSummary &summary, bool decodeAllFrames) {
	if (!testCinepakTrailer())
		return Common::Error(Common::kReadingFailed, "Cinepak trailer self-test");
	const auto suitMovie = root.getChild("data").getChild("AS").getChild("ASanim.mov");
	Common::ScopedPtr<Common::SeekableReadStream> suitFile(suitMovie.createReadStream());
	GogMovieDecoder suit;
	if (!suitFile || !suit.loadStream(suitFile.release()) || !suit.verifySuitAudio())
		return Common::Error(Common::kReadingFailed, "Atlantis suit materialization audio");
	debug("Journeyman 3 suit audio check: materialization track only, later track restored at its authored edit");
	const Common::Error result = verifyDirectory(root.getChild("data"), false, summary, decodeAllFrames);
	if (result.getCode() != Common::kNoError)
		return result;
	const Common::Error archived = verifyDirectory(root.getChild("J3data"), false, summary, decodeAllFrames);
	if (archived.getCode() != Common::kNoError)
		return archived;
	return verifyAuthoredMovieRanges(root.getChild("data"), rooms, summary);
}

} // namespace Journeyman3
