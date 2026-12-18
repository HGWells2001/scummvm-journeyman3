/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "journeyman3/runtime.h"
#include "common/config-manager.h"
#include "audio/audiostream.h"
#include "audio/decoders/aiff.h"
#include "audio/decoders/quicktime.h"
#include "common/algorithm.h"
#include "common/events.h"
#include "common/file.h"
#include "common/memstream.h"
#include "common/ptr.h"
#include "common/system.h"
#include "common/textconsole.h"
#include "common/translation.h"
#include "common/util.h"
#include "engines/dialogs.h"
#include "engines/engine.h"
#include "engines/util.h"
#include "graphics/cursorman.h"
#include "graphics/font.h"
#include "graphics/fontman.h"
#include "gui/message.h"
#include "gui/saveload.h"
#include "image/bmp.h"
#include "image/jpeg.h"
#include "journeyman3/archive.h"
#include "journeyman3/media.h"
#include "journeyman3/panorama.h"
#include <cmath>

namespace Journeyman3 {

namespace {

const int kScreenWidth = 640;
const int kScreenHeight = 480;
enum CursorShape {
	kCursorPan = 0,
	kCursorWalk = 1,
	kCursorWalkFar = 2,
	kCursorPickup = 4,
	kCursorDialogue = 5,
	kCursorPoint = 6,
	kCursorOpenHand = 7,
	kCursorGrip = 8,
	kCursorWalkBlocked = 21
};
const int kViewportTop = 64;
const int kViewportHeight = 280;
const int kViewportBottom = kViewportTop + kViewportHeight;
const Common::Rect kViewport(0, kViewportTop, kScreenWidth, kViewportBottom);
const Common::Rect kItemPreview(248, 364, 424, 472);
const Common::Rect kInventoryPanel(248, 364, 425, 473);
const int kInventoryGridLeft = 170;
const int kInventoryColumns = 5;
const int kInventoryCellWidth = 66;
const int kInventoryCellHeight = 50;
const Common::Rect kIdentityPortrait(32, 364, 168, 459);
const Common::Rect kIdentityDropArea(32, 364, 173, 461);
const int kIdentityGridLeft = 98;
const int kIdentityColumns = 7;
const int kIdentityCellWidth = 66;
const int kIdentityCellHeight = 50;
const int kIdentitySlots = 21;
const Common::Point kIdentityTargetOffset(12, 19);
const Common::Point kPanoramaLineOffset(12, 15);
const Common::Rect kTimePanel(128, 40, 512, 64);
const int kTimeListLeft = 130;
const int kTimeListWidth = 379;
const int kTimeDestinationHeight = 40;
const int kTimeListFullHeight = 1 + 3 * kTimeDestinationHeight;
const int kTimePreviewWidth = 84;
const int kTimePreviewHeight = 38;
const uint kTimeBannerBitmaps[] = {104, 106, 108, 110};
const Common::Rect kArthurHint(554, 364, 579, 389);
const Common::Rect kArthurComment(530, 364, 553, 387);
const Common::Rect kArthurPortrait(496, 388, 600, 460);
const uint kArtifactMaskSize = 460;
const uint kArtifactRowBytes = (kArtifactMaskSize + 7) / 8;
const uint kArtifactReference = 317;
const int kArtifactFirstFlag = 120;
const int kArtifactShapeCount = 12;
const double kRadians = 3.14159265358979323846 / 180.0;

uint32 ambientFadeMillis(int16 duration) {
	return MAX<int>(0, 2 * duration - 1) * 1000 / 30;
}

void blendWhite565(Graphics::ManagedSurface &surface, int percent) {
	const int scale = 100 - percent;
	uint16 red[32], green[64], blue[32];
	for (int i = 0; i < 32; ++i) {
		blue[i] = 31 - 31 * scale / 100 + i * scale / 100;
		red[i] = blue[i] << 11;
	}
	for (int i = 0; i < 64; ++i)
		green[i] = (63 - 63 * scale / 100 + i * scale / 100) << 5;
	for (int y = 0; y < surface.h; ++y) {
		uint16 *row = static_cast<uint16 *>(surface.getBasePtr(0, y));
		for (int x = 0; x < surface.w; ++x) {
			const uint16 pixel = row[x];
			row[x] = red[pixel >> 11] | green[(pixel >> 5) & 63] | blue[pixel & 31];
		}
	}
}

void adjustBrightness565(Graphics::ManagedSurface &surface, int percent, bool protectHighlights) {
	uint16 red[32], green[64], blue[32];
	for (int i = 0; i < 32; ++i) {
		blue[i] = protectHighlights && i < 16 ? i * 100 / percent : MIN(i * percent / 100, 31);
		red[i] = blue[i] << 11;
	}
	for (int i = 0; i < 64; ++i)
		green[i] = (protectHighlights && i < 32 ? i * 100 / percent : MIN(i * percent / 100, 63)) << 5;
	for (int y = 0; y < surface.h; ++y) {
		uint16 *row = static_cast<uint16 *>(surface.getBasePtr(0, y));
		for (int x = 0; x < surface.w; ++x) {
			const uint16 pixel = row[x];
			row[x] = red[pixel >> 11] | green[(pixel >> 5) & 63] | blue[pixel & 31];
		}
	}
}

bool loadGraphBitmap(ImageArchive &archive, Common::SeekableReadStream &file, uint member,
                     const Graphics::PixelFormat &format, Graphics::ManagedSurface &image) {
	Common::ScopedPtr<Common::SeekableReadStream> stream(archive.openMember(file, member));
	Image::BitmapDecoder decoder;
	if (!stream || !decoder.loadStream(*stream) || !decoder.getSurface())
		return false;
	const Graphics::Surface &surface = *decoder.getSurface();
	image.create(surface.w, surface.h, format);
	image.blitFrom(surface, &decoder.getPalette());
	return true;
}

int timeBannerIndex(int16 group) {
	switch (group) {
	case 11: case 21: return 0;
	case 12: case 22: return 1;
	case 13: case 23: return 2;
	case 2: case 3: return 3;
	default: return -1;
	}
}

bool segmentView(const MovieSegment &segment, bool atEnd, double &pitch, double &yaw) {
	const MovieEndpoint &endpoint = atEnd ? segment.end : segment.start;
	if (endpoint.yaw < 0)
		return false;
	const int divisor = atEnd ? 10 : 1000;
	const double pitchFraction = (segment.viewVariant / divisor % 10) / 10.0;
	const double yawFraction = (segment.viewVariant / (divisor / 10) % 10) / 10.0;
	pitch = endpoint.pitch;
	yaw = endpoint.yaw;
	if (pitch >= 1000)
		pitch += pitchFraction - 1000;
	else if (pitch <= -1000)
		pitch += 1000 - pitchFraction;
	if (yaw >= 1000)
		yaw += yawFraction - 1000;
	return true;
}

int movieSegmentIndex(const Room &room, int16 key) {
	for (uint i = 0; i < room.movieSegments.size(); ++i)
		if (room.movieSegments[i].key == key)
			return i;
	return -1;
}

} // namespace

GogRuntime::GogRuntime(const Common::FSNode &root, OSystem &system, const Common::Array<Room> &rooms,
                       const Common::Array<SoundResource> &sounds, const Common::Array<NarrativeCue> &narrativeCues,
                       const Common::Array<TimePosition> &timePositions, const Common::Array<SoundPanPoint> &soundPan,
                       const ArtifactTables &artifacts, const CursorTables &cursors)
	: _root(root), _system(system), _rooms(rooms), _sounds(sounds), _narrativeCues(narrativeCues),
	  _timePositions(timePositions), _soundPan(soundPan), _artifacts(artifacts), _cursorTables(cursors),
	  _previousCursorVisible(CursorMan.isVisible()) {}

GogRuntime::~GogRuntime() {
	if (_draggedIdentity >= 0)
		CursorMan.popCursor();
	if (_cursorInstalled) {
		CursorMan.popCursor();
		if (!_originalCursorLoaded)
			CursorMan.popCursorPalette();
	}
	for (const AmbientTrack &track : _ambientTracks)
		if (track.key)
			_system.getMixer()->stopHandle(track.handle);
	_system.getMixer()->stopHandle(_effectSound);
	_system.getMixer()->stopHandle(_speechSound);
	_system.getMixer()->stopHandle(_arthurCueSound);
	_system.getMixer()->stopHandle(_stingerSound);
	CursorMan.showMouse(_previousCursorVisible);
}

void GogRuntime::initGameScreen() {
	const Graphics::PixelFormat format(2, 5, 6, 5, 0, 11, 5, 0, 0);
	initGraphics(kScreenWidth, kScreenHeight, &format);
	if (!_cursorInstalled) {
		Common::File file;
		ImageArchive archive;
		if (file.open(_root.getChild("graph.arc")) && archive.readIndex(file, ImageKind::kBitmap)) {
			for (uint i = 0; i < CursorTables::kCount; ++i) {
				Graphics::ManagedSurface &cursor = _cursorImages[i];
				if (!loadGraphBitmap(archive, file, i, format, cursor) || cursor.w != 32 || cursor.h != 32)
					cursor.free();
			}
		}
		const Graphics::ManagedSurface &cursor = _cursorImages[kCursorPoint];
		_originalCursorLoaded = cursor.getPixels() != nullptr;
		if (_originalCursorLoaded) {
			CursorMan.pushCursor(cursor.rawSurface(), _cursorTables.hotspotX[kCursorPoint],
			                     _cursorTables.hotspotY[kCursorPoint], format.RGBToColor(255, 255, 255));
			_cursorShape = kCursorPoint;
		} else {
			CursorMan.setDefaultArrowCursor(true);
		}
		_cursorInstalled = true;
	}
	CursorMan.showMouse(_inputLocks <= 0);
}

void GogRuntime::setCursorShape(int16 shape) {
	if (!_originalCursorLoaded || _captureCursorActive || _draggedIdentity >= 0)
		return;
	if (shape >= kCursorPoint && shape <= kCursorPoint + 4) {
		const int16 item = _state.flag(45);
		if (item >= 0 && item < CursorTables::kItemCount)
			shape += 5 * _cursorTables.itemStyle[item];
	}
	if (shape < 0 || shape >= CursorTables::kCount || !_cursorImages[shape].getPixels())
		shape = kCursorPoint;
	if (shape == _cursorShape)
		return;
	const Graphics::ManagedSurface &cursor = _cursorImages[shape];
	CursorMan.replaceCursor(cursor.rawSurface(), _cursorTables.hotspotX[shape], _cursorTables.hotspotY[shape],
	                        cursor.format.RGBToColor(255, 255, 255));
	_cursorShape = shape;
}

int16 GogRuntime::interactionCursor(const Interaction &interaction) {
	const int16 cursor = interaction.spatialWords.back();
	if (cursor >= 0)
		return cursor;
	// A negative walking cursor encodes both a segment and the ordinary arrow to display.
	const int16 limits[] = {-4000, -3000, -2000, -1000};
	for (uint i = 0; i < ARRAYSIZE(limits); ++i) {
		if (cursor >= limits[i])
			continue;
		const int index = movieSegmentIndex(*_room, limits[i] - cursor);
		if (index >= 0 && mustStopWalking(_room->movieSegments[index]))
			return kCursorWalkBlocked;
		return i < 2 ? kCursorWalkFar : kCursorWalk;
	}
	return kCursorPoint;
}

void GogRuntime::updateSceneCursor() {
	if (!_originalCursorLoaded || _inputLocks > 0 || _captureCursorActive || _draggedIdentity >= 0 || !_room)
		return;
	int16 shape = kCursorPoint;
	if (_panning)
		shape = kCursorPan;
	else if (_panoramaLine)
		shape = kCursorGrip;
	else if (inventoryChoiceAt(_mouse) >= 0)
		shape = kCursorPickup;
	else if (identityChoiceAt(_mouse) >= 0)
		shape = kCursorOpenHand;
	else if (_timeDestinations.getPixels() && timeDestinationAvailable(timeDestinationAt(_mouse)))
		shape = kCursorOpenHand;
	else if (!_inventoryGrid.getPixels() && !_identityGrid.getPixels() && !_timeDestinations.getPixels()) {
		if (hasViewport() && !_identities.empty() && kIdentityDropArea.contains(_mouse))
			shape = kCursorOpenHand;
		else if (hasViewport() && !_state.flag(46) && kInventoryPanel.contains(_mouse))
			shape = kCursorPickup;
		else if (hasViewport() && _state.flag(47) && ((_arthurHint && kArthurHint.contains(_mouse)) ||
		         (_arthurComment && kArthurComment.contains(_mouse))))
			shape = kCursorDialogue;
		else if (timePanelEnabled() && kTimePanel.contains(_mouse))
			shape = kCursorOpenHand;
		else if (const Node *node = findNode(*_room, _node)) {
			const Interaction *hit = hitTest(*node);
			const bool panoramaArea = _panorama.getPixels() && kViewport.contains(_mouse);
			if (hit && (!panoramaArea || !hit->actions.empty()))
				shape = interactionCursor(*hit);
			else if (panoramaArea)
				shape = kCursorPan;
		}
	}
	setCursorShape(shape);
}

GogRuntime::Result GogRuntime::enter(int16 group, int16 room, int16 node) {
	if (_depth >= 64)
		return Result::kInvalid;
	const Room *destination = findRoom(_rooms, group, room);
	const Node *entry = destination ? findNode(*destination, node) : nullptr;
	if (!entry)
		return Result::kInvalid;

	_panning = false;
	_timePanelHeld = false;
	_timeDestinations.free();
	_inventoryGrid.free();
	_swayPeriod = 0;
	_room = destination;
	_node = node;
	_arthurHint = _arthurComment = _pendingArthurHint = 0;
	_arthurAutoHintAvailable = true;
	_overlays.clear();
	_artifactCondition = 0;
	_movieSourceRoom = nullptr;
	_lightCues.clear();
	_lightning = {};
	_lightningStrength = 0;
	_lightningFlicker = false;
	_state.setFlag(22, 100);
	_state.setFlag(23, 1);
	_state.setFlag(40, 0);
	_state.setFlag(46, 0);
	_state.setFlag(49, group);
	_state.setFlag(50, node < 128 ? node : 0);
	_state.setFlag(51, room);
	++_entered;
	++_depth;
	const Result result = dispatchRules(*entry);
	--_depth;
	return result;
}

GogRuntime::Result GogRuntime::executeHostAction(const Action &action, ScriptState &state) {
	const uint code = action.code();
	const int16 a = action.words[0], b = action.words[1], c = action.words[2];
	switch (code) {
	case 1:
	case 3:
	case 4:
	case 5:
	case 9:
	case 10:
		return loadImage(action);
	case 2:
		if (action.arity() != 2 || !_panorama.getPixels())
			return Result::kInvalid;
		_panoramaPitch = a;
		_panoramaYaw = b;
		return Result::kContinue;
	case 6:
	case 7:
	case 8:
	case 11:
		return loadImage(action);
	case 12: {
		if (action.arity() != 6 || a != 1 || b <= 0 || b >= 2048 || !_backgroundInViewport ||
		    c < 0 || action.words[3] < 0 || action.words[4] <= 0 || action.words[5] <= 0 ||
		    c + action.words[4] > _background.w || action.words[3] + action.words[5] > _background.h ||
		    action.words[4] > _artifactTexture.w || action.words[5] > _artifactTexture.h)
			return Result::kInvalid;
		_artifactCondition = b;
		_artifactRect = Common::Rect(c, action.words[3], c + action.words[4], action.words[3] + action.words[5]);
		return Result::kContinue;
	}
	case 13:
		if (action.arity() != 3 || c < 0)
			return Result::kInvalid;
		if (_lightCues.size() < 5)
			_lightCues.push_back(LightCue{a, b, c});
		return Result::kContinue;
	case 14:
		if (action.arity() != 3 || c < 0 || (c > 0 && c < 7))
			return Result::kInvalid;
		_swayAmplitude = a / 100.0;
		_swayDirection = b;
		_swayPeriod = c ? c * 15 / 100 : 86;
		_swayStart = _system.getMillis();
		return Result::kContinue;
	case 15: {
		if (action.arity() != 6 || a <= 0 || b < a || c <= 0 || action.words[3] < c ||
		    action.words[4] <= 0 || action.words[5] < action.words[4])
			return Result::kInvalid;
		_lightning = Lightning{a, b, c, action.words[3], action.words[4], action.words[5]};
		const uint32 tick = uint64(_system.getMillis() - _timeOrigin) * 30 / 1000;
		if (_lightningNextTick > tick + b * 30)
			_lightningNextTick = tick + randomInclusive(a * 30, b * 30);
		_lightningDuration = randomInclusive(_lightning.minDuration, _lightning.maxDuration);
		return Result::kContinue;
	}
	case 16:
	case 17:
		if (action.arity())
			return Result::kInvalid;
		state.setFlag(46, code == 16);
		return Result::kContinue;
	case 18:
		if (a == 34) {
			_arthurHint = _arthurComment = 0;
			state.setFlag(a, 1);
			return Result::kContinue;
		}
		// Native flag 30 controls availability of the Save Game command.
		if (a != 30)
			return Result::kUnsupported;
		state.setFlag(a, 1);
		return Result::kContinue;
	case 19:
		// Native flag 43 releases the interaction latch after its blocking actions.
		if (a != 43)
			return Result::kUnsupported;
		_panning = false;
		state.setFlag(a, 0);
		return Result::kContinue;
	case 32:
		if (action.arity() != 2)
			return Result::kInvalid;
		_pitch = a;
		_yaw = b;
		present();
		return Result::kContinue;
	case 33: {
		if (action.arity() != 3 || a <= 0 || a >= 2048 || c < b)
			return Result::kInvalid;
		state.setFlag(a, randomInclusive(b, c));
		return Result::kContinue;
	}
	case 35:
	case 36:
	case 37: {
		const int flag = code == 37 ? a + _node / 100 : a;
		if (action.arity() != 1 || flag <= 0 || flag >= 2048)
			return Result::kInvalid;
		const int value = code == 35 ? _node / 100 : code == 36 ? _node % 100 : 1;
		state.setFlag(flag, value);
		return Result::kContinue;
	}
	case 38:
		return action.arity() == 1 ? grantIdentity(a) : Result::kInvalid;
	case 39:
		return action.arity() == 1 ? removeIdentity(a) : Result::kInvalid;
	case 40:
		return action.arity() == 2 ? replaceIdentity(a, b) : Result::kInvalid;
	case 54:
	case 55:
		if (action.arity() != (code == 54 ? 1u : 2u))
			return Result::kInvalid;
		return state.flag(45) == a || (code == 55 && state.flag(45) == b) ? Result::kContinue : Result::kReturn;
	case 56:
	case 57:
	case 58: {
		if (action.arity() != (code == 58 ? 4u : 2u))
			return Result::kInvalid;
		const int pitch = int(_pitch);
		if (code != 56 && (pitch < a || pitch > b))
			return Result::kReturn;
		if (code == 57)
			return Result::kContinue;
		const int minYaw = code == 56 ? a : c;
		const int maxYaw = code == 56 ? b : action.words[3];
		const int yaw = int(_yaw);
		const bool inRange = minYaw <= maxYaw ? yaw >= minYaw && yaw <= maxYaw : yaw >= minYaw || yaw <= maxYaw;
		return inRange ? Result::kContinue : Result::kReturn;
	}
	case 41:
		return action.arity() == 5 ? dragPanoramaLine(Common::Point(a, b), c, action.words[3], action.words[4]) : Result::kInvalid;
	case 42:
	case 43:
		return action.arity() == 1 ? collectItem(a, code == 43) : Result::kInvalid;
	case 44:
		if (action.arity() != 1)
			return Result::kInvalid;
		for (uint index = 0; index < _inventory.size(); ++index) {
			if (_inventory[index] == a) {
				_inventory.remove_at(index);
				break;
			}
		}
		return Result::kContinue;
	case 59: {
		if (action.arity() != 4)
			return Result::kInvalid;
		if (!_panorama.getPixels())
			return Result::kReturn;
		const PanoramaProjection projection = panoramaProjection();
		for (uint word = 0; word < 4; word += 2) {
			ProjectionPoint point;
			if (!projection.screenPoint(action.words[word], action.words[word + 1], point))
				return Result::kReturn;
			const int x = int(round(point.x));
			const int y = int(round(point.y)) + 4;
			if (x <= 0 || x >= kViewport.width() || y <= 0 || y >= kViewport.height())
				return Result::kReturn;
		}
		return Result::kContinue;
	}
	case 60:
		if (action.arity() != 4)
			return Result::kInvalid;
		return a <= _mouse.x && _mouse.x <= c && b <= _mouse.y && _mouse.y <= action.words[3] ?
		       Result::kContinue : Result::kReturn;
	case 61:
		if (action.arity() != 1 || !_room)
			return Result::kInvalid;
		_movieSourceRoom = findRoom(_rooms, _room->group, a);
		return _movieSourceRoom ? Result::kContinue : Result::kInvalid;
	case 62:
	case 63: {
		const uint offset = code == 63 ? 1 : 0;
		if (action.arity() <= offset)
			return Result::kInvalid;
		if (offset)
			_movieFallbackRoom = a;
		_movieFallbackNodes.clear();
		for (uint i = offset; i < action.arity(); ++i)
			_movieFallbackNodes.push_back(action.words[i]);
		return Result::kContinue;
	}
	case 64:
	case 66:
	case 67:
	case 89:
	case 90:
	case 91:
	case 94:
	case 95:
		return playMovieSegment(action);
	case 96: {
		if (action.arity() != 4)
			return Result::kInvalid;
		state.setFlag(14, 1);
		const Result result = playConversation(action);
		state.setFlag(14, 0);
		return result == Result::kContinue ? setAmbience(100, ambientFadeMillis(15)) : result;
	}
	case 97:
		if (action.arity() != 1 || a <= 0)
			return Result::kInvalid;
		_conversation.menu = a;
		return Result::kContinue;
	case 98:
		if (action.arity() != 2)
			return Result::kInvalid;
		_conversation.firstClip = a;
		_conversation.repeatClip = b;
		return Result::kContinue;
	case 99:
		if (action.arity())
			return Result::kInvalid;
		_conversation.stop = true;
		return Result::kContinue;
	case 100:
		_identityTargetList = &action;
		return Result::kContinue;
	case 101:
		if (action.arity() != 1 || a <= 0)
			return Result::kInvalid;
		_conversation.departure = a;
		return Result::kContinue;
	case 102:
		if (action.arity() != 3 || ((a || b || c) && (a <= 0 || !b || c <= 0)))
			return Result::kInvalid;
		_conversation.room = a;
		_conversation.node = b;
		_conversation.arrival = c;
		return Result::kContinue;
	case 103:
	case 104:
	case 105:
	case 106:
		if (action.arity() != (code == 103 || code == 106 ? 2u : 1u) || a < 0 || a >= 2048 ||
		    b < 0 || (code == 103 && b >= 2048) || (code == 106 && (!a || !b || a + b > 2048)))
			return Result::kInvalid;
		if (code == 103 || code == 104)
			_conversation.departureCue = a;
		if (code != 104) {
			_conversation.arrivalCue = code == 103 ? b : a;
			_conversation.arrivalCueCount = code == 106 ? b : 0;
		}
		return Result::kContinue;
	case 107:
		return action.arity() == 0 ? playConversationTravel() : Result::kInvalid;
	case 65:
	case 68:
	case 69:
	case 70:
	case 71:
		return walkMovieSegments(action);
	case 72:
	case 73:
		if (action.arity())
			return Result::kInvalid;
		if (code == 72) {
			if (!_room)
				return Result::kInvalid;
			const Result loaded = enter(_room->group, _room->key, _node);
			if (loaded != Result::kContinue)
				return loaded;
		}
		updateAmbience();
		present();
		return Result::kContinue;
	case 74:
	case 75:
	case 76: {
		if (!_room || action.arity() != code - 73)
			return Result::kInvalid;
		const int16 group = code == 76 && a ? a : _room->group;
		const int16 roomOperand = code == 76 ? b : code == 75 ? a : 0;
		const int16 room = roomOperand ? roomOperand : _room->key;
		const int16 node = code == 76 ? c : code == 75 ? b : a;
		if (node < 0)
			return Result::kUnsupported;
		return enter(group, room, node ? node : _node);
	}
	case 79:
		return action.arity() == 1 ? jumpToTimeZone(a) : Result::kInvalid;
	case 80:
		return action.arity() == 0 ? playTimeDeparture() : Result::kInvalid;
	case 81:
		return action.arity() == 0 ? playTimeArrival() : Result::kInvalid;
	case 82: {
		if (action.arity() != 2 || !_room)
			return Result::kInvalid;
		const Room *room = a ? findRoom(_rooms, _room->group, a) : _room;
		const int16 node = b ? b : _node;
		if (!room || !findNode(*room, node))
			return Result::kInvalid;
		const auto position = Common::find_if(_timePositions.begin(), _timePositions.end(), [room](const TimePosition &entry) {
			return entry.group == room->group;
		});
		if (position == _timePositions.end())
			return Result::kInvalid;
		captureTimePreview(room->group);
		_room = room;
		_node = node;
		*position = TimePosition{room->group, room->key, node, float(_pitch), float(_yaw), state.flag(45)};
		state.setFlag(38, 1);
		return Result::kContinue;
	}
	case 83:
	case 84:
		if (action.arity() != (code == 83 ? 1u : 0u) || a < 0)
			return Result::kInvalid;
		return waitForInputOrTime(uint32(a) * 1000 / 30, code == 84) ? Result::kContinue : Result::kHalt;
	case 85:
		return action.arity() == 1 ? waitForCondition(a) : Result::kInvalid;
	case 88:
		return action.arity() == 2 ? alignView(a, b) : Result::kInvalid;
	case 86:
		return action.arity() == 1 && _room ? runRoomScript(_room->group, _room->key, a) : Result::kInvalid;
	case 87:
		return action.arity() == 1 ? runRoomScript(1, 1, a) : Result::kInvalid;
	case 108: {
		if (!_room || !hasViewport() || action.arity() != 5)
			return Result::kInvalid;
		const int16 bottom = action.words[3], track = action.words[4];
		if (a < 0 || b < 0 || c <= a || c > kViewport.width() || bottom <= b || bottom > kViewport.height() || track <= 0)
			return Result::kInvalid;
		const Result alignment = alignView(8.1, 263.25);
		if (alignment != Result::kContinue)
			return alignment;
		MoviePresentation presentation;
		presentation.sourceRect = Common::Rect(a, b, c, bottom);
		presentation.left = a;
		presentation.top = kViewportTop + b;
		presentation.preserveScreen = true;
		presentation.alternateAudioTrack = track;
		const Common::Functor0Mem<void, GogRuntime> ambience(this, &GogRuntime::updateAmbience);
		presentation.onTick = &ambience;
		const auto directory = _root.getChild("data").getChild(_room->archiveTag);
		const Common::String movie = Common::String::format("%swheels.mov", _room->archiveTag);
		MoviePlayback playback;
		if (playGameMovie(directory.getChild(movie), playback, presentation).getCode() != Common::kNoError)
			return Result::kInvalid;
		if (playback.canceled)
			return Result::kHalt;
		debug("Journeyman 3 wheel movie: %s, audio track %d, %u/%u frames", movie.c_str(), track,
		      playback.shownFrames, playback.totalFrames);
		return Result::kContinue;
	}
	case 109:
		return action.arity() == 2 ? captureIdentity(a, b) : Result::kInvalid;
	case 110: {
		if (action.arity() != 2 || !_room)
			return Result::kInvalid;
		const Room *room = a ? findRoom(_rooms, _room->group, a) : _room;
		return room ? prepareAmbience(*room, b ? b : _node) : Result::kInvalid;
	}
	case 111:
		return action.arity() == 1 && a >= 0 ? setAmbience(100, ambientFadeMillis(a)) : Result::kInvalid;
	case 112:
		return action.arity() == 2 && a >= 0 && a <= 100 && b >= 0 ?
		       setAmbience(a, ambientFadeMillis(b)) : Result::kInvalid;
	case 114:
		return action.arity() == 1 && a >= 0 ? applyAmbience(100, ambientFadeMillis(a)) : Result::kInvalid;
	case 115:
	case 117:
	case 118:
	case 119:
	case 120:
	case 121:
	case 122: {
		const bool stinger = code >= 119;
		const uint arity = code == 118 || code == 121 ? 4 : code == 117 || code == 120 ? 3 : 2;
		if (!_selectingAmbience || action.arity() != arity || b < -100 || b > 100 ||
		    (!stinger && _ambientPlan.size() >= 2))
			return Result::kUnsupported;
		const int16 angle = code == 122 ? -999 : arity >= 3 ? c : 0;
		const int16 pan = arity == 4 ? action.words[3] : arity == 3 || code == 122 ? 85 : 0;
		if (pan < 0 || pan > 100)
			return Result::kUnsupported;
		const AmbientCue cue{a, int16(!b && !stinger ? 1 : ABS(int(b))), angle, pan, b < 0};
		if (stinger)
			_ambientStingerPlan = cue;
		else
			_ambientPlan.push_back(cue);
		return Result::kContinue;
	}
	case 127:
	case 128: {
		const bool directional = code == 127;
		const int16 pan = directional ? action.words[3] : 0;
		if (action.arity() != (directional ? 4u : 1u) || a <= 0 || a >= 2048 ||
		    (directional && (b < 0 || b > 100 || pan < 0 || pan > 100)))
			return Result::kInvalid;
		if (!playEffect(a)) {
			debug("Journeyman 3 optional effect unavailable: cue %d", a);
			return Result::kContinue;
		}
		if (directional) {
			_system.getMixer()->setChannelVolume(_effectSound, Audio::Mixer::kMaxChannelVolume * b / 100);
			positionAmbientSound(_effectSound, c, pan);
		}
		state.setFlag(a, 1);
		return Result::kContinue;
	}
	case 129:
	case 126:
		return action.arity() == 1 ? startSpeech(a) : Result::kInvalid;
	case 125: {
		if (action.arity() != 1)
			return Result::kInvalid;
		const Result result = startSpeech(a);
		return result == Result::kContinue ? waitForCondition(27) : result;
	}
	case 130:
	case 131:
		if (action.arity() != 1 || a < 0 || a >= 2048)
			return Result::kInvalid;
		if (state.flag(a) || (code == 130 && (!_speechIsHint || _arthurRuleDepth) &&
		                      _system.getMixer()->isSoundHandleActive(_speechSound)))
			return Result::kContinue;
		if (arthurMode() == ArthurMode::kQuiet) {
			_pendingArthurHint = a;
			return Result::kContinue;
		}
		return startSpeech(a);
	case 132:
		if (action.arity())
			return Result::kInvalid;
		_system.getMixer()->stopHandle(_speechSound);
		refreshSpeechState();
		return Result::kContinue;
	case 133:
	case 134:
	case 135:
	case 136: {
		const bool limited = code == 134 || code == 136;
		if (action.arity() != (limited ? 4u : 1u) || a < 0 || a >= 2048)
			return Result::kInvalid;
		if (limited) {
			const int tolerance = action.words[3];
			const double yawDelta = fmod(_yaw - c + 720.0, 360.0);
			if (ABS(int(_pitch - b)) >= tolerance / 2 || int(MIN(yawDelta, 360.0 - yawDelta)) >= tolerance)
				return Result::kContinue;
		}
		if (!state.flag(a)) {
			if (code <= 134)
				_arthurHint = a;
			else
				_arthurComment = a;
		}
		return Result::kContinue;
	}
	case 137:
		return action.arity() == 1 ? runArthurRules(a) : Result::kInvalid;
	case 138:
	case 140:
		if (action.arity())
			return Result::kInvalid;
		_arthurHint = _arthurComment = 0;
		return code == 140 ? equipIdentity(state.flag(44)) : Result::kContinue;
	case 139:
		if (action.arity() != 1 || a <= 0 || a >= 2048)
			return Result::kInvalid;
		if (!state.flag(a) && arthurMode() != ArthurMode::kQuiet) {
			state.setFlag(a, 1);
			state.setFlag(25, 1);
			state.setFlag(26, 1);
		}
		return Result::kContinue;
	case 141:
	case 143: {
		if (action.arity() != 1 || a < 0)
			return Result::kInvalid;
		const Result result = setAmbience(code == 141 ? 0 : 100, uint32(a / 2) * 1000 / 30);
		if (result != Result::kContinue)
			return result;
		_pictureEnabled = code == 143;
		if (!_pictureEnabled && !_movieFrameVisible) {
			_system.fillScreen(_system.getScreenFormat().RGBToColor(0, 0, 0));
			_system.updateScreen();
		} else if (_pictureEnabled && a) {
			// An immediate enable prepares rendering for the next image or movie.
			present();
		}
		return Result::kContinue;
	}
	case 142:
		if (action.arity() != 1 || a != 0)
			return Result::kUnsupported;
		_system.fillScreen(_system.getScreenFormat().RGBToColor(0, 0, 0));
		_system.updateScreen();
		_movieFrameVisible = false;
		return Result::kContinue;
	case 146:
		if (action.arity())
			return Result::kInvalid;
		if (!hasViewport())
			return Result::kContinue;
		if (!loadInterfacePanels())
			return Result::kInvalid;
		present();
		return Result::kContinue;
	case 150:
	case 153:
	case 154:
	case 155: {
		if (action.arity())
			return Result::kInvalid;
		switch (code) {
		case 150: _menuCommand = MenuCommand::kQuit; break;
		case 153: _menuCommand = MenuCommand::kLoad; break;
		case 154: _menuCommand = MenuCommand::kOptions; break;
		case 155: _menuCommand = MenuCommand::kTitle; break;
		}
		return Result::kContinue;
	}
	case 151:
	case 152:
		if (action.arity())
			return Result::kInvalid;
		_inputLocks += code == 151 ? 1 : -1;
		CursorMan.showMouse(_inputLocks <= 0);
		return Result::kContinue;
	case 156:
		if (action.arity() || !_room)
			return Result::kInvalid;
		return showTimeBanner();
	case 157: {
		if (action.arity())
			return Result::kInvalid;
		present();
		const Graphics::Surface *screen = _system.lockScreen();
		if (!screen)
			return Result::kInvalid;
		_transitionThumbnail.create(163, 73, screen->format);
		_transitionThumbnail.blitFrom(*screen, kViewport, _transitionThumbnail.getBounds());
		_system.unlockScreen();
		return Result::kContinue;
	}
	case 158:
		return playNarrative(action);
	case 160:
	case 161:
		return playLogo(action);
	case 162:
		return action.arity() == 1 ? playArthurMovie(a) : Result::kInvalid;
	case 163:
		if (action.arity() != 1 || !loadArtifactMasks())
			return Result::kInvalid;
		_artifactXor = a != 0;
		return Result::kContinue;
	case 164:
		if (action.arity())
			return Result::kInvalid;
		_artifactMasks.clear();
		_artifactTexture.free();
		_artifactCondition = 0;
		return Result::kContinue;
	case 165:
	case 166:
	case 167:
	case 168: {
		if (action.arity() != 1 || a < kArtifactFirstFlag || a >= kArtifactFirstFlag + 3)
			return Result::kInvalid;
		const int flag = state.flag(a) ? a : a + 3;
		const int shape = state.flag(flag);
		if (shape < 0 || shape > kArtifactShapeCount)
			return Result::kInvalid;
		state.setFlag(flag, _artifacts.rotations[shape][code - 165]);
		if (state.flag(137) < 50)
			state.setFlag(137, state.flag(137) + 1);
		return Result::kContinue;
	}
	case 169:
		if (action.arity() != 1 || a <= 0 || a >= 2048 || _artifactMasks.empty())
			return Result::kInvalid;
		state.setFlag(a, artifactsMatch());
		return Result::kContinue;
	case 171:
	case 172:
	case 173:
		// The GOG data is already available in one directory. The original
		// disc check and drive bookkeeping require no drive changes here.
		return action.arity() == 0 ? Result::kContinue : Result::kInvalid;
	case 174:
		// The GOG action's callback at 0x415d60 returns immediately.
		return action.arity() == 1 ? Result::kContinue : Result::kInvalid;
	default:
		return Result::kUnsupported;
	}
}

GogRuntime::Result GogRuntime::loadImage(const Action &action) {
	const uint code = action.code();
	const bool background = code == 3 || code == 4;
	const bool panorama = code == 1;
	const bool indexedOverlay = code == 11;
	const bool oneShotOverlay = code == 7 || code == 8;
	const bool animatedOverlay = code == 5 || code == 6 || oneShotOverlay || code == 9 || indexedOverlay;
	const bool conditionalOverlay = code == 6 || oneShotOverlay || code == 10 || indexedOverlay;
	if (!_room || action.arity() != (conditionalOverlay ? 2u : 1u) ||
	    (!background && !panorama && _overlays.size() >= 20))
		return Result::kInvalid;

	Common::File file;
	ImageArchive archive;
	if (!file.open(Common::FSNode(gogNodeArchivePath(_root.getPath(), _room->archiveTag))) ||
	    !archive.readIndex(file, ImageKind::kJpeg))
		return Result::kInvalid;
	const int index = archive.findImage(action.words[0]);
	if (index < 0)
		return Result::kInvalid;
	const NodeImage *image = archive.nodeImage(index);
	Common::ScopedPtr<Common::SeekableReadStream> stream(archive.openMember(file, index));
	Image::JPEGDecoder decoder;
	const Graphics::PixelFormat format = _system.getScreenFormat();
	decoder.setOutputPixelFormat(format);
	if (!stream || !decoder.loadStream(*stream) || !decoder.getSurface())
		return Result::kInvalid;

	const Graphics::Surface &surface = *decoder.getSurface();
	if (panorama) {
		if (surface.w != surface.h * 2)
			return Result::kUnsupported;
		_panorama.create(surface.w, surface.h, format);
		_panorama.blitFrom(surface);
		_panoramaView.create(kScreenWidth, kViewportHeight, format);
		_imageStart = _system.getMillis();
		// The original panorama loader also uses the archive angles to rotate the sphere.
		_panoramaPitch = image->x;
		_panoramaYaw = image->y;
		_pitch = image->x;
		_yaw = image->y;
		_background.free();
		_backgroundInViewport = false;
		_backgroundKey = action.words[0];
	} else if (background) {
		if (surface.w != kScreenWidth || surface.h != (code == 3 ? kViewportHeight : kScreenHeight))
			return Result::kUnsupported;
		_panorama.free();
		_panoramaComposite.free();
		_panoramaView.free();
		_backgroundInViewport = code == 3;
		_background.create(surface.w, surface.h, format);
		_background.blitFrom(surface);
		_imageStart = _system.getMillis();
		_backgroundKey = action.words[0];
	} else {
		Overlay overlay;
		overlay.image.create(surface.w, surface.h, format);
		overlay.image.blitFrom(surface);
		overlay.position = Common::Point(image->x, image->y);
		overlay.condition = conditionalOverlay ? action.words[1] : 1;
		overlay.frames = animatedOverlay ? MAX<int>(image->frames, 1) : 1;
		overlay.frameRate = animatedOverlay ? MAX<int>(image->frameRate, 0) : 0;
		overlay.oneShot = oneShotOverlay;
		overlay.signedDirection = code == 8;
		overlay.indexed = indexedOverlay;
		if (surface.w % overlay.frames || ((overlay.oneShot || overlay.indexed) &&
		    (overlay.condition <= 0 || overlay.condition >= 2048 || overlay.frames < 2)) ||
		    (overlay.oneShot && !overlay.frameRate))
			return Result::kInvalid;
		_overlays.push_back(Common::move(overlay));
	}
	if (!_movieFrameVisible)
		present();
	return Result::kContinue;
}

bool GogRuntime::loadArtifactMasks() {
	if (!_artifactMasks.empty())
		return true;
	Common::File file;
	ImageArchive archive;
	if (!file.open(_root.getChild("graph.arc")) || !archive.readIndex(file, ImageKind::kBitmap))
		return false;
	Common::Array<Common::Array<byte>> masks;
	for (uint index = 0; index <= 3 * kArtifactShapeCount; ++index) {
		Common::ScopedPtr<Common::SeekableReadStream> stream(archive.openMember(file, kArtifactReference + index));
		Graphics::ManagedSurface bitmap;
		if (!stream || !decodeMonochromeBitmap(*stream, bitmap) ||
		    bitmap.w != kArtifactMaskSize || bitmap.h != kArtifactMaskSize)
			return false;
		Common::Array<byte> packed(kArtifactRowBytes * kArtifactMaskSize, 0);
		for (uint y = 0; y < kArtifactMaskSize; ++y) {
			const byte *row = static_cast<const byte *>(bitmap.getBasePtr(0, y));
			for (uint x = 0; x < kArtifactMaskSize; ++x)
				packed[y * kArtifactRowBytes + x / 8] |= row[x] << (7 - x % 8);
		}
		masks.push_back(Common::move(packed));
	}
	if (!loadGraphBitmap(archive, file, kArtifactReference + 3 * kArtifactShapeCount + 1,
	                     _system.getScreenFormat(), _artifactTexture))
		return false;
	_artifactMasks.swap(masks);
	return true;
}

void GogRuntime::selectArtifactMasks(const byte *(&masks)[3]) const {
	for (uint slot = 0; slot < ARRAYSIZE(masks); ++slot) {
		const int shape = _state.flag(kArtifactFirstFlag + slot);
		masks[slot] = nullptr;
		if (shape <= 0 || shape > kArtifactShapeCount)
			continue;
		const uint mapped = slot == 0 ? _artifacts.first[shape] : slot == 2 ? _artifacts.last[shape] : shape;
		if (mapped > 0 && mapped <= kArtifactShapeCount)
			masks[slot] = _artifactMasks[slot * kArtifactShapeCount + mapped].data();
	}
}

byte GogRuntime::combineArtifactByte(const byte *const (&masks)[3], uint index) const {
	const byte first = masks[0] ? masks[0][index] : 0;
	const byte second = masks[1] ? masks[1][index] : 0;
	const byte third = masks[2] ? masks[2][index] : 0;
	return _artifactXor ? first ^ second ^ third : first | second | third;
}

bool GogRuntime::artifactsMatch() const {
	const byte *masks[3];
	selectArtifactMasks(masks);
	const auto &expected = _artifactMasks.front();
	for (uint y = 0; y < kArtifactMaskSize; ++y) {
		// The original comparison skips the final packed byte of each row.
		for (uint x = 0; x < kArtifactRowBytes - 1; ++x) {
			const uint index = y * kArtifactRowBytes + x;
			if (combineArtifactByte(masks, index) != expected[index])
				return false;
		}
	}
	return true;
}

void GogRuntime::drawArtifactMask(Graphics::ManagedSurface &buffer) {
	bool enabled;
	if (!_artifactCondition || !_state.testCondition(_artifactCondition, enabled) || !enabled)
		return;
	const byte *masks[3];
	selectArtifactMasks(masks);
	const uint width = _artifactRect.width(), height = _artifactRect.height();
	for (uint y = 0; y < height; ++y) {
		const uint row = (kArtifactMaskSize - 1 - y * kArtifactMaskSize / height) * kArtifactRowBytes;
		const auto *texture = static_cast<const uint16 *>(_artifactTexture.getBasePtr(0, y));
		auto *output = static_cast<uint16 *>(buffer.getBasePtr(_artifactRect.left, _artifactRect.top + y));
		for (uint x = 0; x < width; ++x) {
			const uint column = x * kArtifactMaskSize / width;
			if (texture[x] && (combineArtifactByte(masks, row + column / 8) & (0x80 >> (column % 8))))
				output[x] = texture[x];
		}
	}
}

GogRuntime::Result GogRuntime::selectAmbience(const Room &room, int16 key) {
	for (const NodeRuleEntry &entry : room.ambience) {
		for (int16 entryKey : entry.keys) {
			if (entryKey != key)
				continue;
			uint failed = 0;
			const Result result = _state.runRules(entry.rules, failed, this);
			if (result != Result::kContinue) {
				warning("Journeyman 3: ambient action %u in scene %d/%d/%d", failed, room.group, room.key, key);
				return result;
			}
			break;
		}
	}
	return Result::kContinue;
}

const SoundResource *GogRuntime::findSound(int16 key) const {
	for (const SoundResource &sound : _sounds)
		if (sound.key == key)
			return &sound;
	return nullptr;
}

Common::String GogRuntime::soundFilename(int16 key) const {
	const SoundResource *sound = findSound(key);
	return sound ? sound->stem + ".aif" : Common::String();
}

Audio::RewindableAudioStream *GogRuntime::openSound(const Common::FSNode &directory, int16 key,
                                                  bool lowerCase) const {
	Common::String name = soundFilename(key);
	if (name.empty())
		return nullptr;
	if (lowerCase)
		name.toLowercase();
	Common::SeekableReadStream *file = directory.getChild(name).createReadStream();
	return file ? Audio::makeAIFFStream(file, DisposeAfterUse::YES) : nullptr;
}

bool GogRuntime::playEffect(int16 key) {
	Audio::RewindableAudioStream *sound = openSound(_root.getChild("J3data"), key, true);
	if (!sound)
		return false;
	Audio::Mixer *mixer = _system.getMixer();
	mixer->stopHandle(_effectSound);
	mixer->playStream(Audio::Mixer::kSFXSoundType, &_effectSound, sound);
	return true;
}

GogRuntime::Result GogRuntime::startSpeech(int16 key, bool optionalHint) {
	if (!key)
		return Result::kContinue;
	if (!_room || _room->dialogueDirectory.empty() || key < 0 || key >= 2048)
		return Result::kInvalid;
	Audio::Mixer *mixer = _system.getMixer();
	if (_speechKey == key && _speechIsHint == optionalHint && mixer->isSoundHandleActive(_speechSound))
		return Result::kContinue;
	const auto directory = _root.getChild("data").getChild(_room->dialogueDirectory);
	Audio::RewindableAudioStream *sound = openSound(directory, key, false);
	if (!sound)
		return Result::kInvalid;
	mixer->stopHandle(_speechSound);
	mixer->playStream(Audio::Mixer::kSpeechSoundType, &_speechSound, sound);
	_speechKey = key;
	_speechIsHint = optionalHint;
	if (_pendingArthurHint == key)
		_pendingArthurHint = 0;
	_state.setFlag(key, 1);
	refreshSpeechState();
	debug("Journeyman 3 speech: cue %d, directory %s, clip %s",
	      key, _room->dialogueDirectory.c_str(), soundFilename(key).c_str());
	return Result::kContinue;
}

void GogRuntime::refreshSpeechState() {
	// A hint requested through the JumpSuit can play while the scene runs.
	_state.setCombinedState(!_speechIsHint && _system.getMixer()->isSoundHandleActive(_speechSound), 0);
}

GogRuntime::Result GogRuntime::waitForCondition(int16 condition) {
	const bool waitsForOverlay = Common::find_if(_overlays.begin(), _overlays.end(), [condition](const Overlay &overlay) {
		return overlay.oneShot && overlay.condition == condition;
	}) != _overlays.end();
	uint32 lastRender = _system.getMillis() - 33;
	for (;;) {
		refreshSpeechState();
		bool waiting;
		if (!_state.testCondition(condition, waiting))
			return Result::kInvalid;
		if (!waiting)
			return Result::kContinue;

		Common::Event event;
		while (_system.getEventManager()->pollEvent(event)) {
			trackInput(event);
			if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE) {
				if (condition == 27) {
					_system.getMixer()->stopHandle(_speechSound);
					refreshSpeechState();
				}
				return Result::kContinue;
			}
		}
		if (Engine::shouldQuit())
			return Result::kHalt;
		updateAmbience();
		const uint32 now = _system.getMillis();
		if (waitsForOverlay && now - lastRender >= 33) {
			lastRender = now;
			present();
		}
		_system.delayMillis(10);
	}
}

GogRuntime::Result GogRuntime::playConversationAudio(Audio::SeekableAudioStream *stream, int16 first, int16 last) {
	Common::ScopedPtr<Audio::SeekableAudioStream> source(stream);
	if (!source || first < 0 || last < first)
		return Result::kInvalid;
	const Audio::Timestamp start(0, first, 15);
	const Audio::Timestamp end(0, last + 1, 15);
	if (start >= source->getLength())
		return Result::kInvalid;
	Audio::AudioStream *clip = new Audio::SubSeekableAudioStream(source.get(), start, MIN(end, source->getLength()));
	source.release();
	Audio::Mixer *mixer = _system.getMixer();
	mixer->stopHandle(_speechSound);
	mixer->playStream(Audio::Mixer::kSpeechSoundType, &_speechSound, clip);
	_speechKey = 0;
	_speechIsHint = false;
	return waitForCondition(27);
}

GogRuntime::Result GogRuntime::playConversationClip(const Conversation &conversation, int16 key) {
	if (!key)
		return Result::kContinue;
	const auto clip = Common::find_if(conversation.clips.begin(), conversation.clips.end(),
	                                 [key](const ConversationClip &candidate) { return candidate.key == key; });
	if (clip == conversation.clips.end() || key <= 0 || key >= 2048 || clip->firstFrame < 0 || clip->lastFrame < clip->firstFrame)
		return Result::kInvalid;
	const Common::String movie = Common::String::format("%s%s.mov", _room->archiveTag, conversation.stem.c_str());
	const auto directory = _root.getChild("data").getChild(_room->archiveTag);
	const auto file = directory.getChild(movie);
	MoviePresentation presentation;
	presentation.top = hasViewport() ? kViewportTop : -1;
	presentation.firstFrame = clip->firstFrame;
	presentation.lastFrame = clip->lastFrame;
	presentation.segmentFrameRate = 15;
	presentation.preserveScreen = hasViewport();
	presentation.allowAudioOnly = true;
	presentation.unpaced = _unpacedRoute;
	const Common::Functor0Mem<void, GogRuntime> ambience(this, &GogRuntime::updateAmbience);
	presentation.onTick = &ambience;
	MoviePlayback playback;
	const Common::Error error = playGameMovie(file, playback, presentation);
	if (error.getCode() != Common::kNoError)
		return Result::kInvalid;
	if (playback.canceled)
		return Result::kHalt;
	if (!playback.totalFrames) {
		Common::SeekableReadStream *stream = file.createReadStream();
		if (!stream)
			return Result::kInvalid;
		const Result result = playConversationAudio(Audio::makeQuickTimeStream(stream), clip->firstFrame, clip->lastFrame);
		if (result != Result::kContinue)
			return result;
	}
	// Negative records after a clip describe events in that clip's timeline.
	auto event = clip + 1;
	while (event != conversation.clips.end() && event->key == -1)
		++event;
	if (event != conversation.clips.end() && event->key == -2) {
		const int16 identity = event->lastFrame;
		if (identity < 0 || identity >= 45)
			return Result::kInvalid;
		const Result result = grantIdentity(1000 + identity);
		if (result != Result::kContinue)
			return result;
	}
	_state.setFlag(key, 1);
	debug("Journeyman 3 conversation clip: %s, cue %d, range %d-%d",
	      movie.c_str(), key, clip->firstFrame, clip->lastFrame);
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::playConversationOption(const Conversation &conversation, const ConversationOption &option) {
	const auto label = Common::find_if(conversation.labels.begin(), conversation.labels.end(),
	                                  [&option](const ConversationLabel &candidate) { return candidate.key == option.label; });
	if (label == conversation.labels.end() || option.label <= 0 || option.label >= 2048)
		return Result::kInvalid;
	if (label->pickupItem >= 0)
		return collectItem(label->pickupItem, true, 1054);
	if (label->lastFrame > 0) {
		const Common::String &stem = conversation.voiceStem.empty() ? conversation.stem : conversation.voiceStem;
		const Common::String name = Common::String::format("%s%s.aif", _room->archiveTag, stem.c_str());
		const auto directory = _root.getChild("data").getChild(_room->archiveTag);
		Audio::RewindableAudioStream *source = nullptr;
		if (conversation.voiceKey) {
			source = openSound(_root.getChild("data").getChild(_room->dialogueDirectory), conversation.voiceKey, false);
		} else if (auto *file = directory.getChild(name).createReadStream()) {
			source = Audio::makeAIFFStream(file, DisposeAfterUse::YES);
		}
		auto *seekable = dynamic_cast<Audio::SeekableAudioStream *>(source);
		if (!seekable) {
			delete source;
			return Result::kInvalid;
		}
		const Result result = playConversationAudio(seekable, label->firstFrame, label->lastFrame);
		if (result != Result::kContinue)
			return result;
	}
	_state.setFlag(option.label, 1);
	const Result reply = option.reply > 0 ? playConversationClip(conversation, option.reply) : Result::kContinue;
	return reply == Result::kContinue ? _state.runActions(option.actions, _unsupported, this) : reply;
}

void GogRuntime::collectConversationOptions(const ConversationRule &rule, int16 menuKey, int depth,
                                             Common::Array<const ConversationOption *> &options) {
	if (depth >= 8)
		return;
	for (const ConversationMenu &menu : rule.menus) {
		if (menu.key != menuKey)
			continue;
		for (const ConversationOption &option : menu.options) {
			bool enabled = false;
			if (!_state.testCondition(option.condition, enabled) || !enabled)
				continue;
			options.push_back(&option);
			if (option.nextMenu > 0 && option.label > 0 && option.label < 2048 && _state.flag(option.label))
				collectConversationOptions(rule, option.nextMenu, depth + 1, options);
		}
		break;
	}
}

const ConversationOption *GogRuntime::chooseConversationOption(const Conversation &conversation,
                                                                Common::Array<const ConversationOption *> &options,
                                                                Result &result) {
	const ConversationOption *pickup = nullptr;
	const ConversationLabel *pickupLabel = nullptr;
	const ConversationOption *inventory = nullptr;
	struct IdentityOption {
		const ConversationOption *option;
		const ConversationLabel *label;
	};
	Common::Array<IdentityOption> identityOptions;
	for (uint index = 0; index < options.size();) {
		const int16 key = options[index]->label;
		const auto label = Common::find_if(conversation.labels.begin(), conversation.labels.end(), [key](const ConversationLabel &entry) {
			return entry.key == key;
		});
		if (label == conversation.labels.end()) {
			++index;
			continue;
		}
		if (label->pickupItem >= 0) {
			if (!_state.flag(97 + label->pickupItem)) {
				pickup = options[index];
				pickupLabel = &*label;
			}
		} else if (!label->dropIdentities.empty()) {
			identityOptions.push_back(IdentityOption{options[index], &*label});
		} else if (label->itemDropControl) {
			if (!inventory)
				inventory = options[index];
		} else {
			++index;
			continue;
		}
		options.remove_at(index);
	}
	const Graphics::Font *font = FontMan.getFontByUsage(Graphics::FontManager::kGUIFont);
	if (!font)
		font = FontMan.getFontByUsage(Graphics::FontManager::kConsoleFont);
	if (!font || (options.empty() && !pickup && !inventory && identityOptions.empty()))
		return nullptr;

	const int panelWidth = 500;
	const int padding = 8;
	const int gutterWidth = 28;
	const int textWidth = panelWidth - 3 * padding - gutterWidth;
	Common::Array<Common::Array<Common::String>> lines(options.size());
	const int lineHeight = font->getFontHeight() + 2;
	const int maxLines = MAX(1, (kViewportHeight - 48) / lineHeight);
	int rowLines = 1;
	for (uint index = 0; index < options.size(); ++index) {
		const int16 key = options[index]->label;
		const auto label = Common::find_if(conversation.labels.begin(), conversation.labels.end(),
		                                  [key](const ConversationLabel &entry) { return entry.key == key; });
		if (label != conversation.labels.end())
			font->wordWrapText(label->text, textWidth, lines[index]);
		rowLines = MAX(rowLines, MIN<int>(lines[index].size(), maxLines));
	}
	const int rowHeight = rowLines * lineHeight + padding;
	const int visible = MIN<int>(options.size(), MIN(8, (kViewportHeight - 32) / rowHeight));
	const Graphics::PixelFormat format = _system.getScreenFormat();
	Graphics::ManagedSurface list(panelWidth, visible * rowHeight + padding * 2, format);
	const Common::Point origin((kScreenWidth - list.w) / 2, kViewportBottom - list.h - padding);
	const Common::Rect rows(origin.x + padding, origin.y + padding,
	                       origin.x + panelWidth - gutterWidth, origin.y + padding + visible * rowHeight);
	const Common::Rect scrollArea(rows.right, rows.top, origin.x + panelWidth - padding, rows.bottom);
	int first = 0;
	const int last = options.size() - visible;
	int focused = -1;
	const Node *node = findNode(*_room, _node);
	int16 verifyItem = -1;
	if (!_verifyDialogueChoices.empty()) {
		const DialogueInput choice = _verifyDialogueChoices.back();
		const int16 key = choice.label;
		Common::Event click;
		click.type = Common::EVENT_LBUTTONDOWN;
		const auto identity = Common::find_if(identityOptions.begin(), identityOptions.end(), [key](const IdentityOption &choice) {
			return choice.option->label == key;
		});
		if (identity != identityOptions.end()) {
			if (!node || !queueDialogueDisguiseDrop(*node, *identity->label))
				return nullptr;
		} else if (pickup && pickup->label == key) {
			const Common::Rect &rect = pickupLabel->pickupBounds;
			const int16 words[] = {rect.left, rect.top, rect.right, rect.bottom};
			if (!pointAtSceneRect(words, click.mouse))
				return nullptr;
			_system.getEventManager()->pushEvent(click);
			click.type = Common::EVENT_LBUTTONUP;
			click.mouse = Common::Point(kItemPreview.left + 20, kItemPreview.top + 20);
			_system.getEventManager()->pushEvent(click);
		} else if (inventory && inventory->label == key && choice.item >= 0) {
			verifyItem = choice.item;
			click.mouse = Common::Point(kInventoryPanel.left + 12, kInventoryPanel.top + 10);
			_system.getEventManager()->pushEvent(click);
		} else {
			const auto choice = Common::find_if(options.begin(), options.end(),
			                                    [key](const ConversationOption *option) { return option->label == key; });
			if (choice == options.end())
				return nullptr;
			const int index = choice - options.begin();
			first = MIN(index, last);
			click.mouse = Common::Point(rows.left + padding, rows.top + (index - first) * rowHeight + rowHeight / 2);
			_system.getEventManager()->pushEvent(click);
		}
		_verifyDialogueChoices.pop_back();
	}
	bool redraw = true;
	bool draggingPickup = false;
	while (!Engine::shouldQuit()) {
		if (redraw && visible && !_inventoryGrid.getPixels()) {
			const uint32 frame = format.RGBToColor(143, 82, 76);
			const uint32 text = format.RGBToColor(255, 236, 218);
			list.clear(format.RGBToColor(29, 22, 23));
			list.frameRect(list.getBounds(), frame);
			for (int row = 0; row < visible; ++row) {
				const int index = first + row;
				const int top = padding + row * rowHeight;
				const bool active = index == focused;
				list.fillRect(Common::Rect(padding, top, rows.right - origin.x, top + rowHeight - 1),
				              active ? format.RGBToColor(110, 53, 49) : format.RGBToColor(53, 36, 36));
				for (int line = 0; line < MIN<int>(lines[index].size(), rowLines); ++line)
					font->drawString(&list, lines[index][line], padding * 2,
					                 top + padding / 2 + line * lineHeight, textWidth, text);
			}
			if (last) {
				const int center = list.w - (gutterWidth + padding) / 2;
				const int bottom = list.h - padding - 7;
				const uint32 muted = format.RGBToColor(104, 76, 72);
				list.drawLine(center - 4, padding + 9, center, padding + 5, first > 0 ? text : muted);
				list.drawLine(center, padding + 5, center + 4, padding + 9, first > 0 ? text : muted);
				list.drawLine(center - 4, bottom - 2, center, bottom + 2, first < last ? text : muted);
				list.drawLine(center, bottom + 2, center + 4, bottom - 2, first < last ? text : muted);
			}
			_system.copyRectToScreen(list.getPixels(), list.pitch, origin.x, origin.y, list.w, list.h);
			_system.updateScreen();
			redraw = false;
		}
		Common::Event event;
		while (_system.getEventManager()->pollEvent(event)) {
			if (_inventoryGrid.getPixels()) {
				const int previousChoice = inventoryChoiceAt(_mouse);
				trackInput(event);
				if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE) {
					_inventoryGrid.free();
					return nullptr;
				}
				if (event.type == Common::EVENT_LBUTTONUP && !kInventoryPanel.contains(_mouse)) {
					const bool selected = inventoryChoiceAt(_mouse) >= 0;
					result = selectInventoryItem();
					if (verifyItem >= 0 && _state.flag(45) != verifyItem)
						result = Result::kInvalid;
					if (result != Result::kContinue || selected)
						return result == Result::kContinue ? inventory : nullptr;
					present();
					redraw = true;
					continue;
				}
				if (event.type == Common::EVENT_MOUSEMOVE && previousChoice != inventoryChoiceAt(_mouse)) {
					present();
					redraw = true;
				}
				continue;
			}
			if (inventory && !draggingPickup && !_identityPanelPressed && !_identityGrid.getPixels() && _draggedIdentity < 0 &&
			    !_state.flag(46) && event.type == Common::EVENT_LBUTTONDOWN && kInventoryPanel.contains(event.mouse)) {
				trackInput(event);
				result = openInventoryGrid();
				if (result != Result::kContinue)
					return nullptr;
				if (verifyItem >= 0) {
					Common::Event release = event;
					release.type = Common::EVENT_LBUTTONUP;
					if (!inventoryItemPoint(verifyItem, release.mouse)) {
						_inventoryGrid.free();
						result = Result::kInvalid;
						return nullptr;
					}
					_system.getEventManager()->pushEvent(release);
				}
				present();
				continue;
			}
			const bool identityInput = _identityPanelPressed || _identityGrid.getPixels() || _draggedIdentity >= 0 ||
			                           (event.type == Common::EVENT_LBUTTONDOWN && kIdentityDropArea.contains(event.mouse));
			if (identityInput && node && !_identities.empty()) {
				const ConversationOption *dropped = nullptr;
				if (event.type == Common::EVENT_LBUTTONUP && _draggedIdentity >= 0 &&
				    (ABS(event.mouse.x - _identityDragPosition.x) > 4 || ABS(event.mouse.y - _identityDragPosition.y) > 4)) {
					_mouse = event.mouse;
					if (hitTest(*node, _draggedIdentity)) {
						for (const IdentityOption &choice : identityOptions) {
							const auto &allowed = choice.label->dropIdentities;
							if (Common::find(allowed.begin(), allowed.end(), _draggedIdentity) != allowed.end()) {
								dropped = choice.option;
								break;
							}
						}
					}
				}
				result = handleInput(*node, event);
				if (result != Result::kContinue || node != findNode(*_room, _node))
					return nullptr;
				if (dropped)
					return dropped;
				present();
				redraw = true;
				continue;
			}
			trackInput(event);
			if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)
				return nullptr;
			const int pointedRow = rows.contains(_mouse) ? (_mouse.y - rows.top) / rowHeight : -1;
			if (event.type == Common::EVENT_MOUSEMOVE && focused != (pointedRow < 0 ? -1 : first + pointedRow)) {
				focused = pointedRow < 0 ? -1 : first + pointedRow;
				redraw = true;
			}
			Common::Point point;
			const bool overPickup = pickup && scenePoint(_mouse, point) && pickupLabel->pickupBounds.contains(point);
			const bool overInventory = inventory && !_state.flag(46) && kInventoryPanel.contains(_mouse);
			const int16 previousCursor = _cursorShape;
			setCursorShape(draggingPickup || overPickup || overInventory ? kCursorPickup : kCursorPoint);
			if (previousCursor != _cursorShape)
				_system.updateScreen();
			if (draggingPickup) {
				if (event.type == Common::EVENT_LBUTTONUP) {
					draggingPickup = false;
					if (kInventoryPanel.contains(_mouse))
						return pickup;
				}
				continue;
			}
			if (overPickup && event.type == Common::EVENT_LBUTTONDOWN) {
				draggingPickup = true;
				continue;
			}
			if (visible && event.type == Common::EVENT_KEYDOWN) {
				const Common::KeyCode key = event.kbd.keycode;
				if ((key == Common::KEYCODE_RETURN || key == Common::KEYCODE_KP_ENTER) && focused >= 0)
					return options[focused];
				if (key == Common::KEYCODE_UP || key == Common::KEYCODE_DOWN) {
					focused = focused < 0 ? first : CLIP(focused + (key == Common::KEYCODE_UP ? -1 : 1), 0, int(options.size()) - 1);
					first = CLIP(first, MAX(0, focused - visible + 1), MIN(focused, last));
					redraw = true;
				}
			}
			const bool clickScroll = last && event.type == Common::EVENT_LBUTTONDOWN && scrollArea.contains(_mouse);
			if (clickScroll || event.type == Common::EVENT_WHEELUP || event.type == Common::EVENT_WHEELDOWN) {
				const bool up = clickScroll ? _mouse.y < (scrollArea.top + scrollArea.bottom) / 2 : event.type == Common::EVENT_WHEELUP;
				first = CLIP(first + (up ? -1 : 1), 0, last);
				focused = pointedRow < 0 ? -1 : first + pointedRow;
				redraw = true;
			}
			if (event.type == Common::EVENT_LBUTTONDOWN && pointedRow >= 0)
				return options[first + pointedRow];
		}
		updateAmbience();
		_system.delayMillis(10);
	}
	_inventoryGrid.free();
	return nullptr;
}

GogRuntime::Result GogRuntime::runRoomScript(int16 group, int16 room, int16 key) {
	if (_depth >= 64)
		return Result::kInvalid;
	const Room *source = findRoom(_rooms, group, room);
	const Node *script = source ? findNode(*source, key) : nullptr;
	if (!script)
		return Result::kInvalid;
	++_depth;
	const Result result = dispatchRules(*script);
	--_depth;
	return result;
}

GogRuntime::Result GogRuntime::playTravelSegments(const Room &room, int index, int16 cue) {
	const MovieSegment &first = room.movieSegments[index];
	const MovieSegment &loop = room.movieSegments[index + 1];
	const MovieSegment &last = room.movieSegments[index + 2];
	if ((first.key < 1000) != (loop.key < 1000) || (first.key < 1000) != (last.key < 1000) ||
	    first.lastFrame >= loop.firstFrame ||
	    loop.lastFrame >= last.firstFrame)
		return Result::kInvalid;
	const Result speech = startSpeech(cue);
	if (speech != Result::kContinue)
		return speech;
	MoviePlayback playback;
	Result result = playMovieRange(room, first, loop, playback);
	while (result == Result::kContinue && !playback.skipped && cue && _system.getMixer()->isSoundHandleActive(_speechSound))
		result = playMovieRange(room, loop, loop, playback);
	if (result == Result::kContinue && !playback.skipped)
		result = playMovieRange(room, last, last, playback);
	if (playback.skipped && cue) {
		_system.getMixer()->stopHandle(_speechSound);
		refreshSpeechState();
	}
	if (result == Result::kContinue && !playback.skipped)
		debug("Journeyman 3 conversation travel: %s, from segment %d through frame %u",
		      room.archiveTag, first.key, last.lastFrame);
	return result;
}

GogRuntime::Result GogRuntime::playConversationTravel() {
	const Room &source = *_room;
	const int departure = movieSegmentIndex(source, _conversation.departure);
	if (departure < 0 || uint(departure + 2) >= source.movieSegments.size())
		return Result::kInvalid;
	const MovieSegment &origin = source.movieSegments[departure];
	const MovieSegment &end = source.movieSegments[departure + 2];
	const int16 roomKey = _conversation.room ? _conversation.room : end.end.room;
	const int16 node = _conversation.room ? _conversation.node : end.end.node;
	const Room *destination = findRoom(_rooms, source.group, roomKey);
	if (!destination || !findNode(*destination, node))
		return Result::kInvalid;
	const int arrival = _conversation.room ? movieSegmentIndex(*destination, _conversation.arrival) : -1;
	if (_conversation.room && (arrival < 0 || uint(arrival + 2) >= destination->movieSegments.size()))
		return Result::kInvalid;
	Result result = alignForMovie(origin);
	if (result != Result::kContinue)
		return result;
	result = setAmbience(arrival < 0 ? 65 : 0, ambientFadeMillis(15));
	if (result != Result::kContinue)
		return result;
	result = playTravelSegments(source, departure, _conversation.departureCue);
	if (result != Result::kContinue)
		return result;
	_conversation.stop = true;
	result = enter(destination->group, destination->key, node);
	if (result != Result::kContinue)
		return result;
	if (arrival >= 0) {
		const int16 cue = _conversation.arrivalCue;
		const int16 count = _conversation.arrivalCueCount;
		const int16 offset = count ? CLIP<int>(_state.flag(cue), 0, count - 1) : 0;
		result = playTravelSegments(*destination, arrival, cue + offset);
		if (result != Result::kContinue)
			return result;
		if (count)
			_state.setFlag(cue, (offset + 1) % count);
		segmentView(destination->movieSegments[arrival], true, _pitch, _yaw);
	} else {
		segmentView(end, true, _pitch, _yaw);
	}
	present();
	return setAmbience(100, ambientFadeMillis(30));
}

bool GogRuntime::matchConversationRule(const ConversationRule &rule, int16 item, bool &matches) {
	if (!_state.testCondition(rule.condition, matches))
		return false;
	matches = matches && (Common::find(rule.items.begin(), rule.items.end(), item) != rule.items.end() ||
	                      Common::find(rule.items.begin(), rule.items.end(), 99) != rule.items.end());
	return true;
}

bool GogRuntime::selectConversationOpening(const ConversationRule &rule, int16 item, ConversationOpening &opening) const {
	const int16 firstClip = rule.firstClip ? rule.firstClip : _conversation.firstClip;
	const int16 repeatClip = rule.repeatClip ? rule.repeatClip : _conversation.repeatClip;
	if (firstClip < 0 || firstClip >= 2048)
		return false;
	const int16 previous = _state.flag(firstClip);
	const bool rememberItem = firstClip && rule.items.size() > 1 && rule.revisitClip > 0;
	if (rememberItem && previous && previous != item + 1)
		opening = ConversationOpening{rule.revisitClip, 0, true};
	else
		opening = ConversationOpening{previous ? repeatClip : firstClip, rememberItem && !previous ? firstClip : int16(0), false};
	return true;
}

GogRuntime::Result GogRuntime::playConversation(const Action &action) {
	const int16 key = action.words[0];
	const auto actor = Common::find_if(_room->conversations.begin(), _room->conversations.end(),
	                                  [key](const Conversation &conversation) { return conversation.key == key; });
	if (actor == _room->conversations.end() || action.words[3] < 0 || action.words[3] > 100)
		return Result::kInvalid;
	const Result ambience = setAmbience(action.words[3], ambientFadeMillis(15));
	if (ambience != Result::kContinue)
		return ambience;
	const Result view = alignView(action.words[1], action.words[2]);
	if (view != Result::kContinue)
		return view;

	_conversation = ConversationState();
	for (const ConversationRule &rule : actor->rules) {
		if (rule.condition == -1) {
			const Result result = _state.runActions(rule.actions, _unsupported, this);
			if (result != Result::kContinue && result != Result::kReturn)
				return result;
			if (_conversation.stop)
				return Result::kContinue;
			continue;
		}
		const int16 item = _state.flag(45);
		bool matches;
		if (!matchConversationRule(rule, item, matches))
			return Result::kInvalid;
		if (!matches)
			continue;
		ConversationOpening opening{};
		if (!selectConversationOpening(rule, item, opening))
			return Result::kInvalid;
		Result result = playConversationClip(*actor, opening.clip);
		if (opening.revisit)
			return result;
		if (result == Result::kContinue && opening.rememberFlag)
			_state.setFlag(opening.rememberFlag, item + 1);
		if (result == Result::kContinue)
			result = _state.runActions(rule.actions, _unsupported, this);
		if (result == Result::kReturn)
			result = Result::kContinue;
		const Room *conversationRoom = _room;
		while (result == Result::kContinue && !rule.menus.empty() && !_conversation.stop && _room == conversationRoom) {
			Common::Array<const ConversationOption *> options;
			collectConversationOptions(rule, _conversation.menu, 0, options);
			present();
			const ConversationOption *option = chooseConversationOption(*actor, options, result);
			if (!option)
				break;
			present();
			result = playConversationOption(*actor, *option);
			if (result == Result::kReturn)
				result = Result::kContinue;
			if (option->nextMenu < 0)
				break;
		}
		present();
		if (Engine::shouldQuit())
			return Result::kHalt;
		return result == Result::kReturn ? Result::kContinue : result;
	}
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::playArthurMovie(int16 clip) {
	if (clip < 0 || clip > 4)
		return Result::kInvalid;
	const Common::String name = Common::String::format("Art%d.mov", clip);
	const auto directory = _root.getChild("data").getChild("QT");
	MoviePresentation presentation;
	presentation.left = 494;
	presentation.top = 360;
	presentation.preserveScreen = true;
	const Common::Functor0Mem<void, GogRuntime> ambience(this, &GogRuntime::updateAmbience);
	presentation.onTick = &ambience;
	MoviePlayback playback;
	const Common::Error error = playGameMovie(directory.getChild(name), playback, presentation);
	if (error.getCode() != Common::kNoError)
		return Result::kInvalid;
	if (playback.canceled)
		return Result::kHalt;
	if (!clip)
		_state.setFlag(47, 1);
	_state.setFlag(24, playback.skipped);
	debug("Journeyman 3 Arthur video: %s, %u/%u frames, skipped=%d",
	      name.c_str(), playback.shownFrames, playback.totalFrames, playback.skipped);
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::collectItem(int16 item, bool showPickup, int16 pickupSound) {
	if (item < 0 || item > 20 || _inventory.size() >= 21)
		return Result::kInvalid;
	for (int16 collected : _inventory)
		if (collected == item)
			return Result::kInvalid;

	Graphics::ManagedSurface previews[4];
	if (showPickup) {
		const int16 previous = _state.flag(45);
		Common::File file;
		ImageArchive archive;
		if (previous < 0 || previous > 20 ||
		    !file.open(_root.getChild("graph.arc")) || !archive.readIndex(file, ImageKind::kBitmap))
			return Result::kInvalid;

		// 0x413070 selects three successive transitions in the native preview pane.
		const uint members[] = {60u + previous, 60u + item, 39u + item, 39u + previous};
		for (uint i = 0; i < ARRAYSIZE(members); ++i) {
			if (!loadGraphBitmap(archive, file, members[i], _system.getScreenFormat(), previews[i]) ||
			    previews[i].w < kItemPreview.width() || previews[i].h < kItemPreview.height())
				return Result::kInvalid;
		}

		if (!playEffect(pickupSound))
			return Result::kInvalid;
	}
	_inventory.push_back(item);
	_state.setFlag(97 + item, 1);
	_panning = false;

	if (!showPickup)
		return Result::kContinue;
	const int steps[] = {5, 10, 25};
	const Common::Rect srcRect(kItemPreview.width(), kItemPreview.height());
	Graphics::ManagedSurface frame(srcRect.width(), srcRect.height(), _system.getScreenFormat());
	for (uint phase = 0; phase < ARRAYSIZE(steps); ++phase) {
		for (int amount = 0; amount <= 100; amount += steps[phase]) {
			Common::Event event;
			while (_system.getEventManager()->pollEvent(event))
				trackInput(event);
			if (Engine::shouldQuit())
				return Result::kHalt;
			for (int y = 0; y < frame.h; ++y) {
				for (int x = 0; x < frame.w; ++x) {
					byte r0, g0, b0, r1, g1, b1;
					frame.format.colorToRGB(previews[phase].getPixel(x, y), r0, g0, b0);
					frame.format.colorToRGB(previews[phase + 1].getPixel(x, y), r1, g1, b1);
					frame.setPixel(x, y, frame.format.RGBToColor(
					    (r0 * (100 - amount) + r1 * amount) / 100,
					    (g0 * (100 - amount) + g1 * amount) / 100,
					    (b0 * (100 - amount) + b1 * amount) / 100));
				}
			}
			_system.copyRectToScreen(frame.getPixels(), frame.pitch, kItemPreview.left, kItemPreview.top,
			                         frame.w, frame.h);
			_system.updateScreen();
			_system.delayMillis(2 * 1000 / 30);
		}
	}
	debug("Journeyman 3 pickup: item %d, flag %d, sound %d, inventory count %u",
	      item, 97 + item, pickupSound, _inventory.size());
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::openInventoryGrid() {
	Common::File file;
	ImageArchive archive;
	Graphics::ManagedSurface background;
	const Graphics::PixelFormat format = _system.getScreenFormat();
	if (!file.open(_root.getChild("graph.arc")) || !archive.readIndex(file, ImageKind::kBitmap) ||
	    !loadGraphBitmap(archive, file, 102, format, background))
		return Result::kInvalid;

	_inventoryChoices.clear();
	_inventoryChoices.push_back(0);
	for (int16 item = _room->firstInventoryItem; item <= _room->lastInventoryItem; ++item)
		if (_state.flag(97 + item) == 1 && Common::find(_inventory.begin(), _inventory.end(), item) != _inventory.end())
			_inventoryChoices.push_back(item);
	const int rows = _inventoryChoices.size() > kInventoryColumns ? 2 : 1;
	const Common::Rect bounds(kInventoryColumns * kInventoryCellWidth + 1, rows * kInventoryCellHeight + 1);
	if (background.w < bounds.width() || background.h < bounds.height())
		return Result::kInvalid;
	Graphics::ManagedSurface grid(bounds.width(), bounds.height(), format);
	grid.blitFrom(background, bounds, Common::Point());
	for (uint index = 0; index < _inventoryChoices.size(); ++index) {
		Graphics::ManagedSurface icon;
		if (!loadGraphBitmap(archive, file, 81 + _inventoryChoices[index], format, icon) || icon.w != 64 || icon.h != 48)
			return Result::kInvalid;
		const int column = index % kInventoryColumns;
		const int row = rows - 1 - index / kInventoryColumns;
		grid.blitFrom(icon, Common::Point(2 + column * kInventoryCellWidth, 3 + row * kInventoryCellHeight));
	}
	_timeDestinations.free();
	_inventoryGrid = Common::move(grid);
	return Result::kContinue;
}

int GogRuntime::inventoryChoiceAt(const Common::Point &point) const {
	if (!_inventoryGrid.getPixels())
		return -1;
	const int x = point.x - kInventoryGridLeft - 1;
	const int y = point.y - (kViewportBottom - _inventoryGrid.h) - 1;
	const int rows = (_inventoryGrid.h - 1) / kInventoryCellHeight;
	if (x < 0 || x >= kInventoryColumns * kInventoryCellWidth || y < 0 || point.y >= kViewportBottom)
		return -1;
	const uint cell = (rows - 1 - y / kInventoryCellHeight) * kInventoryColumns + x / kInventoryCellWidth;
	return cell < _inventoryChoices.size() ? int(cell) : -1;
}

GogRuntime::Result GogRuntime::selectInventoryItem() {
	const int cell = inventoryChoiceAt(_mouse);
	_inventoryGrid.free();
	if (cell < 0 || _inventoryChoices[cell] == _state.flag(45))
		return Result::kContinue;
	if (!playEffect(1054))
		return Result::kInvalid;
	_state.setFlag(45, _inventoryChoices[cell]);
	return Result::kContinue;
}

bool GogRuntime::inventoryItemPoint(int16 item, Common::Point &point) const {
	if (!_inventoryGrid.getPixels())
		return false;
	const auto choice = Common::find(_inventoryChoices.begin(), _inventoryChoices.end(), item);
	if (choice == _inventoryChoices.end())
		return false;
	const uint cell = choice - _inventoryChoices.begin();
	point = Common::Point(kInventoryGridLeft + (cell % kInventoryColumns) * kInventoryCellWidth + kInventoryCellWidth / 2,
	                      kViewportBottom - (cell / kInventoryColumns) * kInventoryCellHeight - kInventoryCellHeight / 2);
	return true;
}

void GogRuntime::drawInventory() {
	const int hovered = inventoryChoiceAt(_mouse);
	const int16 item = hovered >= 0 ? _inventoryChoices[hovered] : _state.flag(45);
	if (item != _inventoryPreviewItem) {
		_inventoryPreview.free();
		_inventoryPreviewItem = item;
		if (item >= 0 && item <= 20) {
			Common::File file;
			ImageArchive archive;
			if (file.open(_root.getChild("graph.arc")) && archive.readIndex(file, ImageKind::kBitmap))
				loadGraphBitmap(archive, file, 39 + item, _system.getScreenFormat(), _inventoryPreview);
		}
	}
	if ((item > 0 || !_state.flag(46)) &&
	    _inventoryPreview.w >= kItemPreview.width() && _inventoryPreview.h >= kItemPreview.height())
		_system.copyRectToScreen(_inventoryPreview.getPixels(), _inventoryPreview.pitch, kItemPreview.left,
		                         kItemPreview.top, kItemPreview.width(), kItemPreview.height());
	if (_inventoryGrid.getPixels()) {
		_system.copyRectToScreen(_inventoryGrid.getPixels(), _inventoryGrid.pitch, kInventoryGridLeft,
		                         kViewportBottom - _inventoryGrid.h, _inventoryGrid.w, _inventoryGrid.h);
		Common::Point center;
		if (inventoryItemPoint(item, center))
			drawPanelSelection(Common::Rect(center.x - 32, center.y - 24, center.x + 33, center.y + 25));
	}
}

void GogRuntime::drawPanelSelection(const Common::Rect &cell) {
	Graphics::Surface *screen = _system.lockScreen();
	if (!screen)
		return;
	screen->frameRect(cell, screen->format.RGBToColor(255, 207, 123));
	_system.unlockScreen();
}

GogRuntime::Result GogRuntime::captureIdentity(int16 identity, int16 guard) {
	const bool targeted = identity >= 1000;
	if (targeted)
		identity -= 1000;
	if (identity < 0 || identity >= 45 || guard <= 0 || guard >= 2048 || !hasViewport())
		return Result::kInvalid;

	Common::File file;
	ImageArchive archive;
	Graphics::ManagedSurface drag, portrait;
	const Graphics::PixelFormat format = _system.getScreenFormat();
	if (!file.open(_root.getChild("graph.arc")) || !archive.readIndex(file, ImageKind::kBitmap) ||
	    !loadGraphBitmap(archive, file, 252 + identity, format, drag) || drag.w != 96 || drag.h != 96 ||
	    !loadGraphBitmap(archive, file, 162 + identity, format, portrait) ||
	    portrait.w < kIdentityPortrait.width() || portrait.h < kIdentityPortrait.height())
		return Result::kInvalid;

	_state.setFlag(guard, 0);
	_panning = false;
	_captureCursorActive = true;
	CursorMan.pushCursor(drag.rawSurface(), drag.w / 2, drag.h / 2, format.RGBToColor(255, 255, 255));
	present();
	bool canceled = false;
	uint32 nextPan = _system.getMillis();
	uint lowerEdgeVisits = 0;
	bool atLowerEdge = false;
	while (_mouseDown && !canceled && !Engine::shouldQuit()) {
		Common::Event event;
		while (_system.getEventManager()->pollEvent(event)) {
			trackInput(event);
			if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)
				canceled = true;
			if (!_mouseDown || canceled)
				break;
		}
		const uint32 now = _system.getMillis();
		const bool belowView = _mouse.y > kViewportBottom - 20;
		if (belowView && !atLowerEdge)
			++lowerEdgeVisits;
		atLowerEdge = belowView;
		if (_mouseDown && !canceled && _panorama.getPixels() && now >= nextPan) {
			nextPan = now + 1000 / 30;
			const double previousPitch = _pitch, previousYaw = _yaw;
			// The native capture view pans only near the edges of the viewport.
			if (_mouse.x < 20 || _mouse.x > 600)
				_yaw = fmod(_yaw + (_mouse.x - kViewport.width() / 2) / 512.0 + 360, 360);
			if (_mouse.y < kViewportTop + 20 || (belowView && lowerEdgeVisits > 1))
				_pitch = CLIP<double>(_pitch + (_mouse.y - kViewport.top - kViewport.height() / 2) / 256.0, -80.0, 60.0);
			if (_yaw != previousYaw || _pitch != previousPitch)
				present();
		}
		updateAmbience();
		_system.updateScreen();
		_system.delayMillis(10);
	}
	CursorMan.popCursor();
	_captureCursorActive = false;
	if (Engine::shouldQuit())
		return Result::kHalt;
	if (targeted && !canceled) {
		const int16 flag = 52 + identity;
		const int16 available = _state.flag(flag);
		_state.setFlag(flag, 1);
		const Node *node = findNode(*_room, _node);
		const Interaction *target = node ? hitTest(*node, identity, false) : nullptr;
		_state.setFlag(flag, available);
		if (target) {
			Result result = grantIdentity(identity + 1000);
			if (result == Result::kContinue)
				result = dispatchInteraction(*target);
			// A scene drop runs the target script. Only the portrait accepts the capture itself.
			_state.setFlag(guard, 1);
			return result == Result::kContinue ? Result::kReturn : result;
		}
	}
	if (canceled || !kIdentityDropArea.contains(_mouse)) {
		_state.setFlag(guard, 1);
		present();
		return Result::kReturn;
	}
	if (!_state.flag(52 + identity)) {
		_identities.push_back(identity);
		_state.setFlag(52 + identity, 1);
		_state.setFlag(44, identity);
		_identityPortrait = Common::move(portrait);
	}
	present();
	debug("Journeyman 3 identity capture: identity %d, availability flag %d, active %d",
	      identity, 52 + identity, _state.flag(44));
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::grantIdentity(int16 value) {
	const bool equip = value < 1000;
	const int16 identity = equip ? value : value - 1000;
	if (identity < 0 || identity >= 45)
		return Result::kInvalid;
	if (_state.flag(52 + identity))
		return Result::kContinue;
	if (equip) {
		const Result result = equipIdentity(identity);
		if (result != Result::kContinue)
			return result;
	}
	_identities.push_back(identity);
	_state.setFlag(52 + identity, 1);
	present();
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::replaceIdentity(int16 original, int16 replacement) {
	if (original < 0 || original >= 45 || replacement < 0 || replacement >= 45 || _state.flag(52 + replacement))
		return Result::kInvalid;
	auto identity = Common::find(_identities.begin(), _identities.end(), original);
	if (identity == _identities.end())
		return Result::kInvalid;
	const Result result = equipIdentity(replacement);
	if (result != Result::kContinue)
		return result;
	*identity = replacement;
	_state.setFlag(52 + original, 0);
	_state.setFlag(52 + replacement, 1);
	present();
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::removeIdentity(int16 identity) {
	if (identity < 0 || identity >= 45)
		return Result::kInvalid;
	for (uint index = 0; index < _identities.size(); ++index) {
		if (_identities[index] != identity)
			continue;
		if (_state.flag(44) == identity) {
			const uint count = _identities.size();
			const int16 next = count == 1 ? -1 : _identities[count - (index == count - 1 ? 2 : 1)];
			const Result result = equipIdentity(next);
			if (result != Result::kContinue)
				return result;
		}
		_identities.remove_at(index);
		_state.setFlag(52 + identity, 0);
		present();
		break;
	}
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::equipIdentity(int16 identity) {
	if (identity == _state.flag(44))
		return Result::kContinue;
	Graphics::ManagedSurface portrait;
	if (identity >= 0) {
		Common::File file;
		ImageArchive archive;
		if (!file.open(_root.getChild("graph.arc")) || !archive.readIndex(file, ImageKind::kBitmap) ||
		    !loadGraphBitmap(archive, file, 162 + identity, _system.getScreenFormat(), portrait) ||
		    portrait.w < kIdentityPortrait.width() || portrait.h < kIdentityPortrait.height())
			return Result::kInvalid;
	}
	_state.setFlag(44, identity);
	_identityPortrait = Common::move(portrait);
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::openIdentityGrid() {
	_identityPanelPressed = false;
	const uint count = MIN<uint>(_identities.size(), kIdentitySlots);
	if (!count)
		return Result::kContinue;
	Common::File file;
	ImageArchive archive;
	Graphics::ManagedSurface background;
	const auto format = _system.getScreenFormat();
	const uint rows = (count + kIdentityColumns - 1) / kIdentityColumns;
	const Common::Rect bounds(kIdentityColumns * kIdentityCellWidth + 1, rows * kIdentityCellHeight + 1);
	if (!file.open(_root.getChild("graph.arc")) || !archive.readIndex(file, ImageKind::kBitmap) ||
	    !loadGraphBitmap(archive, file, 28, format, background) ||
	    background.w < bounds.width() || background.h < bounds.height())
		return Result::kInvalid;
	Graphics::ManagedSurface grid(bounds.width(), bounds.height(), format);
	grid.blitFrom(background, bounds, Common::Point());
	for (uint cell = 0; cell < count; ++cell) {
		Graphics::ManagedSurface thumbnail;
		if (!loadGraphBitmap(archive, file, 117 + _identities[cell], format, thumbnail))
			return Result::kInvalid;
		grid.blitFrom(thumbnail, Common::Point(2 + cell % kIdentityColumns * kIdentityCellWidth,
		                                       2 + cell / kIdentityColumns * kIdentityCellHeight));
	}
	_identityGrid = Common::move(grid);
	return Result::kContinue;
}

int GogRuntime::identityChoiceAt(const Common::Point &point) const {
	if (!_identityGrid.getPixels())
		return -1;
	const int x = point.x - kIdentityGridLeft - 1;
	const int y = point.y - (kViewportBottom - _identityGrid.h) - 1;
	if (x < 0 || x >= kIdentityColumns * kIdentityCellWidth || y < 0 || point.y >= kViewportBottom)
		return -1;
	const uint cell = y / kIdentityCellHeight * kIdentityColumns + x / kIdentityCellWidth;
	return cell < _identities.size() ? int(cell) : -1;
}

GogRuntime::Result GogRuntime::startIdentityDrag(int16 identity) {
	Common::File file;
	ImageArchive archive;
	Graphics::ManagedSurface drag;
	const auto format = _system.getScreenFormat();
	if (!file.open(_root.getChild("graph.arc")) || !archive.readIndex(file, ImageKind::kBitmap) ||
	    !loadGraphBitmap(archive, file, 252 + identity, format, drag))
		return Result::kInvalid;
	_identityGrid.free();
	_draggedIdentity = identity;
	_identityDragPosition = _mouse;
	CursorMan.pushCursor(drag.rawSurface(), drag.w / 2, drag.h / 2, format.RGBToColor(255, 255, 255));
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::showTimeBanner() {
	const int index = timeBannerIndex(_room->group);
	if (index < 0)
		return Result::kUnsupported;
	if (!loadInterfacePanels())
		return Result::kInvalid;
	_timeBanner.copyFrom(_timeBannerLabels[index]);
	present();
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::openTimeDestinations() {
	Common::File file;
	ImageArchive archive;
	Graphics::ManagedSurface background, unavailable;
	const auto format = _system.getScreenFormat();
	const bool threeDestinations = _state.flag(35) == 1;
	const Common::Rect bounds(kTimeListWidth, threeDestinations ? kTimeListFullHeight : 1 + kTimeDestinationHeight);
	if (!file.open(_root.getChild("graph.arc")) || !archive.readIndex(file, ImageKind::kBitmap) ||
	    !loadGraphBitmap(archive, file, 315, format, background) ||
	    !loadGraphBitmap(archive, file, 355, format, unavailable) ||
	    background.w < bounds.width() || background.h < bounds.height())
		return Result::kInvalid;
	captureTimePreview(_room->group);
	_timeDestinations.create(bounds.width(), bounds.height(), format);
	_timeDestinations.blitFrom(background, bounds, Common::Point());
	_timeMenuFocus = -1;
	for (int slot = 0; slot < (threeDestinations ? 3 : 1); ++slot) {
		const int top = 1 + slot * kTimeDestinationHeight;
		if (!timeDestinationAvailable(slot)) {
			const Common::Rect row(0, top, bounds.width(), top + kTimeDestinationHeight);
			Graphics::ManagedSurface pixels(_timeDestinations, row);
			adjustBrightness565(pixels, 62, false);
		}
		const int16 group = _state.flag(31 + slot);
		const int previewIndex = timeBannerIndex(group);
		if (group == -1) {
			_timeDestinations.blitFrom(unavailable, Common::Point(2, top + 1));
		} else if (previewIndex >= 0 && previewIndex < int(ARRAYSIZE(_timePreviews)) &&
		           _timePreviews[previewIndex].getPixels()) {
			_timeDestinations.blitFrom(_timePreviews[previewIndex], Common::Point(2, top + 1));
		}
	}
	return Result::kContinue;
}

bool GogRuntime::timePanelEnabled() const {
	return _room && hasViewport() && !_state.flag(46) && timeBannerIndex(_room->group) >= 0;
}

bool GogRuntime::timeDestinationAvailable(int slot) const {
	if (slot < 0 || slot >= (_state.flag(35) == 1 ? 3 : 1) || _state.flag(36) || _state.flag(46))
		return false;
	const int16 group = _state.flag(31 + slot);
	return group > 0 && group != _room->group;
}

int GogRuntime::timeDestinationAt(const Common::Point &point) const {
	const Common::Rect bounds(kTimeListLeft, kViewportTop + 1, kTimeListLeft + _timeDestinations.w,
	                         kViewportTop + _timeDestinations.h);
	return bounds.contains(point) ? (point.y - bounds.top) / kTimeDestinationHeight : -1;
}

GogRuntime::Result GogRuntime::selectTimeDestination(int slot) {
	_timeDestinations.free();
	_state.setFlag(37, 1);
	return timeDestinationAvailable(slot) ? jumpToTimeZone(slot) : Result::kContinue;
}

void GogRuntime::captureTimePreview(int16 group) {
	const int index = timeBannerIndex(group);
	if (index < 0 || index >= int(ARRAYSIZE(_timePreviews)) || !hasViewport())
		return;
	const Graphics::Surface *screen = _system.lockScreen();
	if (!screen)
		return;
	Graphics::ManagedSurface &preview = _timePreviews[index];
	preview.create(kTimePreviewWidth, kTimePreviewHeight, screen->format);
	preview.blitFrom(*screen, kViewport, preview.getBounds());
	_system.unlockScreen();
}

GogRuntime::Result GogRuntime::jumpToTimeZone(int16 slot) {
	if (!_room || slot < 0 || slot > 4)
		return Result::kInvalid;
	const int16 group = _state.flag(31 + slot);
	TimePosition *source = nullptr;
	const TimePosition *destination = nullptr;
	for (TimePosition &position : _timePositions) {
		if (position.group == _room->group)
			source = &position;
		if (position.group == group)
			destination = &position;
	}
	if (!source || !destination)
		return Result::kInvalid;
	const Room *room = findRoom(_rooms, group, destination->room);
	if (!room || !findNode(*room, destination->node))
		return Result::kInvalid;

	*source = TimePosition{source->group, _room->key, _node, float(_pitch), float(_yaw), _state.flag(45)};
	_timeBanner.free();
	const bool showFlyby = _useConfiguredOptions && ConfMan.getBool("time_flybys");
	const Result result = playTimeDeparture(!showFlyby);
	if (result != Result::kContinue)
		return result;
	if (showFlyby) {
		const Common::String movie = Common::String::format("%c%c_flyby.mov", room->archiveTag[0], _state.flag(34) ? 'I' : 'D');
		const auto directory = _root.getChild("data").getChild(room->dialogueDirectory);
		MoviePresentation presentation;
		presentation.top = kViewportTop;
		presentation.preserveScreen = true;
		MoviePlayback playback;
		const Common::Error error = playGameMovie(directory.getChild(movie), playback, presentation);
		if (error.getCode() != Common::kNoError)
			return Result::kInvalid;
		if (playback.canceled)
			return Result::kHalt;
		debug("Journeyman 3 time fly-through: %s, %u/%u frames, skipped=%d",
		      movie.c_str(), playback.shownFrames, playback.totalFrames, playback.skipped);
	}

	_state.setFlag(45, destination->selectedItem);
	_pictureEnabled = false;
	const Result arrival = enter(group, destination->room, destination->node);
	_pictureEnabled = true;
	if (arrival != Result::kContinue)
		return arrival;
	_pitch = destination->pitch;
	_yaw = destination->yaw;
	debug("Journeyman 3 time jump: slot %d, scene %d/%d/%d, pitch %.1f, yaw %.1f",
	      slot, _room->group, _room->key, _node, _pitch, _yaw);
	return playTimeArrival();
}

GogRuntime::Result GogRuntime::playTimeArrival() {
	if (!hasViewport())
		return Result::kUnsupported;
	const Result ambience = setAmbience(100, ambientFadeMillis(15));
	if (ambience != Result::kContinue)
		return ambience;
	if (!playEffect(1055))
		return Result::kInvalid;

	if (!_panorama.getPixels()) {
		Graphics::ManagedSurface flashed;
		flashed.copyFrom(_background);
		blendWhite565(flashed, 90);
		_system.copyRectToScreen(flashed.getPixels(), flashed.pitch, 0, kViewportTop, flashed.w, flashed.h);
		_system.updateScreen();
		updateAmbience();
		_system.delayMillis(1000 / 30);
		present();
		return Engine::shouldQuit() ? Result::kHalt : Result::kContinue;
	}

	return playTimeTransition(true);
}

GogRuntime::Result GogRuntime::playTimeDeparture(bool white) {
	if (!hasViewport())
		return Result::kUnsupported;
	const Result ambience = setAmbience(0, ambientFadeMillis(15));
	if (ambience != Result::kContinue)
		return ambience;
	_arthurHint = _arthurComment = 0;
	if (!playEffect(1055))
		return Result::kInvalid;
	return playTimeTransition(false, white);
}

GogRuntime::Result GogRuntime::playTimeTransition(bool arrival, bool whiteDeparture) {
	const bool panoramic = _panorama.getPixels() != nullptr;
	const double pitch = _pitch;
	const uint32 start = _system.getMillis();
	const uint32 duration = arrival ? 40 : panoramic ? 30 : 20;
	Audio::Mixer *mixer = _system.getMixer();
	const int speechVolume = mixer->getChannelVolume(_speechSound);
	uint32 drawn = uint32(-1);
	uint frames = 0;
	while (!Engine::shouldQuit()) {
		Common::Event event;
		bool skip = false;
		while (_system.getEventManager()->pollEvent(event)) {
			trackInput(event);
			skip |= event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE;
		}
		const uint32 tick = uint64(_system.getMillis() - start) * 30 / 1000;
		if (skip || tick >= duration)
			break;
		if (tick != drawn) {
			const double linear = double(tick) / duration;
			const double eased = linear < 0.5 ? 2 * linear * linear : 1 - 2 * (1 - linear) * (1 - linear);
			if (arrival) {
				_pitch = 90 + (pitch - 90) * eased;
				presentPanorama(179 - 89 * eased, MAX(0, int(100 - 100 * linear / 0.3)));
			} else if (panoramic) {
				_pitch = pitch + (90 - pitch) * eased;
				const int fade = MAX(0, int(100 * (linear - 0.7) / 0.3));
				presentPanorama(90 + 89 * eased, whiteDeparture ? fade : 0, whiteDeparture ? 0 : fade);
			} else {
				const int fade = int(tick / 2) * 10;
				present(whiteDeparture ? 0 : fade, whiteDeparture ? fade : 0);
			}
			if (!arrival)
				mixer->setChannelVolume(_speechSound, speechVolume * (duration - tick) / duration);
			drawn = tick;
			++frames;
		}
		updateAmbience();
		_system.delayMillis(2);
	}
	_pitch = pitch;
	if (!arrival) {
		mixer->stopHandle(_speechSound);
		refreshSpeechState();
		_system.fillScreen(kViewport, whiteDeparture ? _system.getScreenFormat().RGBToColor(255, 255, 255) : 0);
		_system.updateScreen();
	}
	if (Engine::shouldQuit())
		return Result::kHalt;
	if (arrival)
		present();
	debug("Journeyman 3 time %s: effect 1055, %s transition, %u frames%s",
	      arrival ? "arrival" : "departure", panoramic ? "panoramic" : "flat", frames,
	      whiteDeparture ? ", white departure" : "");
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::setAmbience(int level, uint32 duration) {
	if (!_room)
		return Result::kInvalid;
	const Result result = prepareAmbience(*_room, _node);
	return result == Result::kContinue ? applyAmbience(level, duration) : result;
}

GogRuntime::Result GogRuntime::prepareAmbience(const Room &room, int16 node) {
	if (_selectingAmbience)
		return Result::kInvalid;
	_ambientPlan.clear();
	_ambientStingerPlan = AmbientCue{};
	_selectingAmbience = true;
	Result result = selectAmbience(room, node);
	if (result == Result::kContinue && _ambientPlan.empty() && node != -999)
		result = selectAmbience(room, -999);
	_selectingAmbience = false;
	return result;
}

GogRuntime::Result GogRuntime::applyAmbience(int level, uint32 duration) {
	updateAmbience();
	const SoundResource *stinger = _ambientStingerPlan.key ? findSound(_ambientStingerPlan.key) : nullptr;
	if (_ambientStingerPlan.key && (!stinger || stinger->stingerVariants.empty()))
		return Result::kInvalid;

	Audio::Mixer *mixer = _system.getMixer();
	_stingerVolume = Audio::Mixer::kMaxChannelVolume * level * _ambientStingerPlan.volume / 10000;
	_stingerPan = _ambientStingerPlan.pan;
	if (stinger != _stinger || !_stingerVolume) {
		mixer->stopHandle(_stingerSound);
		_stinger = _stingerVolume ? stinger : nullptr;
		_stingerDelay = 0;
		_stingerLastVariant = -1;
	} else if (stinger) {
		mixer->setChannelVolume(_stingerSound, _stingerVolume);
	}
	for (uint index = 0; index < ARRAYSIZE(_ambientTracks); ++index) {
		AmbientTrack &track = _ambientTracks[index];
		const AmbientCue cue = index < _ambientPlan.size() ? _ambientPlan[index] : AmbientCue{};
		const int target = Audio::Mixer::kMaxChannelVolume * level * cue.volume / 10000;
		if (cue.key != track.key && target) {
			Common::String soundName = soundFilename(cue.key);
			if (soundName.empty())
				return Result::kInvalid;
			soundName.toLowercase();
			const Common::FSNode path = _root.getChild("J3data").getChild(soundName);
			Common::SeekableReadStream *file = path.createReadStream();
			if (!file)
				return Result::kUnsupported;
			Audio::RewindableAudioStream *stream = Audio::makeAIFFStream(file, DisposeAfterUse::YES);
			if (!stream)
				return Result::kInvalid;
			if (track.key)
				mixer->stopHandle(track.handle);
			mixer->playStream(Audio::Mixer::kMusicSoundType, &track.handle,
			                  Audio::makeLoopingAudioStream(stream, 0), -1, cue.immediate ? target : 0);
			track.key = cue.key;
		}
		if (track.key) {
			track.angle = cue.angle;
			track.pan = cue.pan;
			track.startVolume = mixer->getChannelVolume(track.handle);
			track.targetVolume = target;
			track.startTime = _system.getMillis();
			track.duration = duration;
		}
	}
	updateAmbience();
	return Result::kContinue;
}

void GogRuntime::positionAmbientSound(Audio::SoundHandle handle, int angle, int pan) {
	int left = 100;
	int right = 100;
	if (pan) {
		const int offset = (int(angle - _yaw) % 360 + 540) % 360 - 180;
		for (uint i = 1; i < _soundPan.size(); ++i) {
			const SoundPanPoint &end = _soundPan[i];
			if (offset > end.angle)
				continue;
			const SoundPanPoint &start = _soundPan[i - 1];
			const int distance = offset - start.angle;
			const int width = end.angle - start.angle;
			left = (start.left * width + (end.left - start.left) * distance) / width;
			right = (start.right * width + (end.right - start.right) * distance) / width;
			left += (100 - left) * (100 - pan) / 100;
			right += (100 - right) * (100 - pan) / 100;
			break;
		}
	}
	Audio::Mixer *mixer = _system.getMixer();
	mixer->setChannelFaderL(handle, left * 255 / 100);
	mixer->setChannelFaderR(handle, right * 255 / 100);
}

void GogRuntime::updateAmbience() {
	Audio::Mixer *mixer = _system.getMixer();
	const uint32 now = _system.getMillis();
	for (AmbientTrack &track : _ambientTracks) {
		if (!track.key)
			continue;
		positionAmbientSound(track.handle, track.angle, track.pan);
		const uint32 elapsed = now - track.startTime;
		if (elapsed < track.duration) {
			const int volume = track.startVolume + int64(track.targetVolume - track.startVolume) * elapsed / track.duration;
			mixer->setChannelVolume(track.handle, volume);
		} else if (track.targetVolume) {
			mixer->setChannelVolume(track.handle, track.targetVolume);
		} else {
			mixer->stopHandle(track.handle);
			track.key = 0;
		}
	}
	updateStinger(now);
}

int GogRuntime::randomInclusive(int min, int max) {
	const uint32 elapsed = _system.getMillis() - _timeOrigin;
	const uint32 ticks = uint64(elapsed) * 30 / 1000;
	_randomSeed = _randomSeed * 1664525u + 1013904223u + (ticks & 127);
	return min + int((_randomSeed & 0x7fff) % (max - min + 1));
}

void GogRuntime::updateStinger(uint32 now) {
	if (!_stinger)
		return;
	Audio::Mixer *mixer = _system.getMixer();
	if (mixer->isSoundHandleActive(_stingerSound)) {
		positionAmbientSound(_stingerSound, _stingerYaw, _stingerPan);
		return;
	}
	if (!_stingerDelay) {
		_stingerStart = now;
		_stingerDelay = randomInclusive(_stinger->stingerMin, _stinger->stingerMax) * 1000 / 15;
		return;
	}
	if (now - _stingerStart < _stingerDelay)
		return;
	_stingerDelay = 0;

	const auto &variants = _stinger->stingerVariants;
	int variant = randomInclusive(0, variants.size() - 1 - (_stingerLastVariant >= 0 && variants.size() > 1));
	if (variants.size() > 1 && _stingerLastVariant >= 0 && variant >= _stingerLastVariant)
		++variant;
	_stingerLastVariant = variant;
	uint startFrame = 0;
	for (int i = 0; i < variant; ++i)
		startFrame += variants[i];
	Common::ScopedPtr<Audio::RewindableAudioStream> sound(openSound(_root.getChild("J3data"), _stinger->key, true));
	auto *seekable = dynamic_cast<Audio::SeekableAudioStream *>(sound.get());
	if (!seekable) {
		warning("Journeyman 3: cannot seek ambient cue %d", _stinger->key);
		_stinger = nullptr;
		return;
	}
	const Audio::Timestamp start(0, startFrame, 15);
	const Audio::Timestamp end(0, startFrame + variants[variant], 15);
	if (start >= seekable->getLength()) {
		warning("Journeyman 3: ambient cue %d variant outside the audio", _stinger->key);
		_stinger = nullptr;
		return;
	}
	Audio::AudioStream *clip = new Audio::SubSeekableAudioStream(seekable, start, MIN(end, seekable->getLength()));
	sound.release();
	_stingerYaw = _ambientStingerPlan.angle == -999 ? randomInclusive(0, 359) : _ambientStingerPlan.angle;
	mixer->playStream(Audio::Mixer::kSFXSoundType, &_stingerSound, clip, -1, _stingerVolume);
	positionAmbientSound(_stingerSound, _stingerYaw, _stingerPan);
	_state.setFlag(_stinger->key, 1);
	debug("Journeyman 3 ambient stinger: cue %d, variant %d", _stinger->key, variant);
}

GogRuntime::Result GogRuntime::dispatchRules(const Node &node) {
	refreshSpeechState();
	uint failed = 0;
	const Result result = _state.runRules(node.rules, failed, this);
	if (result == Result::kUnsupported && !_unsupported)
		_unsupported = failed;
	return result;
}

GogRuntime::Result GogRuntime::dispatchInteraction(const Interaction &interaction) {
	refreshSpeechState();
	uint failed = 0;
	const Result result = _state.runActions(interaction.actions, failed, this);
	if (result == Result::kUnsupported && !_unsupported)
		_unsupported = failed;
	return result == Result::kReturn ? Result::kContinue : result;
}

GogRuntime::Result GogRuntime::runArthurRules(int16 key) {
	if (!_room || _arthurRuleDepth >= 64)
		return Result::kInvalid;
	const Room &room = *_room;
	++_arthurRuleDepth;
	Result result = Result::kContinue;
	for (const NodeRuleEntry &entry : room.arthur) {
		if (Common::find(entry.keys.begin(), entry.keys.end(), key) == entry.keys.end())
			continue;
		uint failed = 0;
		result = _state.runRules(entry.rules, failed, this);
		if (result != Result::kContinue || _room != &room) {
			if (result == Result::kUnsupported && !_unsupported)
				_unsupported = failed;
			break;
		}
	}
	--_arthurRuleDepth;
	return result;
}

ArthurMode GogRuntime::arthurMode() const {
	if (_useConfiguredOptions) {
		const int setting = ConfMan.getInt("arthur_comments");
		if (setting == int(ArthurMode::kChatty) || setting == int(ArthurMode::kQuiet))
			return ArthurMode(setting);
	}
	return ArthurMode::kNormal;
}

GogRuntime::Result GogRuntime::updateArthur() {
	if (!_state.flag(47) || (_state.flag(28) && _system.getMixer()->isSoundHandleActive(_speechSound)))
		return Result::kContinue;
	const int16 previousHint = _arthurHint;
	_arthurHint = _arthurComment = 0;
	const Result global = runArthurRules(-999);
	if (global != Result::kContinue)
		return global;
	const Result local = runArthurRules(_node);
	if (local != Result::kContinue || !_useConfiguredOptions)
		return local;
	if (_pendingArthurHint && !_state.flag(_pendingArthurHint))
		_arthurHint = _pendingArthurHint;
	if (!_arthurHint || _system.getMixer()->isSoundHandleActive(_speechSound))
		return Result::kContinue;

	const ArthurMode mode = arthurMode();
	if (mode == ArthurMode::kChatty && _arthurAutoHintAvailable) {
		_arthurAutoHintAvailable = false;
		return startSpeech(_arthurHint, true);
	}
	if (mode == ArthurMode::kNormal && !previousHint && ConfMan.getBool("arthur_comment_cue")) {
		Audio::RewindableAudioStream *cue = openSound(_root.getChild("J3data"), 1008, true);
		if (cue) {
			_system.getMixer()->stopHandle(_arthurCueSound);
			_system.getMixer()->playStream(Audio::Mixer::kSFXSoundType, &_arthurCueSound, cue);
		}
	}
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::hover(const Node &node) {
	for (const Interaction &interaction : node.interactions) {
		if (interaction.selector == -1) {
			const Result result = dispatchInteraction(interaction);
			if (result != Result::kContinue)
				return result;
		}
	}
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::handleInput(const Node &node, const Common::Event &event) {
	trackInput(event);
	if (_inputLocks > 0)
		return Result::kContinue;
	if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_F5 && !event.kbdRepeat &&
	    !(event.kbd.flags & (Common::KBD_CTRL | Common::KBD_ALT | Common::KBD_SHIFT | Common::KBD_META))) {
		_menuCommand = MenuCommand::kScummVM;
		return Result::kContinue;
	}
	const bool escape = event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE;
	const bool timeKey = event.type == Common::EVENT_KEYDOWN && !event.kbdRepeat &&
	                     event.kbd.keycode == Common::KEYCODE_t &&
	                     !(event.kbd.flags & (Common::KBD_CTRL | Common::KBD_ALT | Common::KBD_META));
	if (_inventoryGrid.getPixels()) {
		if (escape)
			_inventoryGrid.free();
		else if (event.type == Common::EVENT_LBUTTONDOWN ||
		         (event.type == Common::EVENT_LBUTTONUP && inventoryChoiceAt(_mouse) >= 0))
			return selectInventoryItem();
		return Result::kContinue;
	}
	if (_timeDestinations.getPixels()) {
		if (escape || timeKey || (event.type == Common::EVENT_LBUTTONDOWN && kTimePanel.contains(_mouse))) {
			_timeDestinations.free();
			return Result::kContinue;
		}
		if (event.type == Common::EVENT_MOUSEMOVE)
			_timeMenuFocus = -1;
		if (event.type == Common::EVENT_KEYDOWN) {
			const int rows = _state.flag(35) == 1 ? 3 : 1;
			const Common::KeyCode key = event.kbd.keycode;
			if (key == Common::KEYCODE_UP || key == Common::KEYCODE_DOWN) {
				const int step = key == Common::KEYCODE_UP ? -1 : 1;
				int slot = _timeMenuFocus >= 0 ? _timeMenuFocus : (step > 0 ? rows - 1 : 0);
				for (int i = 0; i < rows; ++i) {
					slot = (slot + step + rows) % rows;
					if (timeDestinationAvailable(slot)) {
						_timeMenuFocus = slot;
						break;
					}
				}
			} else if ((key == Common::KEYCODE_RETURN || key == Common::KEYCODE_KP_ENTER) &&
			           timeDestinationAvailable(_timeMenuFocus)) {
				return selectTimeDestination(_timeMenuFocus);
			}
		}
		if ((event.type == Common::EVENT_LBUTTONDOWN || event.type == Common::EVENT_LBUTTONUP) &&
		    !kTimePanel.contains(_mouse))
			return selectTimeDestination(timeDestinationAt(_mouse));
		return Result::kContinue;
	}
	if (_draggedIdentity >= 0) {
		if (event.type != Common::EVENT_LBUTTONUP && !escape)
			return Result::kContinue;
		const int16 identity = _draggedIdentity;
		_draggedIdentity = -1;
		CursorMan.popCursor();
		if (escape)
			return Result::kContinue;
		const Result equip = equipIdentity(identity);
		if (equip != Result::kContinue)
			return equip;
		const bool moved = ABS(_mouse.x - _identityDragPosition.x) > 4 || ABS(_mouse.y - _identityDragPosition.y) > 4;
		const Interaction *target = moved ? hitTest(node, identity) : nullptr;
		return target ? dispatchInteraction(*target) : Result::kContinue;
	}
	if (_identityPanelPressed && (event.type == Common::EVENT_LBUTTONUP ||
	    (event.type == Common::EVENT_MOUSEMOVE && (ABS(_mouse.x - _identityPressPosition.x) > 4 ||
	                                              ABS(_mouse.y - _identityPressPosition.y) > 4))))
		return openIdentityGrid();
	if (_identityGrid.getPixels()) {
		const int cell = identityChoiceAt(_mouse);
		if (event.type == Common::EVENT_LBUTTONDOWN) {
			if (cell >= 0)
				return startIdentityDrag(_identities[cell]);
			_identityGrid.free();
		} else if (event.type == Common::EVENT_LBUTTONUP && cell >= 0) {
			_identityGrid.free();
			return equipIdentity(_identities[cell]);
		} else if (escape) {
			_identityGrid.free();
		}
		return Result::kContinue;
	}
	if (event.type == Common::EVENT_MOUSEMOVE && !hasViewport())
		return hover(node);
	if (timeKey && !_mouseDown && !_timePanelHeld && !_timeBanner.getPixels() && timePanelEnabled())
		return openTimeDestinations();
	if (_timePanelHeld && escape)
		_timePanelHeld = false;
	if (_timePanelHeld && !kTimePanel.contains(_mouse) &&
	    (event.type == Common::EVENT_MOUSEMOVE || event.type == Common::EVENT_LBUTTONUP)) {
		_timePanelHeld = false;
		_state.setFlag(37, 1);
	}
	if (_panorama.getPixels() && event.type == Common::EVENT_KEYDOWN && !_mouseDown &&
	    !_identityPanelPressed && !_timePanelHeld && !_panoramaLine) {
		const double step = 4;
		switch (event.kbd.keycode) {
		case Common::KEYCODE_LEFT: turnPanorama(-step, 0); break;
		case Common::KEYCODE_RIGHT: turnPanorama(step, 0); break;
		case Common::KEYCODE_UP: turnPanorama(0, -step); break;
		case Common::KEYCODE_DOWN: turnPanorama(0, step); break;
		default: break;
		}
	}
	if (event.type != Common::EVENT_LBUTTONDOWN)
		return Result::kContinue;

	if (hasViewport() && _state.flag(47) && _arthurHint && kArthurHint.contains(_mouse))
		return startSpeech(_arthurHint, true);
	if (hasViewport() && _state.flag(47) && _arthurComment && kArthurComment.contains(_mouse))
		return startSpeech(_arthurComment, true);
	if (hasViewport() && kInventoryPanel.contains(_mouse) && !_state.flag(46))
		return openInventoryGrid();
	if (hasViewport() && !_identities.empty() && kIdentityDropArea.contains(_mouse)) {
		_identityPanelPressed = true;
		_identityPressTime = _system.getMillis();
		_identityPressPosition = _mouse;
		return Result::kContinue;
	}
	if (_timeBanner.getPixels() && kTimePanel.contains(_mouse) && timePanelEnabled()) {
		_timePanelHeld = true;
		return Result::kContinue;
	}
	if (kTimePanel.contains(_mouse) && timePanelEnabled())
		return openTimeDestinations();
	const Interaction *hit = hitTest(node);
	const bool panoramaArea = _panorama.getPixels() && kViewport.contains(_mouse);
	if (hit && (!panoramaArea || !hit->actions.empty()))
		return dispatchInteraction(*hit);
	_panning = panoramaArea;
	return Result::kContinue;
}

void GogRuntime::turnPanorama(double yaw, double pitch) {
	_yaw = fmod(_yaw + yaw, 360.0);
	if (_yaw < 0)
		_yaw += 360;
	_pitch = CLIP<double>(_pitch + pitch, -80.0, 60.0);
}

void GogRuntime::advancePanoramaDrag(double seconds) {
	if (_panning) {
		// Keep the original angular speed at 30 Hz, independent of presentation cadence.
		const double scale = seconds * 30.0 / 64.0;
		turnPanorama((_mouse.x - kViewport.width() / 2) * scale,
		             (_mouse.y - kViewport.top - kViewport.height() / 2) * scale);
	}
}

GogRuntime::Result GogRuntime::tickPanorama(const Node &node, uint32 second) {
	if (_lastScriptSecond != second) {
		_lastScriptSecond = second;
		if (_state.flag(13) > 0)
			_state.setFlag(13, _state.flag(13) - 1);
	}
	if (_identityPanelPressed && _system.getMillis() - _identityPressTime >= 400)
		return openIdentityGrid();
	if (_identityPanelPressed || _identityGrid.getPixels() || _draggedIdentity >= 0 || _timeDestinations.getPixels() ||
	    _inventoryGrid.getPixels())
		return Result::kContinue;
	const Result result = hover(node);
	return result == Result::kContinue ? updateArthur() : result;
}

bool GogRuntime::scenePoint(Common::Point screen, Common::Point &position) const {
	position = screen;
	if (_panorama.getPixels()) {
		if (!kViewport.contains(position))
			return false;
		const PanoramaProjection projection = panoramaProjection();
		const ProjectionPoint point = projection.texturePoint(position.x, position.y - kViewportTop);
		position = Common::Point(int(point.x + 0.5) % _panorama.w, int(point.y + 0.5));
	} else if (_backgroundInViewport) {
		if (!kViewport.contains(position))
			return false;
		position.y -= kViewportTop;
	}
	return true;
}

GogRuntime::Result GogRuntime::dragPanoramaLine(Common::Point anchor, int16 target, int16 minPitch, int16 maxPitch) {
	if (!_panorama.getPixels() || target < 0 || target > 99 || minPitch > maxPitch ||
	    anchor.x < 0 || anchor.x >= _panorama.w || anchor.y < 0 || anchor.y >= _panorama.h)
		return Result::kInvalid;
	const Node &node = *findNode(*_room, _node);
	PanoramaLine line{anchor, anchor, false};
	_panoramaLine = &line;
	_panning = false;
	bool canceled = false;
	uint32 nextFrame = _system.getMillis();
	while (_mouseDown && !canceled && !Engine::shouldQuit()) {
		Common::Event event;
		while (_system.getEventManager()->pollEvent(event)) {
			trackInput(event);
			canceled = event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE;
			if (!_mouseDown || canceled)
				break;
		}
		const uint32 now = _system.getMillis();
		if (_mouseDown && !canceled && now >= nextFrame) {
			nextFrame = now + 1000 / 30;
			const int xOverflow = _mouse.x - CLIP<int>(_mouse.x, 32, kViewport.right - 32);
			const int yOverflow = _mouse.y - CLIP<int>(_mouse.y, kViewport.top, kViewport.bottom);
			_yaw = fmod(_yaw + CLIP<double>(xOverflow * 0.05, -3, 3) + 360, 360);
			_pitch = CLIP<double>(_pitch + CLIP<double>(yOverflow * 0.05, -3, 3), minPitch, maxPitch);
			const Common::Point mouse = _mouse;
			_mouse -= kPanoramaLineOffset;
			line.onTarget = hitTest(node, target, false) != nullptr;
			scenePoint(Common::Point(CLIP<int>(_mouse.x, 0, kViewport.right - 1),
			                       CLIP<int>(_mouse.y, kViewportTop, kViewportBottom - 1)), line.tip);
			_mouse = mouse;
			present();
			if (_verifyPanoramaLineTarget.x >= 0)
				queuePanoramaLineTestMove();
		}
		updateAmbience();
		_system.delayMillis(5);
	}
	_panoramaLine = nullptr;
	if (Engine::shouldQuit())
		return Result::kHalt;
	const Common::Point mouse = _mouse;
	_mouse -= kPanoramaLineOffset;
	const Interaction *drop = canceled ? nullptr : hitTest(node, target, false);
	Common::Point tip;
	if (scenePoint(_mouse, tip))
		debug("Journeyman 3 panorama drag: released at %d,%d, target %d, matched %d", tip.x, tip.y, target, drop != nullptr);
	_mouse = mouse;
	present();
	return drop ? dispatchInteraction(*drop) : Result::kContinue;
}

void GogRuntime::queuePanoramaLineTestMove() {
	const PanoramaProjection projection = panoramaProjection();
	ProjectionPoint aim;
	Common::Event event;
	if (projection.screenPoint(_verifyPanoramaLineTarget.x, _verifyPanoramaLineTarget.y, aim) &&
	    aim.x >= 0 && aim.x < kViewport.width() - kPanoramaLineOffset.x - 1 &&
	    aim.y >= 0 && aim.y < kViewport.height() - kPanoramaLineOffset.y - 1) {
		event.mouse = Common::Point(int(aim.x + 0.5) + kPanoramaLineOffset.x, int(aim.y + 0.5) + kViewportTop + kPanoramaLineOffset.y);
		event.type = Common::EVENT_LBUTTONUP;
		_system.getEventManager()->pushEvent(event);
		return;
	}
	double pitch, yaw;
	projection.aimAt(_verifyPanoramaLineTarget.x, _verifyPanoramaLineTarget.y, pitch, yaw);
	const double yawDelta = fmod(yaw - _yaw + 720.0, 360.0);
	const int x = yawDelta > 180 ? 0 : kScreenWidth - 1;
	const int y = pitch < _pitch ? 0 : kScreenHeight - 1;
	event.type = Common::EVENT_MOUSEMOVE;
	event.mouse = Common::Point(MIN(yawDelta, 360.0 - yawDelta) < 20 ? kScreenWidth / 2 : x,
	                           ABS(pitch - _pitch) < 10 ? kViewportTop + kViewportHeight / 2 : y);
	_system.getEventManager()->pushEvent(event);
}

const Interaction *GogRuntime::hitTest(const Node &node, int16 disguise, bool portraitDrag) {
	Common::Point position;
	const Common::Point screen = disguise >= 0 && portraitDrag ? _mouse - kIdentityTargetOffset : _mouse;
	if (!scenePoint(screen, position))
		return nullptr;
	for (const Interaction &interaction : node.interactions) {
		if (interaction.spatialWords.empty())
			continue;
		const int16 target = interaction.spatialWords.back();
		if (disguise < 0 && target >= -299 && target <= -200)
			continue;
		if (disguise >= 0) {
			if (target == -299 && _identityTargetList) {
				const int16 *begin = _identityTargetList->words;
				const int16 *end = begin + _identityTargetList->arity();
				if (Common::find(begin, end, disguise) == end)
					continue;
			} else if (target != -200 - disguise) {
				continue;
			}
		}
		bool enabled;
		if (interaction.selector == -1 || !_state.testCondition(interaction.selector, enabled) || !enabled)
			continue;
		for (uint index = 0; index + 4 < interaction.spatialWords.size(); index += 4) {
			const int16 *rect = &interaction.spatialWords[index];
			const int top = rect[1] >= 1000 ? rect[1] - 1000 : rect[1];
			int x = position.x;
			if (_panorama.getPixels() && rect[2] >= _panorama.w && x < rect[0])
				x += _panorama.w;
			if (rect[0] <= x && x < rect[2] && top <= position.y && position.y < rect[3])
				return &interaction;
		}
	}
	return nullptr;
}

void GogRuntime::trackInput(const Common::Event &event) {
	if (event.type == Common::EVENT_MOUSEMOVE || event.type == Common::EVENT_LBUTTONDOWN ||
	    event.type == Common::EVENT_LBUTTONUP)
		_mouse = event.mouse;
	if (event.type == Common::EVENT_LBUTTONDOWN || event.type == Common::EVENT_LBUTTONUP) {
		_mouseDown = event.type == Common::EVENT_LBUTTONDOWN;
		if (!_mouseDown)
			_panning = false;
		_state.setInput(ScriptState::Input::kLeftMouse, _mouseDown);
	}
	if (event.type == Common::EVENT_KEYDOWN || event.type == Common::EVENT_KEYUP) {
		_state.setInput(ScriptState::Input::kCtrl, event.kbd.hasFlags(Common::KBD_CTRL));
		_state.setInput(ScriptState::Input::kAlt, event.kbd.hasFlags(Common::KBD_ALT));
		_state.setInput(ScriptState::Input::kShift, event.kbd.hasFlags(Common::KBD_SHIFT));
		if (event.kbd.keycode == Common::KEYCODE_e)
			_state.setInput(ScriptState::Input::kE, event.type == Common::EVENT_KEYDOWN);
	}
}

bool GogRuntime::waitForInputOrTime(uint32 millis, bool waitForMouseRelease) {
	const uint32 start = _system.getMillis();
	present();
	while (waitForMouseRelease ? _mouseDown : _system.getMillis() - start < millis) {
		Common::Event event;
		while (_system.getEventManager()->pollEvent(event))
			trackInput(event);
		if (Engine::shouldQuit())
			return false;
		updateAmbience();
		_system.delayMillis(5);
	}
	return true;
}

GogRuntime::Result GogRuntime::runMenuCommand(Engine &engine) {
	const MenuCommand command = _menuCommand;
	_menuCommand = MenuCommand::kNone;
	if (command == MenuCommand::kNone)
		return Result::kContinue;
	if (command == MenuCommand::kQuit) {
		engine.quitGame();
		return Result::kHalt;
	}
	Common::Event release;
	release.type = Common::EVENT_LBUTTONUP;
	release.mouse = _mouse;
	trackInput(release);
	if (command == MenuCommand::kScummVM) {
		_atMenuPoll = true;
		engine.openMainMenuDialog();
		_atMenuPoll = false;
		return Engine::shouldQuit() ? Result::kHalt : Result::kContinue;
	}
	const PauseToken pause = engine.pauseEngine();
	if (command == MenuCommand::kTitle) {
		_atMenuPoll = true;
		const bool canSave = canSaveFromMenu();
		_atMenuPoll = false;

		if (canSave) {
			Common::U32StringArray alternatives;
			alternatives.push_back(_("Return without saving"));
			alternatives.push_back(_("Cancel"));
			GUI::MessageDialog confirm(_("Save your game before returning to the main menu?"),
			                           _("Save and return"), alternatives);
			const int choice = confirm.runModal();
			if (choice == GUI::kMessageOK) {
				_atMenuPoll = true;
				const bool saved = engine.saveGameDialog();
				_atMenuPoll = false;
				if (!saved)
					return Result::kContinue;
			} else if (choice != GUI::kMessageAlt) {
				return Result::kContinue;
			}
		} else {
			GUI::MessageDialog confirm(_("Return to the main menu?"), _("Return"), _("Cancel"));
			if (confirm.runModal() != GUI::kMessageOK)
				return Result::kContinue;
		}
		_restartRequested = true;
		return Result::kHalt;
	}
	if (command == MenuCommand::kOptions) {
		GUI::ConfigDialog options;
		options.runModal();
		engine.syncSoundSettings();
		return Result::kContinue;
	}
	GUI::SaveLoadChooser chooser(false);
	const int slot = chooser.runModalWithCurrentTarget();
	if (slot >= 0) {
		const Common::Error loaded = engine.loadGameState(slot);
		if (loaded.getCode() != Common::kNoError) {
			GUI::MessageDialog failure(Common::U32String::format(_("Could not load the saved game (%s)."), loaded.getDesc().c_str()));
			failure.runModal();
		}
	}
	return Result::kContinue;
}

Common::Error GogRuntime::runMenu(Engine &engine) {
	uint32 lastPanoramaTick = 0;
	uint32 lastDragFrame = 0;
	uint32 lastDragUpdate = 0;
	const auto advanceDragTo = [&](uint32 now) {
		// Avoid a large turn if the window or renderer was stalled.
		advancePanoramaDrag(MIN<uint32>(now - lastDragUpdate, 50) / 1000.0);
		lastDragUpdate = now;
	};
	while (!Engine::shouldQuit()) {
		Common::Event event;
		for (;;) {
			_atMenuPoll = true;
			const bool hasEvent = _system.getEventManager()->pollEvent(event);
			_atMenuPoll = false;
			if (!hasEvent)
				break;
			const Node *node = _room ? findNode(*_room, _node) : nullptr;
			if (!node)
				return Common::Error(Common::kReadingFailed, "Current node");
			const bool wasPanning = _panning;
			if (wasPanning && _inputLocks <= 0 &&
			    (event.type == Common::EVENT_MOUSEMOVE || event.type == Common::EVENT_LBUTTONUP))
				advanceDragTo(_system.getMillis());
			const Result result = handleInput(*node, event);
			if (result == Result::kHalt)
				return Common::kNoError;
			if (result != Result::kContinue)
				return Common::Error(Common::kReadingFailed, Common::String::format(
				    "Scene %d/%d/%d stopped at action %u", _room->group, _room->key, _node, _unsupported));
			if (runMenuCommand(engine) == Result::kHalt)
				return Common::kNoError;
			if (!wasPanning && _panning)
				lastDragFrame = lastDragUpdate = _system.getMillis();
			if (!_panning || event.type != Common::EVENT_MOUSEMOVE)
				present();
		}
		const uint32 now = _system.getMillis();
		const bool dragFrame = _panning && _inputLocks <= 0 && now - lastDragFrame >= 16;
		if (dragFrame) {
			advanceDragTo(now);
			lastDragFrame = now;
		}
		const bool scriptTick = hasViewport() && _inputLocks <= 0 && now - lastPanoramaTick >= 33;
		if (scriptTick) {
			lastPanoramaTick = now;
			const Node *node = _room ? findNode(*_room, _node) : nullptr;
			if (!node)
				return Common::Error(Common::kReadingFailed, "Panorama node");
			const Result result = tickPanorama(*node, (now - _timeOrigin) / 1000);
			if (result == Result::kHalt)
				return Common::kNoError;
			if (result != Result::kContinue)
				return Common::Error(Common::kReadingFailed, Common::String::format(
				    "Scene %d/%d/%d stopped at action %u", _room->group, _room->key, _node, _unsupported));
		}
		if (_movieFrameVisible || dragFrame || (scriptTick && !_panning))
			present();
		updateAmbience();
		_system.delayMillis(_panning ? 1 : 10);
	}
	return Common::kNoError;
}

Common::Error GogRuntime::verifyTitleCommands(Engine &engine, bool playIntro) {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_unpacedNarrative = true;
	_state.setFlag(1, 1);
	_state.setFlag(29, playIntro);
	_state.setFlag(44, -1);
	if (enter(1, 1, 1) != Result::kContinue || _room->group != 2 || _room->key != 1 || _node != 50)
		return Common::Error(Common::kReadingFailed, "Title menu command test setup");
	if (!_originalCursorLoaded || !CursorMan.isVisible())
		return Common::Error(Common::kReadingFailed, "Original title menu cursor");
	if (playIntro)
		debug("Journeyman 3 introduction check: authored startup reached the title with the original cursor visible");
	const Node &menu = *findNode(*_room, _node);
	const struct {uint opcode; MenuCommand command;} cases[] = {
		{153, MenuCommand::kLoad}, {154, MenuCommand::kOptions}, {150, MenuCommand::kQuit}
	};
	for (const auto &test : cases) {
		const auto hotspot = Common::find_if(menu.interactions.begin(), menu.interactions.end(), [&test](const Interaction &input) {
			return input.spatialWords.size() == 5 && !input.actions.empty() && input.actions.back().code() == test.opcode;
		});
		if (hotspot == menu.interactions.end())
			return Common::Error(Common::kReadingFailed, "Title menu command hotspot");
		Common::Event event;
		event.type = Common::EVENT_LBUTTONDOWN;
		const auto &bounds = hotspot->spatialWords;
		event.mouse = Common::Point((bounds[0] + bounds[2]) / 2, (bounds[1] + bounds[3]) / 2);
		Common::Event release = event;
		release.type = Common::EVENT_LBUTTONUP;
		_system.getEventManager()->pushEvent(release);
		if (handleInput(menu, event) != Result::kContinue || _menuCommand != test.command || _node != 50)
			return Common::Error(Common::kReadingFailed, Common::String::format("Title menu command %u", test.opcode));
	}
	if (enter(2, 1, 310) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Information menu");
	_state.setFlag(30, 1);
	_atMenuPoll = true;
	Common::MemoryWriteStreamDynamic save(DisposeAfterUse::YES);
	const Common::Error written = writeSave(save);
	_atMenuPoll = false;
	if (written.getCode() != Common::kNoError)
		return Common::Error(Common::kWritingFailed, "Information menu save");
	Common::MemoryReadStream savedState(save.getData(), save.size());
	if (readSave(savedState).getCode() != Common::kNoError || _node != 310)
		return Common::Error(Common::kReadingFailed, "Restore information menu save");

	const auto confirmReturn = [this, &engine](Common::KeyCode key, uint16 ascii) {
		if (runRoomScript(2, 1, 9304) != Result::kContinue || _menuCommand != MenuCommand::kTitle)
			return Result::kInvalid;
		Common::Event event;
		event.type = Common::EVENT_KEYDOWN;
		event.kbd = Common::KeyState(key, ascii);
		_system.getEventManager()->pushEvent(event);
		return runMenuCommand(engine);
	};
	if (confirmReturn(Common::KEYCODE_ESCAPE, Common::ASCII_ESCAPE) != Result::kContinue || restartRequested())
		return Common::Error(Common::kReadingFailed, "Cancel return to title");
	// With the ScummVM save menu unavailable, the primary choice returns directly.
	_inputLocks = 1;
	if (confirmReturn(Common::KEYCODE_RETURN, Common::ASCII_RETURN) != Result::kHalt || !restartRequested())
		return Common::Error(Common::kReadingFailed, "Confirm return to title");
	_menuCommand = MenuCommand::kQuit;
	if (runMenuCommand(engine) != Result::kHalt)
		return Common::Error(Common::kReadingFailed, "Title menu quit");
	debug("Journeyman 3 title menu: original hotspots selected load, options and quit");
	debug("Journeyman 3 information menu: saved state and tested cancel and return to title");
	return Common::kNoError;
}

bool GogRuntime::canLoadFromMenu() const {
	return _atMenuPoll && _depth == 0 && _inputLocks == 0 && !_mouseDown && !_identityPanelPressed && _draggedIdentity < 0 &&
	       !_inventoryGrid.getPixels() && !_identityGrid.getPixels() && !_timeDestinations.getPixels();
}

bool GogRuntime::canSaveFromMenu() const {
	if (!canLoadFromMenu() || !_room || !_pictureEnabled || !_state.flag(30))
		return false;
	if (hasViewport())
		return true;
	// The original information screens can also offer saving after the credits.
	return _room->group == 2 && _room->key == 1 &&
	       (_node == 300 || _node == 310 || _node == 311 || _node == 320 || _node == 321 || _node == 330 || _node == 331);
}

bool GogRuntime::copyTransitionThumbnail(Graphics::Surface &target) const {
	if (!_transitionThumbnail.getPixels())
		return false;
	target.copyFrom(_transitionThumbnail.rawSurface());
	return true;
}

Common::Error GogRuntime::writeSave(Common::WriteStream &stream) const {
	if (!canSaveFromMenu())
		return Common::kWritingFailed;
	stream.writeUint32BE(MKTAG('J', 'M', '3', 'S'));
	stream.writeByte(3);
	stream.writeSint16LE(_room->group);
	stream.writeSint16LE(_room->key);
	stream.writeSint16LE(_node);
	stream.writeFloatLE(float(_pitch));
	stream.writeFloatLE(float(_yaw));
	stream.writeSint16LE(_arthurHint);
	stream.writeSint16LE(_arthurComment);
	stream.writeSint16LE(_pendingArthurHint);
	stream.writeByte(_arthurAutoHintAvailable);
	stream.writeUint32LE(_randomSeed);
	stream.writeByte(_timeBanner.getPixels() != nullptr);
	for (uint index = 0; index < 2048; ++index)
		stream.writeByte(byte(_state.flag(index)));
	for (const TimePosition &position : _timePositions) {
		stream.writeSint16LE(position.room);
		stream.writeSint16LE(position.node);
		stream.writeFloatLE(position.pitch);
		stream.writeFloatLE(position.yaw);
		stream.writeSint16LE(position.selectedItem);
	}
	for (const auto *list : {&_inventory, &_identities}) {
		stream.writeByte(list->size());
		for (int16 id : *list)
			stream.writeByte(id);
	}
	for (const Graphics::ManagedSurface &preview : _timePreviews) {
		stream.writeByte(preview.getPixels() != nullptr);
		if (preview.getPixels()) {
			for (int y = 0; y < kTimePreviewHeight; ++y)
				for (int x = 0; x < kTimePreviewWidth; ++x)
					stream.writeUint16LE(preview.getPixel(x, y));
		}
	}
	return stream.err() ? Common::kWritingFailed : Common::kNoError;
}

Common::Error GogRuntime::readSave(Common::SeekableReadStream &stream) {
	if (stream.readUint32BE() != MKTAG('J', 'M', '3', 'S'))
		return Common::kReadingFailed;
	const byte version = stream.readByte();
	if (version < 1 || version > 3)
		return Common::kReadingFailed;
	const int16 group = stream.readSint16LE();
	const int16 room = stream.readSint16LE();
	const int16 node = stream.readSint16LE();
	const float pitch = stream.readFloatLE();
	const float yaw = stream.readFloatLE();
	const int16 hint = stream.readSint16LE();
	const int16 comment = stream.readSint16LE();
	const int16 pendingHint = version >= 2 ? stream.readSint16LE() : 0;
	const byte autoHintAvailable = version >= 2 ? stream.readByte() : 1;
	const uint32 randomSeed = stream.readUint32LE();
	const byte banner = stream.readByte();
	const Room *destination = findRoom(_rooms, group, room);
	if (!destination || !findNode(*destination, node) || !std::isfinite(pitch) || !std::isfinite(yaw) ||
	    hint < 0 || hint >= 2048 || comment < 0 || comment >= 2048 ||
	    pendingHint < 0 || pendingHint >= 2048 || autoHintAvailable > 1 || banner > 1)
		return Common::kReadingFailed;
	ScriptState state;
	for (uint index = 0; index < 2048; ++index)
		state.setFlag(index, stream.readByte());
	Common::Array<TimePosition> positions = _timePositions;
	for (TimePosition &position : positions) {
		position.room = stream.readSint16LE();
		position.node = stream.readSint16LE();
		position.pitch = stream.readFloatLE();
		position.yaw = stream.readFloatLE();
		position.selectedItem = stream.readSint16LE();
		const Room *target = findRoom(_rooms, position.group, position.room);
		// The original table includes unvisited entries for startup and the ending.
		const bool startup = position.group == 1 && position.room == 0 && position.node == 0;
		const bool ending = position.group == 3 && position.room == 1 && position.node == 1;
		if (!startup && !ending && (!target || !findNode(*target, position.node)))
			return Common::kReadingFailed;
		if (!std::isfinite(position.pitch) || !std::isfinite(position.yaw) || position.selectedItem < 0 || position.selectedItem > 20)
			return Common::kReadingFailed;
	}
	Common::Array<int16> inventory, identities;
	for (auto *list : {&inventory, &identities}) {
		const uint limit = list == &inventory ? 21 : 45;
		const uint count = stream.readByte();
		if (count > limit)
			return Common::kReadingFailed;
		for (uint index = 0; index < count; ++index) {
			const int16 id = stream.readByte();
			if (id >= int(limit) || Common::find(list->begin(), list->end(), id) != list->end())
				return Common::kReadingFailed;
			list->push_back(id);
		}
	}
	const int16 identity = state.flag(44);
	Graphics::ManagedSurface previews[ARRAYSIZE(_timePreviews)];
	if (version >= 3) {
		for (Graphics::ManagedSurface &preview : previews) {
			const byte present = stream.readByte();
			if (present > 1)
				return Common::kReadingFailed;
			if (present) {
				if (stream.size() - stream.pos() < 2 * kTimePreviewWidth * kTimePreviewHeight)
					return Common::kReadingFailed;
				preview.create(kTimePreviewWidth, kTimePreviewHeight, _system.getScreenFormat());
				for (int y = 0; y < kTimePreviewHeight; ++y)
					for (int x = 0; x < kTimePreviewWidth; ++x)
						preview.setPixel(x, y, stream.readUint16LE());
			}
		}
	}
	if (stream.err() || stream.eos() || identity < -1 || identity >= 45 ||
	    (identity >= 0 && Common::find(identities.begin(), identities.end(), identity) == identities.end()) ||
	    state.flag(45) < 0 || state.flag(45) > 20)
		return Common::kReadingFailed;
	if (!loadInterfacePanels())
		return Common::kReadingFailed;
	_transitionThumbnail.free();

	auto *mixer = _system.getMixer();
	mixer->stopHandle(_speechSound);
	mixer->stopHandle(_arthurCueSound);
	mixer->stopHandle(_effectSound);
	_state = state;
	_timePositions = Common::move(positions);
	for (uint i = 0; i < ARRAYSIZE(previews); ++i)
		_timePreviews[i] = Common::move(previews[i]);
	_inventory = Common::move(inventory);
	_identities = Common::move(identities);
	_identityGrid.free();
	_identityPortrait.free();
	_timeBanner.free();
	_inventoryPreviewItem = -1;
	_speechKey = 0;
	_speechIsHint = false;
	_randomSeed = randomSeed;
	_timeOrigin = _system.getMillis();
	_lastScriptSecond = 0;
	_lightningNextTick = 0;
	_pictureEnabled = true;
	_state.setFlag(44, -1);
	if (equipIdentity(identity) != Result::kContinue)
		return Common::kReadingFailed;
	_pitch = pitch;
	_yaw = yaw;
	if (enter(group, room, node) != Result::kContinue)
		return Common::kReadingFailed;
	_arthurHint = hint;
	_arthurComment = comment;
	_pendingArthurHint = pendingHint;
	_arthurAutoHintAvailable = autoHintAvailable;
	_pitch = pitch;
	_yaw = yaw;
	if (setAmbience(100, ambientFadeMillis(30)) != Result::kContinue ||
	    (banner && showTimeBanner() != Result::kContinue))
		return Common::kReadingFailed;
	present();
	debug("Journeyman 3 loaded save: scene %d/%d/%d, pitch %.2f, yaw %.2f", _room->group, _room->key, _node, _pitch, _yaw);
	return Common::kNoError;
}

Common::Error GogRuntime::verifySaveRestore(Engine &engine) {
	initGameScreen();
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	if (!loadInterfacePanels() || enter(23, 3, 15) != Result::kContinue ||
	    collectItem(17, false) != Result::kContinue || grantIdentity(31) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Save test setup");
	_state.setFlag(30, 1);
	_state.setFlag(31, 22);
	_state.setFlag(35, 1);
	_state.setFlag(45, 17);
	_state.setFlag(289, 1);
	_pitch = -5.25;
	_yaw = 216.5;
	const auto home = Common::find_if(_timePositions.begin(), _timePositions.end(), [](const TimePosition &position) {
		return position.group == 22;
	});
	if (home == _timePositions.end())
		return Common::Error(Common::kReadingFailed, "Save test destination");
	*home = TimePosition{22, 3, 12, 0, 301, 0};
	present();
	Common::MemoryWriteStreamDynamic legacyData(DisposeAfterUse::YES);
	_atMenuPoll = true;
	const Common::Error legacyWritten = writeSave(legacyData);
	_atMenuPoll = false;
	if (legacyWritten.getCode() != Common::kNoError)
		return legacyWritten;
	// With no captures yet, v3 appends only the three absent-preview bytes.
	legacyData.getData()[4] = 2;
	captureTimePreview(23);
	if (!_timePreviews[2].getPixels())
		return Common::Error(Common::kReadingFailed, "Save test time preview");
	Graphics::ManagedSurface expectedPreview;
	expectedPreview.copyFrom(_timePreviews[2]);
	_atMenuPoll = true;
	const Common::Error written = engine.saveGameState(98, "Journeyman 3 save checkpoint");
	_atMenuPoll = false;
	if (written.getCode() != Common::kNoError)
		return written;
	const byte shortSave[] = {'J', 'M', '3', 'S', 1};
	Common::MemoryReadStream malformed(shortSave, sizeof(shortSave));
	if (readSave(malformed).getCode() == Common::kNoError || _node != 15 || _state.flag(44) != 31)
		return Common::Error(Common::kReadingFailed, "Corrupt save changed the current scene");
	if (removeIdentity(31) != Result::kContinue || enter(22, 1, 4) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Save test scene change");
	_inventory.clear();
	_timePreviews[2].free();
	home->node = 4;
	const Common::Error restored = engine.loadGameState(98);
	if (restored.getCode() != Common::kNoError)
		return restored;
	if (_room->group != 23 || _room->key != 3 || _node != 15 || _pitch != -5.25 || _yaw != 216.5 ||
	    _state.flag(44) != 31 || _state.flag(45) != 17 || !_state.flag(289) || !_identityPortrait.getPixels() ||
	    _inventory.size() != 1 || _inventory[0] != 17 || _identities.size() != 1 || _identities[0] != 31)
		return Common::Error(Common::kReadingFailed, "Saved scene state differs after loading");
	if (_timePreviews[2].w != kTimePreviewWidth || _timePreviews[2].h != kTimePreviewHeight)
		return Common::Error(Common::kReadingFailed, "Saved time preview dimensions");
	for (int y = 0; y < kTimePreviewHeight; ++y)
		if (memcmp(_timePreviews[2].getBasePtr(0, y), expectedPreview.getBasePtr(0, y), kTimePreviewWidth * 2))
			return Common::Error(Common::kReadingFailed, "Saved time preview pixels");
	debug("Journeyman 3 save check: restored temporal preview pixel for pixel");
	debug("Journeyman 3 save check: restored camera, identity, inventory and flags at 23/3/15");
	Common::MemoryReadStream legacySave(legacyData.getData(), legacyData.size() - ARRAYSIZE(_timePreviews));
	if (readSave(legacySave).getCode() != Common::kNoError || _timePreviews[2].getPixels())
		return Common::Error(Common::kReadingFailed, "Restore pre-preview save");
	debug("Journeyman 3 save check: loaded a version 2 save without temporal previews");
	if (verifyTimePanelSelection(0) != Result::kContinue || _room->group != 22 || _room->key != 3 || _node != 12 || _yaw != 301)
		return Common::Error(Common::kReadingFailed, "Saved time destination");
	debug("Journeyman 3 save check: traveled to restored destination 22/3/12");
	return Common::kNoError;
}

bool GogRuntime::hasViewport() const {
	return _panorama.getPixels() || _backgroundInViewport;
}

int GogRuntime::overlayFrame(Overlay &overlay, uint32 now) {
	if (overlay.indexed) {
		const int frame = _state.flag(overlay.condition);
		return frame > 0 && uint(frame) <= overlay.frames ? frame - 1 : -1;
	}
	bool enabled;
	if (!_state.testCondition(overlay.condition, enabled) || !enabled) {
		overlay.playing = false;
		return -1;
	}
	if (!overlay.oneShot)
		return (uint64(now - _imageStart) * overlay.frameRate / 1000) % overlay.frames;
	if (!overlay.playing) {
		overlay.playing = true;
		overlay.start = now;
	}
	const uint64 frame = uint64(now - overlay.start) * overlay.frameRate / 1000;
	const bool reverse = overlay.signedDirection && _state.flag(overlay.condition) < 0;
	if (frame < overlay.frames)
		return reverse && frame ? overlay.frames - frame : frame;
	overlay.playing = false;
	_state.setFlag(overlay.condition, 0);
	return reverse ? 1 : overlay.frames - 1;
}

void GogRuntime::present(int black, int white) {
	if (!_pictureEnabled || _deferScenePresentation) {
		const uint32 now = _system.getMillis();
		for (Overlay &overlay : _overlays) {
			if (overlay.oneShot)
				overlayFrame(overlay, now);
		}
		return;
	}
	updateSceneCursor();
	if (_panorama.getPixels()) {
		presentPanorama(90, white, black);
		return;
	}
	if (!_background.getPixels())
		return;
	_movieFrameVisible = false;
	Graphics::ManagedSurface buffer;
	buffer.copyFrom(_background);
	const uint32 now = _system.getMillis();
	for (Overlay &overlay : _overlays) {
		const int frame = overlayFrame(overlay, now);
		if (frame >= 0) {
			const int width = overlay.image.w / overlay.frames;
			buffer.blitFrom(overlay.image, Common::Rect(frame * width, 0, (frame + 1) * width, overlay.image.h), overlay.position);
		}
	}
	drawArtifactMask(buffer);
	if (black)
		adjustBrightness565(buffer, 100 - black, false);
	if (white)
		blendWhite565(buffer, white);
	const int top = _backgroundInViewport ? kViewportTop : 0;
	_system.copyRectToScreen(buffer.getPixels(), buffer.pitch, 0, top, buffer.w, buffer.h);
	if (_backgroundInViewport)
		drawInterfacePanels();
	_system.updateScreen();
}

bool GogRuntime::loadInterfacePanels() {
	if (_topPanel.getPixels())
		return true;
	Common::File file;
	ImageArchive archive;
	if (!file.open(_root.getChild("graph.arc")) || !archive.readIndex(file, ImageKind::kBitmap))
		return false;

	// Legacy.exe composes these archive members into the interface backing surface at 0x419790.
	Graphics::ManagedSurface top, bottom;
	const Graphics::PixelFormat format = _system.getScreenFormat();
	if (!loadGraphBitmap(archive, file, 30, format, top) ||
	    !loadGraphBitmap(archive, file, 31, format, bottom) ||
	    !loadGraphBitmap(archive, file, 33, format, _identityProjector) ||
	    !loadGraphBitmap(archive, file, 38, format, _arthurPortrait) ||
	    top.w != kScreenWidth || top.h != kViewportTop ||
	    bottom.w != kScreenWidth || bottom.h != kScreenHeight - kViewportBottom ||
	    _identityProjector.w != kIdentityPortrait.width() || _identityProjector.h < kIdentityPortrait.height() ||
	    _arthurPortrait.w != kArthurPortrait.width() || _arthurPortrait.h != kArthurPortrait.height())
		return false;
	// Legacy.exe loads 113–116 in the panel atlas. Each pair is the normal and lit icon.
	for (uint i = 0; i < ARRAYSIZE(_arthurButtons); ++i) {
		const Common::Rect &button = i < 2 ? kArthurComment : kArthurHint;
		Graphics::ManagedSurface &sprite = _arthurButtons[i];
		if (!loadGraphBitmap(archive, file, 113 + i, format, sprite) ||
		    sprite.w != button.width() - 1 || sprite.h != button.height() - 1)
			return false;
	}
	for (uint i = 0; i < ARRAYSIZE(kTimeBannerBitmaps); ++i) {
		Graphics::ManagedSurface &label = _timeBannerLabels[i];
		if (!loadGraphBitmap(archive, file, kTimeBannerBitmaps[i], format, label) ||
		    label.w != kTimePanel.width() || label.h != kTimePanel.height())
			return false;
	}
	if (!loadGraphBitmap(archive, file, 112, format, _timeDestinationFrame) ||
	    _timeDestinationFrame.w != 374 || _timeDestinationFrame.h != 36)
		return false;
	_topPanel = Common::move(top);
	_bottomPanel = Common::move(bottom);
	return true;
}

void GogRuntime::drawInterfacePanels() {
	if (_topPanel.getPixels()) {
		_system.copyRectToScreen(_topPanel.getPixels(), _topPanel.pitch, 0, 0, _topPanel.w, _topPanel.h);
		_system.copyRectToScreen(_bottomPanel.getPixels(), _bottomPanel.pitch, 0, kViewportBottom,
		                         _bottomPanel.w, _bottomPanel.h);
	}
	drawInventory();
	const Graphics::ManagedSurface &portrait = _identityPortrait.getPixels() ? _identityPortrait : _identityProjector;
	if ((_identityPortrait.getPixels() || !_identities.empty()) && portrait.getPixels())
		_system.copyRectToScreen(portrait.getPixels(), portrait.pitch,
		                         kIdentityPortrait.left, kIdentityPortrait.top,
		                         kIdentityPortrait.width(), kIdentityPortrait.height());
	if (_state.flag(47)) {
		// The original panel blits member 38 at (496, 388) after Arthur is activated.
		if (_arthurPortrait.getPixels())
			_system.copyRectToScreen(_arthurPortrait.getPixels(), _arthurPortrait.pitch, kArthurPortrait.left,
			                         kArthurPortrait.top, _arthurPortrait.w, _arthurPortrait.h);
		const bool interactive = !_inventoryGrid.getPixels() && !_identityGrid.getPixels() &&
		                         !_timeDestinations.getPixels() && _draggedIdentity < 0 && _inputLocks <= 0;
		const Common::Rect buttons[] = {kArthurComment, kArthurHint};
		const int16 speech[] = {_arthurComment, _arthurHint};
		for (uint i = 0; i < ARRAYSIZE(buttons); ++i) {
			const Common::Rect &button = buttons[i];
			const Graphics::ManagedSurface &sprite = _arthurButtons[2 * i + (interactive && button.contains(_mouse))];
			if (speech[i] && sprite.getPixels())
				_system.copyRectToScreen(sprite.getPixels(), sprite.pitch, button.left, button.top, sprite.w, sprite.h);
		}
	}
	if (_identityGrid.getPixels()) {
		const int top = kViewportBottom - _identityGrid.h;
		_system.copyRectToScreen(_identityGrid.getPixels(), _identityGrid.pitch, kIdentityGridLeft,
		                         top, _identityGrid.w, _identityGrid.h);
		const int cell = identityChoiceAt(_mouse);
		if (cell >= 0) {
			const int x = kIdentityGridLeft + 1 + cell % kIdentityColumns * kIdentityCellWidth;
			const int y = top + 1 + cell / kIdentityColumns * kIdentityCellHeight;
			drawPanelSelection(Common::Rect(x, y, x + kIdentityCellWidth, y + kIdentityCellHeight));
		}
	}
	drawTimePanel();
}

void GogRuntime::drawTimePanel() {
	const int label = _room ? timeBannerIndex(_room->group) : -1;
	const Graphics::ManagedSurface *banner = _timeBanner.getPixels() ? &_timeBanner :
	    label >= 0 && !_state.flag(46) ? &_timeBannerLabels[label] : nullptr;
	if (banner && banner->getPixels())
		_system.copyRectToScreen(banner->getPixels(), banner->pitch, kTimePanel.left, kTimePanel.top,
		                         kTimePanel.width() - 1, kTimePanel.height() - 1);
	const bool open = _timeDestinations.getPixels() != nullptr;
	int frameSlot = -1;
	if (open) {
		_system.copyRectToScreen(_timeDestinations.getPixels(), _timeDestinations.pitch, kTimeListLeft, kViewportTop,
		                         _timeDestinations.w, _timeDestinations.h);
		const int slot = _timeMenuFocus >= 0 ? _timeMenuFocus : timeDestinationAt(_mouse);
		if (timeDestinationAvailable(slot)) {
			frameSlot = slot;
		} else if (slot < 0 && label >= 0 && label < int(ARRAYSIZE(_timePreviews))) {
			for (int row = 0; row < (_timeDestinations.h - 1) / kTimeDestinationHeight; ++row) {
				if (_state.flag(31 + row) == _room->group) {
					frameSlot = row;
					break;
				}
			}
		}
	}
	if (!banner || !timePanelEnabled())
		return;
	Graphics::Surface *screen = _system.lockScreen();
	if (!screen)
		return;
	if (frameSlot >= 0)
		screen->copyRectToSurfaceWithKey(_timeDestinationFrame.rawSurface(), kTimeListLeft + 3,
		                                kViewportTop + 3 + frameSlot * kTimeDestinationHeight,
		                                _timeDestinationFrame.getBounds(), screen->format.RGBToColor(255, 255, 255));
	const bool active = open || _timePanelHeld || kTimePanel.contains(_mouse);
	const uint32 color = active ? screen->format.RGBToColor(255, 207, 123) : screen->format.RGBToColor(224, 161, 162);
	const int x = kTimePanel.right - 13;
	const int y = kTimePanel.top + 11;
	const int tip = y + (open ? -3 : 3);
	screen->drawLine(x - 4, y, x, tip, color);
	screen->drawLine(x, tip, x + 4, y, color);
	_system.unlockScreen();
}

PanoramaProjection GogRuntime::panoramaProjection(double fov) const {
	double pitch = _pitch;
	double roll = 0;
	if (_swayPeriod) {
		const uint32 elapsed = _system.getMillis() - _swayStart;
		const uint32 ticks = uint64(elapsed) * 30 / 1000;
		const double phase = ((2 * ticks) % _swayPeriod) * 6.2831852 / _swayPeriod;
		const double offset = sin(phase) * _swayAmplitude;
		const double direction = (_swayDirection - _yaw) * kRadians;
		pitch -= sin(direction) * offset;
		roll = cos(direction) * offset;
	}
	return PanoramaProjection(_panorama.w, _panorama.h, _panoramaView.w, _panoramaView.h,
	                          pitch, _yaw, fov, roll, -_panoramaPitch, _panoramaYaw + 90);
}

void GogRuntime::updateLightning() {
	if (!_lightning.minDelay)
		return;
	const uint32 tick = uint64(_system.getMillis() - _timeOrigin) * 30 / 1000;
	if (tick < _lightningNextTick || tick == _lightningLastTick)
		return;
	_lightningLastTick = tick;
	if (_lightningStrength < 100) {
		_lightningStrength = randomInclusive(_lightning.minStrength, _lightning.maxStrength);
		_lightningDuration = randomInclusive(_lightning.minDuration, _lightning.maxDuration);
		_lightningFlicker = _lightningDuration > 2 || randomInclusive(0, 10) > 4;
	} else if (_lightningFlicker) {
		_lightningStrength = randomInclusive(_lightning.minStrength, _lightning.maxStrength);
	}
	if (tick >= _lightningNextTick + _lightningDuration) {
		_lightningNextTick = tick + randomInclusive(_lightning.minDelay * 30, _lightning.maxDelay * 30);
		_lightningStrength = 0;
	}
}

void GogRuntime::presentPanorama(double fov, int white, int black) {
	_movieFrameVisible = false;
	Graphics::ManagedSurface &source = _panoramaComposite;
	if (source.w != _panorama.w || source.h != _panorama.h || source.format != _panorama.format)
		source.create(_panorama.w, _panorama.h, _panorama.format);
	source.blitFrom(_panorama);
	const uint32 now = _system.getMillis();
	for (Overlay &overlay : _overlays) {
		const int frame = overlayFrame(overlay, now);
		if (frame < 0)
			continue;
		const int width = overlay.image.w / overlay.frames;
		const int offset = frame * width;
		const int x = (overlay.position.x % source.w + source.w) % source.w;
		const int cut = MIN<int>(width, source.w - x);
		source.blitFrom(overlay.image, Common::Rect(offset, 0, offset + cut, overlay.image.h),
		                Common::Point(x, overlay.position.y));
		if (cut < width)
			source.blitFrom(overlay.image, Common::Rect(offset + cut, 0, offset + width, overlay.image.h),
			                Common::Point(0, overlay.position.y));
	}
	if (_panoramaLine) {
		const Common::Point anchor = _panoramaLine->anchor;
		Common::Point tip = _panoramaLine->tip;
		if (ABS(tip.x - anchor.x) > source.w / 2)
			tip.x += tip.x > anchor.x ? -source.w : source.w;
		const uint32 color = _panoramaLine->onTarget ? source.format.RGBToColor(148, 90, 46) : source.format.RGBToColor(74, 45, 23);
		for (int copy : {-1, 0, 1})
			source.drawThickLine(anchor.x + copy * source.w, anchor.y, tip.x + copy * source.w, tip.y, 8, 8, color);
	}

	const PanoramaProjection projection = panoramaProjection(fov);
	int brightness = 100;
	double closest = 120.0;
	for (const LightCue &cue : _lightCues) {
		ProjectionPoint point;
		if (!projection.screenPoint(cue.x, cue.y, point))
			continue;
		const double x = point.x - _panoramaView.w / 2;
		const double y = point.y - _panoramaView.h / 2;
		const double distance = sqrt(x * x + y * y);
		if (distance < closest) {
			closest = distance;
			brightness = cue.brightness + (100 - cue.brightness) * distance / 120.0;
		}
	}
	projection.render(source, _panoramaView, brightness);
	updateLightning();
	if (_lightningStrength > 0 && _lightningStrength < 100)
		blendWhite565(_panoramaView, _lightningStrength);
	if (white)
		blendWhite565(_panoramaView, white);
	if (black)
		adjustBrightness565(_panoramaView, 100 - black, false);
	if (_lightningStrength >= 100)
		adjustBrightness565(_panoramaView, _lightningStrength, true);
	_system.copyRectToScreen(_panoramaView.getPixels(), _panoramaView.pitch, 0, kViewportTop,
	                         _panoramaView.w, _panoramaView.h);
	drawInterfacePanels();
	_system.updateScreen();
}

Common::Error GogRuntime::playGameMovie(const Common::FSNode &node, MoviePlayback &playback,
                                        const MoviePresentation &presentation) {
	const bool cursorWasVisible = CursorMan.isVisible();
	CursorMan.showMouse(false);
	const Common::Error result = playMovie(node, _system, playback, presentation);
	CursorMan.showMouse(cursorWasVisible);
	if (result.getCode() == Common::kNoError && playback.shownFrames)
		_movieFrameVisible = true;
	return result;
}

GogRuntime::Result GogRuntime::playLogo(const Action &action) {
	if (action.arity())
		return Result::kInvalid;
	const uint opcode = action.code();
	const char *name = opcode == 160 ? "RedOrb.mov" : "Presto.mov";
	MoviePlayback playback;
	const auto directory = _root.getChild("data").getChild("QT");
	const Common::Error error = playGameMovie(directory.getChild(name), playback, MoviePresentation());
	_state.setFlag(24, playback.skipped || error.getCode() != Common::kNoError);
	if (error.getCode() != Common::kNoError) {
		warning("Journeyman 3: %s", error.getDesc().c_str());
		return Result::kInvalid;
	}
	debug("Journeyman 3 action %u: %s, %u/%u frames, %u ms, skipped=%d, canceled=%d",
	      opcode, name, playback.shownFrames, playback.totalFrames, playback.elapsedMs,
	      playback.skipped, playback.canceled);
	return playback.canceled ? Result::kHalt : Result::kContinue;
}

GogRuntime::Result GogRuntime::alignForMovie(const MovieSegment &segment) {
	double pitch, yaw;
	if (!segmentView(segment, false, pitch, yaw))
		return Result::kContinue;
	return alignView(pitch, yaw);
}

GogRuntime::Result GogRuntime::alignView(double pitch, double yaw) {
	if (!_panorama.getPixels())
		return Result::kContinue;
	const double pitchDelta = pitch - _pitch;
	double yawDelta = fmod(yaw - _yaw + 720.0, 360.0);
	if (yawDelta > 180)
		yawDelta -= 360;
	const double distance = hypot(pitchDelta, yawDelta);
	if (distance < 0.001)
		return Result::kContinue;
	const double duration = distance / 3 + 10;
	const double initialPitch = _pitch, initialYaw = _yaw;
	const uint32 start = _system.getMillis();
	for (uint32 previous = uint32(-1);;) {
		const uint32 elapsed = _system.getMillis() - start;
		const uint32 ticks = uint64(elapsed) * 30 / 1000;
		if (ticks >= duration)
			break;
		if (ticks == previous) {
			_system.delayMillis(2);
			continue;
		}
		previous = ticks;
		Common::Event event;
		bool skip = false;
		while (_system.getEventManager()->pollEvent(event)) {
			trackInput(event);
			skip |= event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE;
		}
		if (Engine::shouldQuit())
			return Result::kHalt;
		if (skip)
			break;
		double fraction = ticks / duration;
		if (duration >= 15) {
			if (fraction < 0.5)
				fraction = 2 * fraction * fraction;
			else
				fraction = 1 - 2 * (1 - fraction) * (1 - fraction);
		}
		_pitch = initialPitch + fraction * pitchDelta;
		_yaw = initialYaw + fraction * yawDelta;
		present();
	}
	_pitch = pitch;
	_yaw = yaw;
	present();
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::enterMovieDestination(const MovieSegment &segment, uint index) {
	int16 node = segment.end.node;
	if (!node) {
		if (index >= _movieFallbackNodes.size())
			return Result::kUnsupported;
		node = _movieFallbackNodes[index];
	}
	const int16 room = segment.end.room ? segment.end.room : _movieFallbackRoom;
	const bool previousDeferral = _deferScenePresentation;
	_deferScenePresentation = true;
	Result result = enter(_room->group, room ? room : _room->key, node);
	if (result == Result::kContinue)
		result = setAmbience(100, 15 * 1000 / 30);
	_deferScenePresentation = previousDeferral;
	return result;
}

GogRuntime::Result GogRuntime::playMovieRange(const Room &room, const MovieSegment &first,
                                            const MovieSegment &last, MoviePlayback &playback,
                                            Graphics::ManagedSurface *lastFrame, const MovieWalk *walk,
                                            const Common::Rect *placement, const Common::Functor1<int, void> *onFrame) {
	const bool windowed = hasViewport();
	const Common::String name = Common::String::format("%s%s.mov", room.archiveTag,
	                                                 first.key >= 1000 ? "anim" : "walk");
	const auto directory = _root.getChild("data").getChild(room.archiveTag);
	MoviePresentation presentation;
	presentation.top = windowed ? kViewportTop : -1;
	presentation.preserveScreen = windowed;
	if (placement) {
		presentation.left = placement->left;
		presentation.top = placement->top + (windowed ? kViewportTop : 0);
		presentation.sourceRect = *placement;
		presentation.preserveScreen = true;
	}
	presentation.firstFrame = first.firstFrame;
	presentation.lastFrame = last.lastFrame;
	presentation.segmentFrameRate = 15;
	presentation.lastFrameImage = lastFrame;
	presentation.walk = walk;
	presentation.unpaced = _unpacedRoute;
	presentation.enableAlternateAudio = _state.flag(25);
	_state.setFlag(25, 0);
	const Common::Functor0Mem<void, GogRuntime> ambience(this, &GogRuntime::updateAmbience);
	const Common::Functor0Mem<void, GogRuntime> panels(this, &GogRuntime::drawInterfacePanels);
	presentation.onTick = &ambience;
	presentation.onFirstFrame = windowed ? &panels : nullptr;
	presentation.onFrame = onFrame;
	const Common::Error error = playGameMovie(directory.getChild(name), playback, presentation);
	if (presentation.enableAlternateAudio)
		_state.setFlag(26, 0);
	if (error.getCode() != Common::kNoError) {
		warning("Journeyman 3: %s", error.getDesc().c_str());
		return Result::kInvalid;
	}
	_state.setFlag(24, playback.skipped);
	if (playback.mouseButtonChanged) {
		Common::Event event;
		event.type = playback.mouseButtonDown ? Common::EVENT_LBUTTONDOWN : Common::EVENT_LBUTTONUP;
		event.mouse = playback.mouseButtonPosition;
		trackInput(event);
	}
	return playback.canceled ? Result::kHalt : Result::kContinue;
}

GogRuntime::Result GogRuntime::playMovieSegment(const Action &action) {
	const bool conditional = action.code() == 66;
	const bool extraAlignment = action.code() == 67;
	const bool separateAlignment = action.code() == 95;
	const bool positioned = action.code() == 91;
	const bool fadesAmbience = action.code() == 94;
	const uint operands = positioned ? 5 : conditional || extraAlignment || fadesAmbience ? 3 : separateAlignment ? 2 : 1;
	if (action.arity() != operands || !_room)
		return Result::kInvalid;
	if (fadesAmbience && (action.words[1] < 0 || action.words[2] < 0))
		return Result::kInvalid;
	Common::Rect placement;
	if (positioned) {
		const int x = action.words[1], y = action.words[2];
		const int width = action.words[3], height = action.words[4];
		if (x < 0 || y < 0 || width <= 0 || height <= 0 || x + width > kScreenWidth ||
		    y + height > (hasViewport() ? kViewportHeight : kScreenHeight))
			return Result::kInvalid;
		placement = Common::Rect(x, y, x + width, y + height);
	}

	int16 key = action.words[separateAlignment ? 1 : 0];
	if (conditional) {
		bool enabled;
		if (!_state.testCondition(key, enabled))
			return Result::kInvalid;
		key = action.words[enabled ? 1 : 2];
	}
	const Room &source = _movieSourceRoom ? *_movieSourceRoom : *_room;
	_movieSourceRoom = nullptr;
	const int index = movieSegmentIndex(source, key);
	if (index < 0)
		return Result::kInvalid;
	const MovieSegment &segment = source.movieSegments[index];
	const bool moves = action.code() == 64 || conditional || extraAlignment;
	const bool enterBefore = moves && segment.end.yaw >= 0;
	if (!separateAlignment || action.words[0]) {
		const int alignmentIndex = separateAlignment ? movieSegmentIndex(source, action.words[0]) : index;
		if (alignmentIndex < 0)
			return Result::kInvalid;
		const Result alignment = alignForMovie(source.movieSegments[alignmentIndex]);
		if (alignment != Result::kContinue)
			return alignment;
	}
	if (enterBefore) {
		const Result result = enterMovieDestination(segment, 0);
		if (result != Result::kContinue)
			return result;
	}

	MoviePlayback playback;
	struct AmbienceFade {
		GogRuntime &runtime;
		int frame, duration;
		Result result;
		void update(int currentFrame) {
			if (frame && currentFrame >= frame) {
				frame = 0;
				result = runtime.setAmbience(100, ambientFadeMillis(duration));
				debug("Journeyman 3 movie ambience: restored full volume at frame %d over %d ticks", currentFrame, duration);
			}
		}
	};
	AmbienceFade fade{*this, fadesAmbience ? action.words[1] : 0, fadesAmbience ? action.words[2] : 0, Result::kContinue};
	const Common::Functor1Mem<int, void, AmbienceFade> updateFade(&fade, &AmbienceFade::update);
	Graphics::ManagedSurface *lastFrame = action.code() == 90 && _backgroundInViewport ? &_background : nullptr;
	if (separateAlignment)
		_state.setFlag(23, 0);
	const Result result = playMovieRange(source, segment, segment, playback, lastFrame, nullptr,
	                                    positioned ? &placement : nullptr, fade.frame ? &updateFade : nullptr);
	if (separateAlignment)
		_state.setFlag(23, 1);
	if (result != Result::kContinue)
		return result;
	if (fade.result != Result::kContinue)
		return fade.result;
	if (fade.frame) {
		const Result restore = setAmbience(100, ambientFadeMillis(7));
		if (restore != Result::kContinue)
			return restore;
	}
	if (moves && !enterBefore) {
		const Result arrival = enterMovieDestination(segment, 0);
		if (arrival != Result::kContinue)
			return arrival;
	}
	if (_panorama.getPixels() && !separateAlignment)
		segmentView(segment, true, _pitch, _yaw);
	if (extraAlignment && enterBefore && action.words[2] >= 0) {
		const Result reorientation = alignView(action.words[1], action.words[2]);
		if (reorientation != Result::kContinue)
			return reorientation;
	}
	debug("Journeyman 3 action %u: %s%s.mov, segment %d, range %u-%u, %u/%u frames, skipped=%d",
	      action.code(), source.archiveTag, segment.key >= 1000 ? "anim" : "walk",
	      segment.key, segment.firstFrame, segment.lastFrame, playback.shownFrames,
	      playback.totalFrames, playback.skipped);
	return Result::kContinue;
}

bool GogRuntime::mustStopWalking(const MovieSegment &segment) {
	const Room *room = segment.end.room ? findRoom(_rooms, _room->group, segment.end.room) : _room;
	if (!room)
		return false;
	const int16 item = _state.flag(45);
	for (const WalkStopRule &rule : room->walkStops) {
		bool enabled;
		if (_state.testCondition(rule.condition, enabled) && enabled &&
		    Common::find(rule.nodes.begin(), rule.nodes.end(), segment.end.node) != rule.nodes.end() &&
		    (!item || Common::find(rule.items.begin(), rule.items.end(), item) != rule.items.end()))
			return true;
	}
	return false;
}

GogRuntime::Result GogRuntime::walkMovieSegments(const Action &action) {
	const bool single = action.code() == 65;
	const bool circular = action.code() == 71;
	if (!_room || action.arity() != (single ? 1u : circular ? 3u : 2u))
		return Result::kInvalid;
	const int16 firstKey = action.words[0], lastKey = single ? firstKey : action.words[1];
	const Room &source = _movieSourceRoom ? *_movieSourceRoom : *_room;
	_movieSourceRoom = nullptr;
	const int start = movieSegmentIndex(source, firstKey);
	const int end = start + lastKey - firstKey;
	if (start < 0 || end < start || uint(end) >= source.movieSegments.size())
		return Result::kInvalid;
	const MovieSegment &first = source.movieSegments[start];
	const MovieSegment &last = source.movieSegments[end];
	if (last.key != lastKey || (firstKey < 1000) != (lastKey < 1000) || first.firstFrame > last.lastFrame)
		return Result::kUnsupported;

	const int offset = circular ? action.words[2] : 0;
	if (offset < 0 || offset > end - start)
		return Result::kInvalid;
	const Result alignment = alignForMovie(source.movieSegments[start + offset]);
	if (alignment != Result::kContinue)
		return alignment;
	const int initialDestination = action.code() == 69 ? start : action.code() == 70 ? end : -1;
	if (initialDestination >= 0) {
		const Result arrival = enterMovieDestination(source.movieSegments[initialDestination], initialDestination - start);
		if (arrival != Result::kContinue)
			return arrival;
	}
	const Common::Functor1Mem<const MovieSegment &, bool, GogRuntime> forceStop(this, &GogRuntime::mustStopWalking);
	const MovieWalk walk{&first, uint(end - start + 1), uint(offset), circular, _mouseDown, &forceStop};
	MoviePlayback playback;
	const Result result = playMovieRange(source, first, last, playback, nullptr, &walk);
	if (result != Result::kContinue)
		return result;

	const int frame = playback.lastShownFrame >= 0 ? playback.lastShownFrame : source.movieSegments[start + offset].firstFrame;
	int completed = start;
	while (completed < end && frame > source.movieSegments[completed].lastFrame)
		++completed;
	const MovieSegment &destination = source.movieSegments[completed];
	if (completed != initialDestination) {
		const Result arrival = enterMovieDestination(destination, completed - start);
		if (arrival != Result::kContinue)
			return arrival;
	}
	if (_panorama.getPixels())
		segmentView(destination, true, _pitch, _yaw);
	debug("Journeyman 3 action %u: %s, segments %d-%d, range %u-%u, %u/%u frames, scene %d/%d/%d",
	      action.code(), source.archiveTag, firstKey, lastKey, first.firstFrame, last.lastFrame,
	      playback.shownFrames, playback.totalFrames, _room->group, _room->key, _node);
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::playNarrative(const Action &action) {
	const int16 id = action.words[0];
	if (action.arity() != 1 || !_room || id < 1 || id > 99)
		return Result::kInvalid;

	Common::Array<MovieCaption> captions;
	Common::File graph;
	ImageArchive archive;
	for (const NarrativeCue &cue : _narrativeCues) {
		if (cue.movie != id)
			continue;
		if (!graph.isOpen() && (!graph.open(_root.getChild("graph.arc")) || !archive.readIndex(graph, ImageKind::kBitmap)))
			return Result::kInvalid;
		MovieCaption caption;
		caption.cue = cue;
		if (!loadGraphBitmap(archive, graph, 307 + cue.bitmap, _system.getScreenFormat(), caption.image) ||
		    caption.image.w != 396 || caption.image.h != 28)
			return Result::kInvalid;
		captions.push_back(Common::move(caption));
	}

	const Common::String name = Common::String::format("%sNIS_%02d.mov", _room->archiveTag, id);
	const auto directory = _root.getChild("data").getChild(_room->archiveTag);
	MoviePresentation presentation;
	presentation.top = 64;
	presentation.captions = &captions;
	presentation.unpaced = _unpacedNarrative;
	MoviePlayback playback;
	const Common::Error error = playGameMovie(directory.getChild(name), playback, presentation);
	_state.setFlag(24, playback.skipped || error.getCode() != Common::kNoError);
	if (error.getCode() != Common::kNoError) {
		warning("Journeyman 3: %s", error.getDesc().c_str());
		return Result::kInvalid;
	}
	debug("Journeyman 3 NIS %d: %s, %u/%u frames, %u caption frames, skipped=%d, canceled=%d",
	      id, name.c_str(), playback.shownFrames, playback.totalFrames, playback.captionFrames,
	      playback.skipped, playback.canceled);
	return playback.canceled ? Result::kHalt : Result::kContinue;
}

Common::Error GogRuntime::verifyMovieTransitions() {
	initGameScreen();
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	if (!loadInterfacePanels() || enter(11, 1, 7) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Movie transition setup");

	struct OpeningPixel {
		OSystem &system;
		uint32 marker;
		bool observed;
		bool preserved;
		bool cursorHidden;
		bool read(uint32 &pixel) {
			const Graphics::Surface *screen = system.lockScreen();
			if (!screen)
				return false;
			pixel = screen->getPixel(320, 204);
			system.unlockScreen();
			return true;
		}
		void beforeFrame(int frame) {
			cursorHidden &= !CursorMan.isVisible();
			if (frame == 0) {
				uint32 pixel;
				observed = true;
				preserved = read(pixel) && pixel == marker;
			}
		}
	} probe{_system, _system.getScreenFormat().RGBToColor(255, 0, 255), false, true, true};
	uint32 pixel;
	const Action enablePicture{(1 << 8) | 143, {0}};
	_system.fillScreen(kViewport, probe.marker);
	if (executeHostAction(enablePicture, _state) != Result::kContinue ||
	    !probe.read(pixel) || pixel != probe.marker)
		return Common::Error(Common::kReadingFailed, "Immediate video enable repainted the scene");

	MoviePresentation opening;
	opening.unpaced = true;
	opening.lastFrame = 1;
	const Common::Functor1Mem<int, void, OpeningPixel> beforeFrame(&probe, &OpeningPixel::beforeFrame);
	opening.onFrame = &beforeFrame;
	MoviePlayback playback;
	const auto logo = _root.getChild("data").getChild("QT").getChild("RedOrb.mov");
	if (playGameMovie(logo, playback, opening).getCode() != Common::kNoError ||
	    playback.shownFrames != 2 || !probe.observed || !probe.preserved ||
	    !probe.read(pixel) || pixel == probe.marker)
		return Common::Error(Common::kReadingFailed, "Full-screen movie first frame");
	if (!probe.cursorHidden || !CursorMan.isVisible())
		return Common::Error(Common::kReadingFailed, "Movie cursor visibility and restoration");

	Common::Event skip;
	skip.type = Common::EVENT_KEYDOWN;
	skip.kbd = Common::KeyState(Common::KEYCODE_ESCAPE);
	CursorMan.showMouse(false);
	_system.getEventManager()->pushEvent(skip);
	if (playGameMovie(logo, playback, opening).getCode() != Common::kNoError ||
	    !playback.skipped || playback.shownFrames || CursorMan.isVisible())
		return Common::Error(Common::kReadingFailed, "Skipped movie changed an already hidden cursor");
	CursorMan.showMouse(true);
	debug("Journeyman 3 movie cursor check: hidden during playback, previous visibility restored after end or skip");

	const uint32 logoLastPixel = pixel;
	if (enter(11, 1, 7) != Result::kContinue || !probe.read(pixel) || pixel != logoLastPixel)
		return Common::Error(Common::kReadingFailed, "Scene loading replaced the last full-screen frame");
	present();
	if (!probe.read(pixel) || pixel != _panoramaView.getPixel(320, 204 - kViewportTop))
		return Common::Error(Common::kReadingFailed, "Scene after the full-screen movie");

	const Room &atlantis = *_room;
	const int index = movieSegmentIndex(atlantis, 1006);
	if (index < 0)
		return Common::Error(Common::kReadingFailed, "Atlantis movie transition record");
	const MovieSegment &segment = atlantis.movieSegments[index];
	_system.fillScreen(kViewport, probe.marker);
	if (enterMovieDestination(segment, 0) != Result::kContinue || _node != 207 ||
	    !probe.read(pixel) || pixel != probe.marker)
		return Common::Error(Common::kReadingFailed, "Atlantis showed the destination before playback");
	_unpacedRoute = true;
	if (playMovieRange(atlantis, segment, segment, playback) != Result::kContinue ||
	    playback.shownFrames != uint(segment.lastFrame - segment.firstFrame + 1) ||
	    !probe.read(pixel) || pixel == probe.marker)
		return Common::Error(Common::kReadingFailed, "Atlantis movie first frame");
	const uint32 atlantisLastPixel = pixel;
	if (enter(11, 1, 7) != Result::kContinue || hover(*findNode(*_room, _node)) != Result::kContinue ||
	    _node != 207 || !_movieFrameVisible || !probe.read(pixel) || pixel != atlantisLastPixel)
		return Common::Error(Common::kReadingFailed, "Atlantis movie ending shows an intermediate scene");
	present();
	if (_movieFrameVisible || !probe.read(pixel) || pixel != _panoramaView.getPixel(320, 204 - kViewportTop))
		return Common::Error(Common::kReadingFailed, "Atlantis panorama after the movie");
	debug("Journeyman 3 movie transition check: full-screen and Atlantis first and last movie frames held at the scene boundaries");
	return Common::kNoError;
}

Common::Error GogRuntime::playLogoActions() {
	initGameScreen();
	const Room *room = findRoom(_rooms, 2, 1);
	const Node *node = room ? findNode(*room, 99) : nullptr;
	if (!node)
		return Common::Error(Common::kReadingFailed, "QuickTime logo node");
	uint movies = 0;
	for (const Rule &rule : node->rules) {
		for (const Action &action : rule.actions) {
			if (action.code() != 160 && action.code() != 161)
				continue;
			const Result result = _state.execute(action, this);
			if (result == Result::kHalt)
				return Common::kNoError;
			if (result != Result::kContinue)
				return Common::Error(Common::kReadingFailed, "QuickTime logo action");
			++movies;
		}
	}
	return movies == 2 ? Common::kNoError : Common::Error(Common::kReadingFailed, "QuickTime logo actions missing");
}

Common::Error GogRuntime::verifyContextCursors() {
	initGameScreen();
	for (const auto &cursor : _cursorImages) {
		if (!cursor.getPixels())
			return Common::Error(Common::kReadingFailed, "Cursor bitmap");
	}
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	if (!loadInterfacePanels() || enter(22, 4, 34) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Walking cursor setup");
	const Node &walk = *findNode(*_room, _node);
	const Interaction &path = walk.interactions.front();
	Common::Event event;
	event.type = Common::EVENT_MOUSEMOVE;
	if (!pointAtSceneRect(&path.spatialWords[0], event.mouse) ||
	    handleInput(walk, event) != Result::kContinue || hitTest(walk) != &path)
		return Common::Error(Common::kReadingFailed, "Walking cursor hotspot");
	updateSceneCursor();
	if (_cursorShape != kCursorWalkBlocked)
		return Common::Error(Common::kReadingFailed, "Blocked walking cursor");
	_state.setFlag(45, 1);
	updateSceneCursor();
	if (_cursorShape != kCursorWalkFar)
		return Common::Error(Common::kReadingFailed, "Unblocked walking cursor");
	// Choose the free panel area to verify the selected object's pointing style.
	_mouse = Common::Point(0, 0);
	updateSceneCursor();
	if (_cursorShape != 11)
		return Common::Error(Common::kReadingFailed, "Item cursor style");
	_state.setFlag(45, 10);
	updateSceneCursor();
	if (_cursorShape != 16)
		return Common::Error(Common::kReadingFailed, "Second item cursor style");
	_state.setFlag(45, 0);
	event.mouse = Common::Point(kViewport.right - 1, kViewport.top + kViewport.height() / 2);
	if (handleInput(walk, event) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Free panorama cursor setup");
	updateSceneCursor();
	if (_cursorShape != kCursorPan)
		return Common::Error(Common::kReadingFailed, "Free panorama cursor");
	event.type = Common::EVENT_LBUTTONDOWN;
	if (handleInput(walk, event) != Result::kContinue || !_panning)
		return Common::Error(Common::kReadingFailed, "Panning cursor press");
	updateSceneCursor();
	if (_cursorShape != kCursorPan)
		return Common::Error(Common::kReadingFailed, "Panning cursor");
	event.type = Common::EVENT_LBUTTONUP;
	event.mouse = Common::Point(0, 0);
	if (handleInput(walk, event) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Panning cursor release");
	updateSceneCursor();
	if (_cursorShape != kCursorPoint || enter(3, 1, 10) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Puzzle cursor setup");
	const Node &puzzle = *findNode(*_room, _node);
	for (int16 shape = 23; shape < CursorTables::kCount; ++shape) {
		const auto target = Common::find_if(puzzle.interactions.begin(), puzzle.interactions.end(),
		    [shape](const Interaction &entry) { return !entry.spatialWords.empty() && entry.spatialWords.back() == shape; });
		event.type = Common::EVENT_MOUSEMOVE;
		if (target == puzzle.interactions.end() || !pointAtSceneRect(&target->spatialWords[0], event.mouse) ||
		    handleInput(puzzle, event) != Result::kContinue)
			return Common::Error(Common::kReadingFailed, "Puzzle rotation hotspot");
		updateSceneCursor();
		if (_cursorShape != shape)
			return Common::Error(Common::kReadingFailed, "Puzzle rotation cursor");
	}
	debug("Journeyman 3 cursor check: loaded 28 images and tested walking, item styles, panning and puzzle rotation");
	if (enter(2, 1, 101) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Time menu setup");
	const Node &hub = *findNode(*_room, _node);
	present();
	const Graphics::Surface *screen = _system.lockScreen();
	if (!screen)
		return Common::Error(Common::kReadingFailed, "Time menu screen");
	const int x = 70;
	const int y = 10;
	const bool visible = screen->getPixel(kTimePanel.left + x, kTimePanel.top + y) ==
	                     _timeBannerLabels[3].getPixel(x, y) &&
	                     _timeBannerLabels[3].getPixel(x, y) != _topPanel.getPixel(kTimePanel.left + x, kTimePanel.top + y);
	_system.unlockScreen();
	if (!visible)
		return Common::Error(Common::kReadingFailed, "Time menu banner label");
	_state.setFlag(31, -1);
	event.type = Common::EVENT_LBUTTONDOWN;
	event.mouse = Common::Point(kTimePanel.left + 12, kTimePanel.top + 10);
	if (handleInput(hub, event) != Result::kContinue || _timeDestinations.h != 121)
		return Common::Error(Common::kReadingFailed, "Time menu open");
	present();
	screen = _system.lockScreen();
	if (!screen)
		return Common::Error(Common::kReadingFailed, "Time destination screen");
	const bool menuVisible = screen->getPixel(kTimeListLeft + 100, kViewportTop + 20) ==
	                         _timeDestinations.getPixel(100, 20);
	_system.unlockScreen();
	event.type = Common::EVENT_LBUTTONUP;
	event.mouse.y = kViewportTop + 20;
	if (!menuVisible || handleInput(hub, event) != Result::kContinue || _timeDestinations.getPixels() || _node != 101)
		return Common::Error(Common::kReadingFailed, "Time menu drag over unavailable destination");
	_state.setFlag(37, 0);
	event.type = Common::EVENT_KEYDOWN;
	event.kbd = Common::KeyState(Common::KEYCODE_t);
	if (handleInput(hub, event) != Result::kContinue || !_timeDestinations.getPixels())
		return Common::Error(Common::kReadingFailed, "Open time menu with the keyboard");
	event.kbdRepeat = true;
	if (handleInput(hub, event) != Result::kContinue || !_timeDestinations.getPixels())
		return Common::Error(Common::kReadingFailed, "Time menu shortcut repeat");
	event.kbdRepeat = false;
	event.kbd = Common::KeyState(Common::KEYCODE_DOWN);
	if (handleInput(hub, event) != Result::kContinue || _timeMenuFocus != 1)
		return Common::Error(Common::kReadingFailed, "Skip completed time destination");
	present();
	screen = _system.lockScreen();
	if (!screen)
		return Common::Error(Common::kReadingFailed, "Focused time destination screen");
	const uint32 highlight = screen->format.RGBToColor(255, 207, 123);
	const bool focused = screen->getPixel(kTimeListLeft + 3, kViewportTop + kTimeDestinationHeight + 3) ==
	                     _timeDestinationFrame.getPixel(0, 0) &&
	                     screen->getPixel(kTimePanel.right - 13, kTimePanel.top + 8) == highlight;
	_system.unlockScreen();
	event.kbd = Common::KeyState(Common::KEYCODE_ESCAPE);
	if (!focused || handleInput(hub, event) != Result::kContinue || _timeDestinations.getPixels() || _state.flag(37))
		return Common::Error(Common::kReadingFailed, "Time menu focus and cancel");
	debug("Journeyman 3 time menu check: era label and destination list drawn, drag to unavailable destination handled");
	debug("Journeyman 3 upper panel check: open indicator, keyboard focus skipping completed destination, and Escape");
	if (enter(2, 1, 100) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Panorama return scene");
	const Node &returnScene = *findNode(*_room, _node);
	event.type = Common::EVENT_LBUTTONDOWN;
	event.mouse = Common::Point(448, 204);
	const Interaction *covered = hitTest(returnScene);
	const double initialYaw = _yaw;
	if (!covered || !covered->actions.empty() || handleInput(returnScene, event) != Result::kContinue || !_panning)
		return Common::Error(Common::kReadingFailed, "Panorama drag over a cursor-only hotspot");
	for (int elapsed : {16, 17, 15, 19, 33})
		advancePanoramaDrag(elapsed / 1000.0);
	const double smoothYaw = _yaw;
	_yaw = initialYaw;
	for (int frame = 0; frame < 3; ++frame)
		advancePanoramaDrag(1.0 / 30);
	if (fabs(_yaw - smoothYaw) > 0.001 || fabs(_yaw - fmod(initialYaw + 6, 360.0)) > 0.001 ||
	    tickPanorama(returnScene, 0) != Result::kContinue || fabs(_yaw - smoothYaw) > 0.001)
		return Common::Error(Common::kReadingFailed, "Panorama drag timing");
	event.type = Common::EVENT_LBUTTONUP;
	if (handleInput(returnScene, event) != Result::kContinue || _panning)
		return Common::Error(Common::kReadingFailed, "Panorama drag release");
	const double beforeKeys = _yaw;
	advancePanoramaDrag(0.016);
	if (_yaw != beforeKeys)
		return Common::Error(Common::kReadingFailed, "Panorama drag continues after release");
	event.type = Common::EVENT_KEYDOWN;
	event.kbd = Common::KeyState(Common::KEYCODE_RIGHT);
	if (handleInput(returnScene, event) != Result::kContinue || _yaw != fmod(beforeKeys + 4, 360.0))
		return Common::Error(Common::kReadingFailed, "Panorama keyboard turn");
	const double beforeTilt = _pitch;
	event.kbd = Common::KeyState(Common::KEYCODE_DOWN);
	if (handleInput(returnScene, event) != Result::kContinue || _pitch != MIN(beforeTilt + 4, 60.0))
		return Common::Error(Common::kReadingFailed, "Panorama keyboard tilt");
	debug("Journeyman 3 panorama controls: dragged over a cursor-only hotspot and turned with the arrow keys");
	debug("Journeyman 3 panorama drag timing: steady and uneven frames cover the same angle and stop on release");

	Conversation conversation{};
	ConversationOption options[10]{};
	Common::Array<const ConversationOption *> choices;
	for (int16 index = 0; index < 10; ++index) {
		ConversationLabel label{};
		label.key = index + 1;
		label.pickupItem = -1;
		label.text = Common::String::format("Choice %d. This deliberately long test label wraps inside the dialogue panel "
		                                   "and leaves enough space for the mouse and keyboard scrolling controls.", index + 1);
		conversation.labels.push_back(label);
		options[index].label = label.key;
		choices.push_back(&options[index]);
		event.kbd = Common::KeyState(Common::KEYCODE_DOWN);
		_system.getEventManager()->pushEvent(event);
	}
	event.kbd = Common::KeyState(Common::KEYCODE_RETURN);
	_system.getEventManager()->pushEvent(event);
	Result dialogueResult = Result::kContinue;
	if (chooseConversationOption(conversation, choices, dialogueResult) != &options[9] ||
	    dialogueResult != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Dialogue keyboard selection");
	screen = _system.lockScreen();
	if (!screen)
		return Common::Error(Common::kReadingFailed, "Dialogue panel screen");
	const bool dialogueVisible = screen->getPixel(80, kViewportBottom - 9) == screen->format.RGBToColor(143, 82, 76);
	_system.unlockScreen();
	if (!dialogueVisible)
		return Common::Error(Common::kReadingFailed, "Dialogue panel border");
	debug("Journeyman 3 dialogue panel check: long labels, panel rendering and keyboard scroll to the final option");
	if (enter(21, 2, 9) != Result::kContinue || collectItem(7, false) != Result::kContinue ||
	    grantIdentity(1002) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Lower panel test setup");
	const Node &shore = *findNode(*_room, _node);
	_state.setFlag(46, 0);
	_state.setFlag(45, 0);
	event.type = Common::EVENT_LBUTTONDOWN;
	event.mouse = Common::Point(kInventoryPanel.left + 12, kInventoryPanel.top + 10);
	if (handleInput(shore, event) != Result::kContinue || !inventoryItemPoint(7, event.mouse))
		return Common::Error(Common::kReadingFailed, "Lower panel inventory grid");
	event.type = Common::EVENT_MOUSEMOVE;
	if (handleInput(shore, event) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Lower panel inventory hover");
	present();
	if (_inventoryPreviewItem != 7 || !_inventoryPreview.getPixels() || _state.flag(45) || _cursorShape != kCursorPickup)
		return Common::Error(Common::kReadingFailed, "Lower panel preview without equipping");
	event.type = Common::EVENT_LBUTTONUP;
	if (handleInput(shore, event) != Result::kContinue || _inventoryGrid.getPixels() || _state.flag(45) != 7 ||
	    verifySelectItem(0) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Lower panel inventory drag and hand selection");
	event.type = Common::EVENT_LBUTTONDOWN;
	event.mouse = Common::Point(kIdentityPortrait.left + 20, kIdentityPortrait.top + 20);
	if (handleInput(shore, event) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Lower panel disguise press");
	event.type = Common::EVENT_MOUSEMOVE;
	event.mouse = Common::Point(kIdentityGridLeft + 30, kViewportBottom - 20);
	if (handleInput(shore, event) != Result::kContinue || identityChoiceAt(event.mouse) != 0)
		return Common::Error(Common::kReadingFailed, "Lower panel disguise grid");
	event.type = Common::EVENT_LBUTTONUP;
	if (handleInput(shore, event) != Result::kContinue || _identityGrid.getPixels() ||
	    _state.flag(44) != 2 || !_identityPortrait.getPixels())
		return Common::Error(Common::kReadingFailed, "Lower panel disguise selection");
	debug("Journeyman 3 lower panel check: inventory hover and drag, clearing the hand, and disguise selection");

	_state.setFlag(31, 21);
	_state.setFlag(35, 1);
	event.type = Common::EVENT_KEYDOWN;
	event.kbd = Common::KeyState(Common::KEYCODE_t);
	present();
	if (handleInput(shore, event) != Result::kContinue || !_timeDestinations.getPixels() || !_timePreviews[0].getPixels() ||
	    _timeDestinations.getPixel(42, 18) != _timePreviews[0].getPixel(40, 16))
		return Common::Error(Common::kReadingFailed, "Time menu live preview");
	const uint32 previewPixel = _timePreviews[0].getPixel(40, 16);
	event.kbd = Common::KeyState(Common::KEYCODE_ESCAPE);
	if (handleInput(shore, event) != Result::kContinue || enter(2, 1, 101) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Return to the time hub with a preview");
	event.kbd = Common::KeyState(Common::KEYCODE_t);
	if (handleInput(*findNode(*_room, _node), event) != Result::kContinue ||
	    !_timeDestinations.getPixels() || _timeDestinations.getPixel(42, 18) != previewPixel)
		return Common::Error(Common::kReadingFailed, "Time menu previous era preview");
	debug("Journeyman 3 time menu preview check: captured the current view and displayed it after returning to the hub");
	return Common::kNoError;
}

Common::Error GogRuntime::verifyDialogueCatalog(uint shard) {
	initGameScreen();
	_unpacedRoute = true;
	uint menus = 0, textOptions = 0, controls = 0;
	for (uint index = shard; index < _rooms.size(); index += 5) {
		_room = &_rooms[index];
		for (const Conversation &actor : _room->conversations) {
			for (const ConversationRule &rule : actor.rules) {
				for (const ConversationMenu &menu : rule.menus) {
					++menus;
					for (const ConversationOption &option : menu.options) {
						const auto label = Common::find_if(actor.labels.begin(), actor.labels.end(),
						    [&option](const ConversationLabel &entry) { return entry.key == option.label; });
						const auto target = Common::find_if(rule.menus.begin(), rule.menus.end(),
						    [&option](const ConversationMenu &entry) { return entry.key == option.nextMenu; });
						const auto reply = Common::find_if(actor.clips.begin(), actor.clips.end(),
						    [&option](const ConversationClip &entry) { return entry.key == option.reply; });
						const auto failure = [&]() {
							return Common::Error(Common::kReadingFailed, Common::String::format(
							    "Dialogue audit %d/%d actor %d menu %d label %d reply %d",
							    _room->group, _room->key, actor.key, menu.key, option.label, option.reply));
						};
						if (label == actor.labels.end() || (option.nextMenu > 0 && target == rule.menus.end()) ||
						    (option.reply > 0 && reply == actor.clips.end()))
							return failure();
						if (label->itemDropControl || label->pickupItem >= 0 || !label->dropIdentities.empty()) {
							if (option.reply > 0 && playConversationClip(actor, option.reply) != Result::kContinue)
								return failure();
							++controls;
							continue;
						}
						Common::Array<const ConversationOption *> options;
						options.push_back(&option);
						_verifyDialogueChoices.push_back(DialogueInput{option.label, -1});
						Result result = Result::kContinue;
						if (chooseConversationOption(actor, options, result) != &option || result != Result::kContinue)
							return failure();
						Common::Event release;
						release.type = Common::EVENT_LBUTTONUP;
						release.mouse = _mouse;
						trackInput(release);
						// A catalogue replay exercises the selection and media without changing the world.
						ConversationOption replay = option;
						replay.actions.clear();
						if (playConversationOption(actor, replay) != Result::kContinue)
							return failure();
						++textOptions;
					}
				}
			}
		}
	}
	debug("Journeyman 3 dialogue catalogue audit: shard %u, %u menus, %u text options played, %u controls checked",
	      shard, menus, textOptions, controls);
	return Common::kNoError;
}

Common::Error GogRuntime::verifyOptionalPuzzlePickups() {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	if (!loadInterfacePanels())
		return Common::Error(Common::kReadingFailed, "Optional pickup test setup");
	// These four original pickups are outside the continuous test route.
	const struct {
		int16 group, room, node, item;
	} cases[] = {{22, 1, 16, 9}, {22, 3, 12, 11}, {22, 4, 16, 12}, {23, 3, 5, 17}};
	for (const auto &test : cases) {
		const uint previous = _inventory.size();
		if (enter(test.group, test.room, test.node) != Result::kContinue ||
		    verifyWalkStep(43, test.item, test.node, false) != Result::kContinue ||
		    _state.flag(97 + test.item) != 1 || _inventory.size() != previous + 1 ||
		    _inventory.back() != test.item)
			return Common::Error(Common::kReadingFailed, Common::String::format(
			    "Optional pickup %d in %d/%d/%d", test.item, test.group, test.room, test.node));
		if (test.item == 9) {
			// This view and the adjacent close-up lock the inventory. Return to the path.
			if (!_state.flag(46) || verifyWalkStep(68, 44, 15, true) != Result::kContinue || _state.flag(46))
				return Common::Error(Common::kReadingFailed, "Optional pickup inventory unlock");
		}
		if (verifySelectItem(test.item) != Result::kContinue || verifySelectItem(0) != Result::kContinue)
			return Common::Error(Common::kReadingFailed, Common::String::format("Select optional pickup %d", test.item));
		debug("Journeyman 3 optional pickup check: item %d collected and selected", test.item);
	}
	return Common::kNoError;
}

Common::Error GogRuntime::verifyOptionalDialogues() {
	initGameScreen();
	_unpacedRoute = true;
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	if (!loadInterfacePanels() || collectItem(7, false) != Result::kContinue || collectItem(3, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Optional Atlantis dialogue setup");
	_state.setFlag(45, 3);
	if (enter(21, 2, 9) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Optional Atlantis dialogue entry");
	const int16 dock[] = {559, 560, 562};
	if (verifyConversationChoices(7, dock, ARRAYSIZE(dock)) != Result::kContinue ||
	    !_state.flag(569) || !_state.flag(570) || !_state.flag(574) || _state.flag(16))
		return Common::Error(Common::kReadingFailed, "Optional Atlantis dialogue");
	Common::Event modifier;
	modifier.type = Common::EVENT_KEYDOWN;
	modifier.kbd = Common::KeyState(Common::KEYCODE_e);
	trackInput(modifier);
	const int16 dockAlternate[] = {561, 562};
	const Result alternate = verifyConversationChoices(7, dockAlternate, ARRAYSIZE(dockAlternate));
	modifier.type = Common::EVENT_KEYUP;
	trackInput(modifier);
	if (alternate != Result::kContinue || !_state.flag(561) || !_state.flag(551))
		return Common::Error(Common::kReadingFailed, "Optional Atlantis alternate dock line");
	debug("Journeyman 3 optional dialogue check: Atlantis dock and alternate line");

	_state.setFlag(45, 11);
	if (enter(22, 1, 17) != Result::kContinue || collectItem(11, false) != Result::kContinue ||
	    collectItem(12, false) != Result::kContinue || verifyWalkStep(43, 9, 17, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Optional El Dorado dialogue setup");
	const int16 elDorado[] = {880, 884, 885, 881, 882};
	if (verifyConversationChoices(9, elDorado, ARRAYSIZE(elDorado)) != Result::kContinue ||
	    !_state.flag(874) || !_state.flag(875) || !_state.flag(870))
		return Common::Error(Common::kReadingFailed, "Optional El Dorado submenu");
	const int16 repeat[] = {882};
	if (verifyConversationChoices(9, repeat, ARRAYSIZE(repeat)) != Result::kContinue || !_state.flag(862))
		return Common::Error(Common::kReadingFailed, "Optional El Dorado repeated opening");
	_state.setFlag(45, 12);
	if (verifyConversationChoices(9, nullptr, 0) != Result::kContinue || !_state.flag(865))
		return Common::Error(Common::kReadingFailed, "Optional El Dorado response to a different item");
	if (collectItem(13, false) != Result::kContinue || collectItem(10, false) != Result::kContinue ||
	    collectItem(14, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Optional El Dorado alternate inventory setup");
	_state.setFlag(865, 0);
	_state.setFlag(45, 13);
	if (verifyConversationChoices(9, nullptr, 0) != Result::kContinue || !_state.flag(865))
		return Common::Error(Common::kReadingFailed, "Optional El Dorado response to the third related item");
	_state.setFlag(45, 10);
	const int16 elDoradoOther[] = {878, 877, 879};
	if (verifyConversationChoices(9, elDoradoOther, ARRAYSIZE(elDoradoOther)) != Result::kContinue ||
	    !_state.flag(859) || !_state.flag(866) || !_state.flag(867) || _state.flag(16))
		return Common::Error(Common::kReadingFailed, "Optional El Dorado item 10, reverse question order");
	_state.setFlag(45, 14);
	if (_state.flag(235))
		return Common::Error(Common::kReadingFailed, "Optional El Dorado clue already set");
	const int16 elDoradoClue[] = {881, 886, 883};
	if (verifyConversationChoices(9, elDoradoClue, ARRAYSIZE(elDoradoClue)) != Result::kContinue ||
	    !_state.flag(863) || !_state.flag(876) || !_state.flag(235) || _state.flag(16))
		return Common::Error(Common::kReadingFailed, "Optional El Dorado item 14 clue");
	const int16 elDoradoExit[] = {883};
	if (verifyConversationChoices(9, elDoradoExit, ARRAYSIZE(elDoradoExit)) != Result::kContinue ||
	    !_state.flag(864) || !_state.flag(235))
		return Common::Error(Common::kReadingFailed, "Optional El Dorado item 14 repeated opening");
	debug("Journeyman 3 optional dialogue check: El Dorado nested menus, repeat openings, alternate items and clue 235");

	_state.setFlag(45, 18);
	if (collectItem(17, false) != Result::kContinue || collectItem(18, false) != Result::kContinue ||
	    enter(23, 3, 4) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Optional Shangri-La dialogue setup");
	const int16 shangriLa[] = {795, 807, 818, 796, 809, 820, 801};
	if (verifyConversationChoices(17, shangriLa, ARRAYSIZE(shangriLa)) != Result::kContinue ||
	    !_state.flag(822) || !_state.flag(824) || !_state.flag(792) || _state.flag(16))
		return Common::Error(Common::kReadingFailed, "Optional Shangri-La nested dialogue");
	debug("Journeyman 3 optional dialogue check: Shangri-La two nested branches");
	return Common::kNoError;
}

Common::Error GogRuntime::verifyClosingCinematics() {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_unpacedNarrative = true;
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	_room = findRoom(_rooms, 3, 1);
	const Node *puzzle = _room ? findNode(*_room, 10) : nullptr;
	if (!puzzle || puzzle->rules.empty())
		return Common::Error(Common::kReadingFailed, "Closing overlay records");
	uint animated = 0, indexed = 0;
	for (const Action &action : puzzle->rules.front().actions) {
		if (action.code() != 8 && action.code() != 11)
			continue;
		if (loadImage(action) != Result::kContinue)
			return Common::Error(Common::kReadingFailed, "Closing overlay image");
		Overlay &overlay = _overlays.back();
		const uint32 step = overlay.frameRate ? (1000 + overlay.frameRate - 1) / overlay.frameRate : 0;
		const int flag = overlay.condition;
		if (overlay.indexed) {
			++indexed;
			_state.setFlag(flag, overlay.frames);
			if (overlayFrame(overlay, 0) != int(overlay.frames) - 1)
				return Common::Error(Common::kReadingFailed, "Closing indexed overlay frame");
			_state.setFlag(flag, 0);
		} else {
			++animated;
			for (int direction : {1, -1}) {
				_state.setFlag(flag, direction);
				if (overlayFrame(overlay, 0) != 0 ||
				    overlayFrame(overlay, step) != (direction > 0 ? 1 : int(overlay.frames) - 1))
					return Common::Error(Common::kReadingFailed, "Closing overlay direction");
				overlayFrame(overlay, step * overlay.frames);
				if (_state.flag(flag))
					return Common::Error(Common::kReadingFailed, "Closing overlay completion");
			}
		}
		if (overlayFrame(overlay, 0) != -1)
			return Common::Error(Common::kReadingFailed, "Closing inactive overlay");
	}
	if (animated != 6 || indexed != 3)
		return Common::Error(Common::kReadingFailed, "Closing overlay count");
	debug("Journeyman 3 closing overlays: six reversible and three indexed strips");
	_state.setFlag(119, 3);
	_state.setFlag(120, 4);
	_state.setFlag(121, 7);
	_state.setFlag(122, 10);
	if (!loadInterfacePanels() || enter(2, 1, 110) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Artifact puzzle entry");
	return runClosingPuzzle();
}

Common::Error GogRuntime::runClosingPuzzle() {
	if (_room->group != 3 || _room->key != 1 || _node != 9 ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 10 || _inputLocks)
		return Common::Error(Common::kReadingFailed, "Artifact puzzle entry");
	const Node *comparison = findNode(*_room, 1010);
	if (!comparison || comparison->rules.empty())
		return Common::Error(Common::kReadingFailed, "Artifact puzzle comparison script");
	const auto &actions = comparison->rules.front().actions;
	const auto compare = Common::find_if(actions.begin(), actions.end(), [](const Action &action) {
		return action.code() == 169;
	});
	if (compare == actions.end())
		return Common::Error(Common::kReadingFailed, "Artifact puzzle comparison action");
	const int initialShapes[] = {_state.flag(120), _state.flag(121), _state.flag(122)};
	const int initialComparison = _state.flag(compare->words[0]);
	uint matches = 0;
	int solution[3] = {0, 0, 0};
	for (int a = 1; a <= kArtifactShapeCount; ++a) {
		_state.setFlag(120, a);
		for (int b = 1; b <= kArtifactShapeCount; ++b) {
			_state.setFlag(121, b);
			for (int c = 1; c <= kArtifactShapeCount; ++c) {
				_state.setFlag(122, c);
				if (executeHostAction(*compare, _state) != Result::kContinue)
					return Common::Error(Common::kReadingFailed, "Artifact puzzle mask comparison");
				if (_state.flag(compare->words[0])) {
					++matches;
					solution[0] = a;
					solution[1] = b;
					solution[2] = c;
				}
			}
		}
	}
	if (matches != 6)
		return Common::Error(Common::kReadingFailed, "Artifact puzzle match count");
	for (uint slot = 0; slot < ARRAYSIZE(initialShapes); ++slot)
		_state.setFlag(120 + slot, initialShapes[slot]);
	_state.setFlag(compare->words[0], initialComparison);

	// Park the third shape while rotating the others so that the final click triggers the solution.
	if (verifyWalkStep(22, 122, 10, false, 1) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Artifact puzzle placement setup");
	for (uint slot = 0; slot < ARRAYSIZE(solution); ++slot)
		if (verifyArtifactRotations(120 + slot, slot == 2 ? 125 : 120 + slot, solution[slot]) != Result::kContinue)
			return Common::Error(Common::kReadingFailed, "Artifact puzzle rotation through hotspots");
	debug("Journeyman 3 closing masks: hotspot rotation and 6 matching combinations out of 1728");
	debug("Journeyman 3 closing rotations: aligned all three shapes through their original hotspots");
	if (verifyWalkStep(22, 125, 310, false) != Result::kContinue || _room->group != 2 || _room->key != 1 ||
	    _node != 310 || _backgroundKey != 310 || _state.flag(24) || !_pictureEnabled || _inputLocks ||
	    _transitionThumbnail.w != 163 || _transitionThumbnail.h != 73)
		return Common::Error(Common::kReadingFailed, Common::String::format("Closing sequence, node %d, opcode %u", _node, _unsupported));
	debug("Journeyman 3 closing solution: placement hotspot triggered the final scene and credits");
	debug("Journeyman 3 closing check: returned to original scene 2/1/310 after the credits");
	return Common::kNoError;
}

GogRuntime::Result GogRuntime::verifyArtifactRotations(int16 target, int16 orientation, int goal) {
	const uint actions[] = {165, 167, 168};
	const int start = _state.flag(orientation);
	if (start <= 0 || start > kArtifactShapeCount || goal <= 0 || goal > kArtifactShapeCount)
		return Result::kInvalid;
	uint previousAction[kArtifactShapeCount + 1] = {};
	int previousShape[kArtifactShapeCount + 1] = {};
	Common::Array<int> visited;
	visited.push_back(start);
	previousShape[start] = start;
	for (uint index = 0; index < visited.size() && !previousShape[goal]; ++index) {
		const int shape = visited[index];
		for (uint action : actions) {
			const int next = _artifacts.rotations[shape][action - 165];
			if (next > 0 && next <= kArtifactShapeCount && !previousShape[next]) {
				previousShape[next] = shape;
				previousAction[next] = action;
				visited.push_back(next);
			}
		}
	}
	if (!previousShape[goal])
		return Result::kInvalid;
	Common::Array<int> steps;
	for (int shape = goal; shape != start; shape = previousShape[shape])
		steps.push_back(shape);
	while (!steps.empty()) {
		const int expected = steps.back();
		steps.pop_back();
		if (verifyWalkStep(previousAction[expected], target, 10, false) != Result::kContinue ||
		    _state.flag(orientation) != expected)
			return Result::kInvalid;
	}
	return Result::kContinue;
}

Common::Error GogRuntime::verifyElDoradoArtifactReturn() {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_unpacedNarrative = true;
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	_state.setFlag(237, 1);
	_state.setFlag(244, 1);
	_state.setFlag(246, 1);
	if (!loadInterfacePanels() || enter(22, 1, 14) != Result::kContinue ||
	    verifyIdentityCapture(16, 237) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "El Dorado artifact journey setup");
	return runElDoradoArtifactJourney();
}

Common::Error GogRuntime::runElDoradoArtifactJourney() {
	const int delivered = _state.flag(119);
	if (verifyWalkStep(68, 10, 11, false) != Result::kContinue ||
	    verifyWalkStep(68, 13, 4, false) != Result::kContinue ||
	    verifyWalkStep(68, 22, 25, false) != Result::kContinue ||
	    verifyWalkStep(64, 50, 26, false) != Result::kContinue ||
	    verifyWalkStep(86, 1026, 1, false) != Result::kContinue || _room->key != 3 ||
	    verifyWalkStep(68, 1, 2, true) != Result::kContinue ||
	    verifyWalkStep(68, 4, 8, false) != Result::kContinue ||
	    verifyWalkStep(68, 12, 10, false) != Result::kContinue ||
	    verifyWalkStep(68, 48, 25, false) != Result::kContinue ||
	    verifyWalkStep(68, 40, 23, false) != Result::kContinue ||
	    verifyWalkStep(68, 36, 22, true) != Result::kContinue ||
	    verifyWalkStep(68, 37, 21, true) != Result::kContinue ||
	    verifyWalkStep(68, 38, 101, true) != Result::kContinue || _room->key != 2)
		return Common::Error(Common::kReadingFailed, Common::String::format("El Dorado return to temple, room %d, node %d, action %u",
		                                                                    _room->key, _node, _unsupported));
	if (verifyWalkStep(64, 1013, 501, false) != Result::kContinue ||
	    verifyIdentityCapture(27, 244) != Result::kContinue || _node != 201 || _state.flag(246) != 2 ||
	    verifyWalkStep(64, 91, 203, false) != Result::kContinue ||
	    verifyWalkStep(68, 4, 219, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 619 ||
	    verifyWalkStep(64, 1044, 519, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "El Dorado artifact entry");
	const Node &scene = *findNode(*_room, _node);
	const auto pickup = Common::find_if(scene.interactions.begin(), scene.interactions.end(), [](const Interaction &entry) {
		return entry.spatialWords.size() == 5 && !entry.actions.empty() && entry.actions.front().code() == 109;
	});
	Common::Event press;
	press.type = Common::EVENT_LBUTTONDOWN;
	if (pickup == scene.interactions.end() || !pointAtSceneRect(&pickup->spatialWords[0], press.mouse))
		return Common::Error(Common::kReadingFailed, "El Dorado artifact hotspot");
	Common::Event release = press;
	release.type = Common::EVENT_LBUTTONUP;
	release.mouse = Common::Point(kIdentityPortrait.left + 20, kIdentityPortrait.top + 20);
	_system.getEventManager()->pushEvent(release);
	if (handleInput(scene, press) != Result::kContinue || !verifiedArtifactDelivery(delivered) ||
	    !_state.flag(245) || _state.flag(80) || !_state.flag(38))
		return Common::Error(Common::kReadingFailed, Common::String::format("El Dorado artifact return, node %d, opcode %u", _node, _unsupported));
	const auto position = Common::find_if(_timePositions.begin(), _timePositions.end(), [](const TimePosition &entry) {
		return entry.group == 22;
	});
	if (position == _timePositions.end() || position->room != 2 || position->node != 219 ||
	    position->pitch != 0 || position->yaw != 270 || position->selectedItem != 0)
		return Common::Error(Common::kReadingFailed, "El Dorado artifact return destination");
	debug("Journeyman 3 El Dorado artifact check: delivered the artifact and stored return scene 22/2/219");
	return Common::kNoError;
}

Common::Error GogRuntime::verifyShangriLaArtifactReturn(bool fromDoors, bool withLotus) {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_unpacedNarrative = true;
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	_state.setFlag(342, 1);
	if (!loadInterfacePanels() || enter(23, 6, fromDoors ? 14 : 20) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Shangri-La artifact setup");
	if (withLotus && collectItem(16, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Shangri-La artifact setup with lotus already collected");
	if (fromDoors) {
		_state.setFlag(336, 1);
		_state.setFlag(337, 1);
		for (int16 identity : {36, 39, 38, 40})
			if (grantIdentity(identity) != Result::kContinue)
				return Common::Error(Common::kReadingFailed, "Shangri-La remaining door identities setup");
		const Common::Error doors = verifyShangriLaRemainingDoors();
		if (doors.getCode() != Common::kNoError)
			return doors;
	}
	return runShangriLaArtifactReturn();
}

Common::Error GogRuntime::verifyShangriLaRemainingDoors() {
	const int16 keys[] = {36, 39, 38, 40};
	for (uint index = 0; index < ARRAYSIZE(keys); ++index) {
		const int16 identity = keys[index];
		if (verifyWalkStep(64, 34 + index, 115 + index, false, 1) != Result::kContinue ||
		    verifyDisguiseDrop(identity) != Result::kContinue || !_state.flag(338 + index) ||
		    _state.flag(52 + identity) || hover(*findNode(*_room, _node)) != Result::kContinue || _node != int16(15 + index))
			return Common::Error(Common::kReadingFailed, Common::String::format(
			    "Shangri-La door for identity %d, node %d, action %u", identity, _node, _unsupported));
	}
	if (verifyWalkStep(64, 38, 19, false, 1) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 119 ||
	    verifyWalkStep(64, 49, 20, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format(
		    "Shangri-La last door exit, node %d, action %u", _node, _unsupported));
	debug("Journeyman 3 Shangri-La door check: used identities 36, 39, 38 and 40 and reached 23/6/20");
	return Common::kNoError;
}

Common::Error GogRuntime::runShangriLaArtifactReturn() {
	const int delivered = _state.flag(119);
	if (verifyWalkStep(64, 51, 21, false) != Result::kContinue || verifyIdentityCapture(41, 342) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Shangri-La identity 41 capture");
	struct WalkStep {
		uint opcode;
		int16 segment, room, node;
		bool release;
	};
	const WalkStep route[] = {
		{64, 52, 6, 20, false}, {64, 50, 6, 119, false}, {64, 139, 6, 18, false},
		{68, 40, 6, 13, false}, {64, 45, 6, 8, false}, {71, 23, 6, 7, true},
		{71, 23, 6, 6, true}, {71, 23, 6, 5, true}, {64, 14, 6, 4, false},
		{64, 12, 6, 2, false}, {68, 9, 6, 1, true}, {68, 3, 6, 22, false},
		{64, 106, 4, 6, false}, {68, 24, 4, 5, true}, {69, 17, 4, 14, false},
		{68, 11, 4, 11, true}, {64, 6, 1, 16, false}, {64, 1002, 1, 116, false},
		{68, 25, 1, 5, false}, {67, 3, 1, 4, false}, {64, 7, 1, 3, false},
		{69, 8, 5, 22, false}, {68, 1, 5, 5, false}
	};
	for (const WalkStep &step : route) {
		const int16 fromRoom = _room->key, fromNode = _node;
		if (verifyWalkStep(step.opcode, step.segment, step.node, step.release) != Result::kContinue || _room->key != step.room)
			return Common::Error(Common::kReadingFailed, Common::String::format(
			    "Shangri-La walk from %d/%d using segment %d, reached %d/%d, action %u",
			    fromRoom, fromNode, step.segment, _room->key, _node, _unsupported));
	}
	if ((!_state.flag(113) && verifyWalkStep(43, 16, 5, false) != Result::kContinue) || !_state.flag(113))
		return Common::Error(Common::kReadingFailed, "Shangri-La lotus pickup");
	_verifyDialogueChoices.push_back(DialogueInput{621, -1});
	_verifyDialogueChoices.push_back(DialogueInput{616, 0});
	_verifyDialogueChoices.push_back(DialogueInput{620, -1});
	_verifyDialogueChoices.push_back(DialogueInput{616, 16});
	if (verifyWalkStep(86, 1005, 5, false) != Result::kContinue || !_verifyDialogueChoices.empty() || !_state.flag(616) ||
	    !_state.flag(626) || _state.flag(45) || !_state.flag(94))
		return Common::Error(Common::kReadingFailed, Common::String::format("Shangri-La artifact dialogue, action %u", _unsupported));
	debug("Journeyman 3 dialogue inventory check: selected the lotus and empty hand in the same conversation");
	if (hover(*findNode(*_room, _node)) != Result::kContinue ||
	    !verifiedArtifactDelivery(delivered) || !_state.flag(298) || _state.flag(94))
		return Common::Error(Common::kReadingFailed, Common::String::format("Shangri-La artifact return, node %d, action %u", _node, _unsupported));
	const auto position = Common::find_if(_timePositions.begin(), _timePositions.end(), [](const TimePosition &entry) {
		return entry.group == 23;
	});
	if (position == _timePositions.end() || position->room != 5 || position->node != 5)
		return Common::Error(Common::kReadingFailed, "Shangri-La artifact return destination");
	debug("Journeyman 3 Shangri-La artifact check: recovered identity 41, completed option 621 and delivered the artifact");
	return Common::kNoError;
}

Common::Error GogRuntime::verifyShangriLaIdentity36(bool findClues) {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	if (!findClues) {
		for (int16 flag : {276, 1667, 1671})
			_state.setFlag(flag, 1);
	}
	if (!loadInterfacePanels() || (findClues ? enter(23, 5, 2) : enter(23, 4, 1)) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Shangri-La palace dialogue setup");
	return runShangriLaPalaceDisguise(findClues);
}

Common::Error GogRuntime::runShangriLaPalaceDisguise(bool findClues) {
	if (findClues) {
		if (verifyWalkStep(68, 3, 3, true) != Result::kContinue || verifyWalkStep(68, 12, 10, false) != Result::kContinue ||
		    verifyWalkStep(129, 1667, 10, false) != Result::kContinue || !_state.flag(1667) ||
		    verifyWalkStep(64, 36, 9, false) != Result::kContinue || verifyWalkStep(22, 1671, 9, false) != Result::kContinue ||
		    !_state.flag(1671) || !_state.flag(276))
			return Common::Error(Common::kReadingFailed, Common::String::format(
			    "Shangri-La clues before the palace, room %d, node %d, action %u", _room->key, _node, _unsupported));
		debug("Journeyman 3 Shangri-La palace clues: original observations unlocked flags 1667, 1671 and 276");
		if (verifyWalkStep(68, 20, 10, true) != Result::kContinue || verifyWalkStep(68, 16, 3, false) != Result::kContinue ||
		    verifyWalkStep(68, 4, 5, false) != Result::kContinue || verifyWalkStep(43, 16, 5, false) != Result::kContinue ||
		    verifyWalkStep(68, 6, 4, true) != Result::kContinue || verifyWalkStep(68, 7, 2, false) != Result::kContinue ||
		    _room->key != 1 || verifyWalkStep(69, 1, 4, false) != Result::kContinue ||
		    verifyWalkStep(64, 32, 5, false) != Result::kContinue || verifySelectItem(16) != Result::kContinue ||
		    verifyWalkStep(64, 10, 12, false) != Result::kContinue ||
		    openShangriLaVillageGate() != Result::kContinue ||
		    verifyWalkStep(64, 11, 5, false) != Result::kContinue || verifyWalkStep(69, 3, 8, false) != Result::kContinue ||
		    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 108 ||
		    verifyWalkStep(68, 18, 12, false) != Result::kContinue || _room->key != 4 ||
		    verifyWalkStep(68, 4, 17, true) != Result::kContinue || verifyWalkStep(68, 5, 11, true) != Result::kContinue ||
		    verifyWalkStep(69, 12, 5, false) != Result::kContinue || verifyWalkStep(68, 25, 1, true) != Result::kContinue)
			return Common::Error(Common::kReadingFailed, Common::String::format(
			    "Shangri-La walk from the palace clues to the item, room %d, node %d, action %u", _room->key, _node, _unsupported));
	}
	if (verifyWalkStep(43, 18, 1, false) != Result::kContinue ||
	    verifyWalkStep(64, 33, 5, false) != Result::kContinue ||
	    verifyWalkStep(69, 17, 14, false) != Result::kContinue ||
	    verifyWalkStep(68, 11, 11, true) != Result::kContinue ||
	    verifyWalkStep(68, 1, 12, false) != Result::kContinue ||
	    verifyWalkStep(64, 3, 3, false) != Result::kContinue || _room->key != 2 ||
	    verifyWalkStep(64, 15, 9, false) != Result::kContinue ||
	    verifyWalkStep(69, 22, 11, false) != Result::kContinue ||
	    verifyWalkStep(43, 19, 11, false) != Result::kContinue ||
	    verifySelectItem(18) != Result::kContinue || verifyWalkStep(64, 26, 12, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format(
		    "Shangri-La approach to the palace dialogue, room %d, node %d, action %u", _room->key, _node, _unsupported));

	const int16 dialogue[] = {710, 724, 734, 740, 752, 711};
	const int16 firstDetour[] = {710, 722, 732, 724, 734, 740, 752, 711};
	const int16 secondDetour[] = {710, 723, 733, 724, 734, 740, 752, 711};
	const Result conversation = _dialogueRoute == 1 ? verifyConversationChoices(19, firstDetour, ARRAYSIZE(firstDetour)) :
	                            _dialogueRoute == 2 ? verifyConversationChoices(19, secondDetour, ARRAYSIZE(secondDetour)) :
	                            verifyConversationChoices(19, dialogue, ARRAYSIZE(dialogue));
	if (conversation != Result::kContinue ||
	    !_state.flag(757) || !_state.flag(87))
		return Common::Error(Common::kReadingFailed, "Shangri-La palace dialogue for identity 35");
	if (_dialogueRoute) {
		const int16 reply = _dialogueRoute == 1 ? 735 : 736;
		if (!_state.flag(reply))
			return Common::Error(Common::kReadingFailed, "Shangri-La optional palace reply");
		debug("Journeyman 3 journey dialogue: route %u palace reply %d", _dialogueRoute, reply);
	}
	if (verifyWalkStep(64, 27, 11, false) != Result::kContinue ||
	    verifyWalkStep(69, 24, 10, true) != Result::kContinue ||
	    verifyWalkStep(69, 20, 4, true) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Shangri-La return from the palace dialogue");
	if (_state.flag(71) && !_state.flag(92)) {
		if (verifyWalkStep(64, 3, 5, false) != Result::kContinue || exchangeShangriLaGuardDisguise() != Result::kContinue ||
		    verifyWalkStep(69, 4, 4, true) != Result::kContinue)
			return Common::Error(Common::kReadingFailed, "Shangri-La palace detour for identity 40");
	}
	if (verifyWalkStep(69, 5, 16, false) != Result::kContinue || _room->key != 1 ||
	    verifyWalkStep(64, 1002, 116, false) != Result::kContinue ||
	    verifyWalkStep(68, 25, 5, false) != Result::kContinue ||
	    verifyWalkStep(67, 3, 4, false) != Result::kContinue ||
	    verifyWalkStep(64, 7, 3, false) != Result::kContinue ||
	    verifyWalkStep(69, 8, 22, false) != Result::kContinue || _room->key != 5 ||
	    verifyWalkStep(68, 1, 1, true) != Result::kContinue ||
	    verifyWalkStep(68, 2, 2, true) != Result::kContinue ||
	    verifyWalkStep(68, 3, 3, true) != Result::kContinue ||
	    verifyWalkStep(68, 12, 10, false) != Result::kContinue ||
	    verifyWalkStep(64, 36, 9, false) != Result::kContinue ||
	    verifyDisguiseDrop(35) != Result::kContinue || _state.flag(87) ||
	    verifyIdentityCapture(36, 271) != Result::kContinue || !_state.flag(88))
		return Common::Error(Common::kReadingFailed, Common::String::format(
		    "Shangri-La exchange of identities 35 and 36, room %d, node %d, action %u", _room->key, _node, _unsupported));
	debug("Journeyman 3 Shangri-La identity check: received identity 35 in conversation and exchanged it for 36");
	return Common::kNoError;
}

Common::Error GogRuntime::verifyShangriLaGateConversation() {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	if (!loadInterfacePanels() || enter(23, 1, 5) != Result::kContinue || collectItem(16, false) != Result::kContinue ||
	    verifySelectItem(16) != Result::kContinue || verifyWalkStep(64, 10, 12, false) != Result::kContinue ||
	    openShangriLaVillageGate() != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Shangri-La village gate dialogue");
	return Common::kNoError;
}

GogRuntime::Result GogRuntime::openShangriLaVillageGate() {
	if (!_state.flag(112) && verifyWalkStep(43, 15, 12, false) != Result::kContinue) {
		debug("Journeyman 3 village gate: item 15 pickup failed, flag 112 = %d", _state.flag(112));
		return Result::kInvalid;
	}
	const int16 choices[] = {646, 670, 669, 655};
	const int16 afterOpening[] = {646, 670, 669, 679, 655};
	const int16 withQuestion[] = {646, 670, 681, 669, 680, 655};
	const Result conversation = _dialogueRoute == 1 ? verifyConversationChoices(15, afterOpening, ARRAYSIZE(afterOpening)) :
	                            _dialogueRoute == 2 ? verifyConversationChoices(15, withQuestion, ARRAYSIZE(withQuestion)) :
	                            verifyConversationChoices(15, choices, ARRAYSIZE(choices));
	if (conversation != Result::kContinue || !_state.flag(286)) {
		debug("Journeyman 3 village gate: dialogue stopped with item %d, cues 636 = %d and 674 = %d, flag 286 = %d, remaining choices %u",
		      _state.flag(45), _state.flag(636), _state.flag(674), _state.flag(286), _verifyDialogueChoices.size());
		return Result::kInvalid;
	}
	if (_dialogueRoute) {
		const int16 reply = _dialogueRoute == 1 ? 687 : 688;
		if (!_state.flag(reply) || (_dialogueRoute == 2 && !_state.flag(689)))
			return Result::kInvalid;
		debug("Journeyman 3 journey dialogue: route %u village gate reply %d", _dialogueRoute, reply);
	}
	debug("Journeyman 3 village gate: the original conversation opened the village crossing");
	return Result::kContinue;
}

Common::Error GogRuntime::verifyShangriLaIdentity38() {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	_state.setFlag(290, 1);
	if (!loadInterfacePanels() || enter(23, 8, 33) != Result::kContinue ||
	    grantIdentity(17) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Shangri-La tunnel identity setup");
	return runShangriLaTunnelDisguise(17, 11);
}

Common::Error GogRuntime::runShangriLaTunnelDisguise(int16 variant, int16 restored) {
	if (verifyDisguiseDrop(variant) != Result::kContinue || !_state.flag(292) ||
	    _state.flag(52 + variant) || !_state.flag(52 + restored) ||
	    verifyWalkStep(65, 1013, 8, false) != Result::kContinue || _room->key != 3 ||
	    verifyWalkStep(71, 15, 7, true) != Result::kContinue ||
	    verifyWalkStep(71, 15, 6, true) != Result::kContinue ||
	    verifyWalkStep(71, 15, 5, true) != Result::kContinue ||
	    verifyWalkStep(71, 15, 16, true) != Result::kContinue ||
	    verifyWalkStep(71, 15, 15, true) != Result::kContinue ||
	    verifyWalkStep(66, 290, 17, false) != Result::kContinue ||
	    verifyIdentityCapture(37, 288) != Result::kContinue || !_state.flag(291))
		return Common::Error(Common::kReadingFailed, Common::String::format(
		    "Shangri-La tunnel exchange and identity 37, room %d, node %d, action %u", _room->key, _node, _unsupported));
	if (verifyWalkStep(64, 1003, 15, false) != Result::kContinue ||
	    verifyWalkStep(71, 15, 14, true) != Result::kContinue ||
	    verifyWalkStep(71, 15, 13, true) != Result::kContinue ||
	    verifyWalkStep(71, 15, 12, true) != Result::kContinue ||
	    verifyWalkStep(71, 15, 11, true) != Result::kContinue ||
	    verifyDisguiseDrop(37) != Result::kContinue || _state.flag(89) ||
	    verifyIdentityCapture(38, 273) != Result::kContinue || !_state.flag(90))
		return Common::Error(Common::kReadingFailed, Common::String::format(
		    "Shangri-La exchange of identities 37 and 38, node %d, action %u", _node, _unsupported));
	debug("Journeyman 3 Shangri-La identity check: the tunnel exchange unlocked identity 37 and its exchange for 38");
	return Common::kNoError;
}

Common::Error GogRuntime::verifyShangriLaIdentity40() {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(31, 21);
	_state.setFlag(32, 22);
	_state.setFlag(33, 23);
	_state.setFlag(35, 1);
	_state.setFlag(44, -1);
	_state.setFlag(199, 1);
	const auto position = Common::find_if(_timePositions.begin(), _timePositions.end(), [](const TimePosition &entry) {
		return entry.group == 23;
	});
	if (position == _timePositions.end())
		return Common::Error(Common::kReadingFailed, "Shangri-La time destination setup for identity 40");
	*position = TimePosition{23, 2, 5, 0, 0, 0};
	if (!loadInterfacePanels() || enter(21, 2, 11) != Result::kContinue || verifyIdentityCapture(19, 199) != Result::kContinue ||
	    verifyTimePanelSelection(2) != Result::kContinue || _room->group != 23 || _room->key != 2 || _node != 5 ||
	    exchangeShangriLaGuardDisguise() != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format(
		    "Shangri-La exchange of identities 19 and 40, scene %d/%d/%d, action %u",
		    _room->group, _room->key, _node, _unsupported));
	debug("Journeyman 3 Shangri-La identity check: captured identity 19 in Atlantis and exchanged it for 40");
	return Common::kNoError;
}

GogRuntime::Result GogRuntime::exchangeShangriLaGuardDisguise() {
	if (verifyDisguiseDrop(19) != Result::kContinue || _state.flag(71) ||
	    verifyIdentityCapture(40, 274) != Result::kContinue || !_state.flag(92))
		return Result::kInvalid;
	return Result::kContinue;
}

Common::Error GogRuntime::verifyShangriLaWheels(bool approach, bool visitBalcony) {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	_state.setFlag(331, 1);
	if (visitBalcony)
		_state.setFlag(295, 1);
	if (approach) {
		for (const int16 flag : {308, 309, 310, 313, 314, 315})
			_state.setFlag(flag, 1);
	}
	if (!loadInterfacePanels() || enter(23, approach ? 5 : 6, approach ? 2 : 23) != Result::kContinue ||
	    grantIdentity(13) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Shangri-La wheel setup");
	if (approach) {
		const Common::Error arrival = verifyShangriLaWheelApproach(visitBalcony);
		if (arrival.getCode() != Common::kNoError)
			return arrival;
	} else {
		// The stuck wheel accepts four distinct JumpSuit targets in the GOG script.
		for (int16 captured : {14, 15, 43}) {
			_state.setFlag(331, 1);
			_state.setFlag(334, 1);
			if (enter(23, 6, 23) != Result::kContinue || grantIdentity(captured) != Result::kContinue ||
			    verifyDisguiseDrop(captured) != Result::kContinue || _state.flag(331) || _state.flag(334) ||
			    _state.flag(332) || _node != 23)
				return Common::Error(Common::kReadingFailed, Common::String::format(
				    "Shangri-La alternative wheel unlock, target %d, opcode %u", captured, _unsupported));
		}
		debug("Journeyman 3 Shangri-La wheels check: all three alternative unlock interactions cleared the jam");
		_state.setFlag(331, 1);
		if (enter(23, 6, 23) != Result::kContinue)
			return Common::Error(Common::kReadingFailed, "Shangri-La wheel setup after alternative unlocks");
	}
	return runShangriLaWheels(visitBalcony);
}

Common::Error GogRuntime::runShangriLaWheels(bool visitBalcony) {
	if (verifyDisguiseDrop(13) != Result::kContinue || _state.flag(331))
		return Common::Error(Common::kReadingFailed, "Shangri-La unlocking the fourth wheel");
	const Node &scene = *findNode(*_room, _node);
	const int16 wheels[] = {309, 179, 62, 424, 85, 306};
	for (int16 wheel : wheels) {
		const auto hotspot = Common::find_if(scene.interactions.begin(), scene.interactions.end(), [wheel](const Interaction &input) {
			return !input.actions.empty() && input.actions.front().code() == 108 && input.actions.front().words[0] == wheel;
		});
		if (hotspot == scene.interactions.end() || hotspot->spatialWords.size() != 5)
			return Common::Error(Common::kReadingFailed, "Shangri-La wheel hotspot");
		// Each wheel overlaps a smaller hotspot that plays its description.
		const auto &bounds = hotspot->spatialWords;
		const int16 rect[] = {bounds[0], bounds[1], bounds[2], int16(bounds[1] + 12)};
		Common::Event press;
		press.type = Common::EVENT_LBUTTONDOWN;
		if (!pointAtSceneRect(rect, press.mouse))
			return Common::Error(Common::kReadingFailed, "Shangri-La wheel projection");
		_mouse = press.mouse;
		const Interaction *hit = hitTest(scene);
		if (!hit || hit->actions.empty() || hit->actions.front().code() != 108 || hit->actions.front().words[0] != wheel ||
		    handleInput(scene, press) != Result::kContinue || _node != 23)
			return Common::Error(Common::kReadingFailed, Common::String::format("Shangri-La wheel at x %d", wheel));
		press.type = Common::EVENT_LBUTTONUP;
		trackInput(press);
	}
	if (!_state.flag(332) || hover(*findNode(*_room, _node)) != Result::kContinue || !_state.flag(269) ||
	    verifyIdentityCapture(33, 3) != Result::kContinue || !_state.flag(268))
		return Common::Error(Common::kReadingFailed, "Shangri-La wheel reward");
	debug("Journeyman 3 Shangri-La wheels check: six turns unlocked identity 33");
	return visitBalcony ? verifyShangriLaFirstDoors() : Common::kNoError;
}

Common::Error GogRuntime::verifyShangriLaTunnelEntry() {
	if (verifyWalkStep(68, 3, 3, true) != Result::kContinue ||
	    verifyWalkStep(68, 12, 10, false) != Result::kContinue ||
	    verifyWalkStep(68, 21, 11, true) != Result::kContinue ||
	    verifyWalkStep(68, 22, 12, true) != Result::kContinue ||
	    verifyWalkStep(68, 24, 15, false) != Result::kContinue ||
	    verifyWalkStep(64, 26, 16, false) != Result::kContinue ||
	    verifyWalkStep(68, 27, 18, false) != Result::kContinue ||
	    verifyWalkStep(64, 48, 19, false) != Result::kContinue ||
	    verifyWalkStep(64, 49, 4, false) != Result::kContinue || _room->key != 3 ||
	    verifyWalkStep(66, 288, 5, false) != Result::kContinue ||
	    verifyWalkStep(71, 3, 6, true) != Result::kContinue ||
	    verifyWalkStep(71, 3, 7, true) != Result::kContinue ||
	    verifyWalkStep(61, 8, 33, false) != Result::kContinue || _room->key != 8)
		return Common::Error(Common::kReadingFailed, Common::String::format("Shangri-La tunnel entry, room %d, node %d, action %u",
		                                                                    _room->key, _node, _unsupported));
	if (verifyWalkStep(62, 3310, 3310, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 10 ||
	    verifyWalkStep(68, 42, 7, false) != Result::kContinue ||
	    verifyWalkStep(62, 11, 121, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format("Shangri-La first tunnel, node %d, action %u", _node, _unsupported));
	if (hover(*findNode(*_room, _node)) != Result::kContinue || _node != 115 ||
	    verifyWalkStep(62, 1616, 1616, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 615 ||
	    verifyWalkStep(62, 6101, 6101, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 101 ||
	    verifyWalkStep(62, 102, 1815, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 815)
		return Common::Error(Common::kReadingFailed, Common::String::format("Shangri-La tunnel junction, node %d, action %u",
		                                                                    _node, _unsupported));
	return Common::kNoError;
}

Common::Error GogRuntime::verifyShangriLaWheelApproach(bool visitBalcony) {
	const Common::Error entry = verifyShangriLaTunnelEntry();
	if (entry.getCode() != Common::kNoError)
		return entry;
	return runShangriLaTunnelToWheels(visitBalcony);
}

Common::Error GogRuntime::runShangriLaTunnelToWheels(bool visitBalcony) {
	if (visitBalcony) {
		const Common::Error balcony = verifyShangriLaBalcony();
		if (balcony.getCode() != Common::kNoError)
			return balcony;
	}
	if (_state.flag(314)) {
		if (verifyWalkStep(62, 8716, 8716, false) != Result::kContinue ||
		    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 715)
			return Common::Error(Common::kReadingFailed, "Shangri-La tunnel from the balcony to room 715");
	} else if (verifyWalkStep(62, 8105, 8105, false) != Result::kContinue ||
	           hover(*findNode(*_room, _node)) != Result::kContinue || _node != 105 ||
	           verifyWalkStep(62, 104, 1615, false) != Result::kContinue ||
	           hover(*findNode(*_room, _node)) != Result::kContinue || _node != 615 ||
	           verifyWalkStep(62, 6719, 6719, false) != Result::kContinue ||
	           hover(*findNode(*_room, _node)) != Result::kContinue || _node != 715) {
		return Common::Error(Common::kReadingFailed, "Shangri-La tunnel detour through room 615 after opening the gate");
	}
	if (verifyWalkStep(62, 7315, 7315, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 315 ||
	    (!_state.flag(310) && verifyWalkStep(90, 46, 315, false) != Result::kContinue) ||
	    verifyWalkStep(62, 3216, 3216, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 215 ||
	    verifyWalkStep(62, 232, 232, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 32 ||
	    verifyWalkStep(65, 1009, 8, false) != Result::kContinue || _room->key != 2)
		return Common::Error(Common::kReadingFailed, Common::String::format("Shangri-La tunnel exit, room %d, node %d, action %u",
		                                                                    _room->key, _node, _unsupported));
	if (verifyWalkStep(69, 12, 6, false) != Result::kContinue ||
	    verifyWalkStep(69, 14, 3, true) != Result::kContinue ||
	    verifyWalkStep(68, 6, 12, true) != Result::kContinue || _room->key != 4 ||
	    verifyWalkStep(68, 4, 17, true) != Result::kContinue ||
	    verifyWalkStep(68, 5, 11, true) != Result::kContinue ||
	    verifyWalkStep(69, 12, 5, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format("Shangri-La approach from the tunnel exit, room %d, node %d, action %u",
		                                                                    _room->key, _node, _unsupported));
	if (visitBalcony && (verifyWalkStep(68, 25, 1, true) != Result::kContinue ||
	    verifyWalkStep(64, 27, 3, false) != Result::kContinue ||
	    verifyDisguiseDrop(32) != Result::kContinue || !_state.flag(270) ||
	    verifyIdentityCapture(34, 3) != Result::kContinue || _state.flag(84) ||
	    verifyWalkStep(64, 28, 1, false) != Result::kContinue ||
	    verifyWalkStep(64, 33, 5, false) != Result::kContinue))
		return Common::Error(Common::kReadingFailed, Common::String::format("Shangri-La identity 34 exchange, node %d, action %u", _node, _unsupported));
	if (verifyWalkStep(64, 34, 6, false) != Result::kContinue ||
	    verifyWalkStep(64, 41, 10, false) != Result::kContinue ||
	    verifyWalkStep(64, 42, 22, false) != Result::kContinue || _room->key != 6 ||
	    verifyWalkStep(64, 1, 23, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format("Shangri-La wheel approach, room %d, node %d, action %u",
		                                                                    _room->key, _node, _unsupported));
	debug("Journeyman 3 Shangri-La tunnel check: reached the wheels from the time travel arrival");
	return Common::kNoError;
}

Common::Error GogRuntime::verifyShangriLaBalcony() {
	if ((_state.flag(315) && verifyWalkStep(90, 45, 815, false) != Result::kContinue) || _state.flag(315) ||
	    verifyWalkStep(62, 8191, 8191, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 1 ||
	    verifyWalkStep(62, 2, 5515, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 515 ||
	    (_state.flag(312) && verifyWalkStep(90, 45, 515, false) != Result::kContinue) ||
	    verifyWalkStep(62, 5031, 5031, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 31 ||
	    verifyWalkStep(67, 1003, 30, false) != Result::kContinue ||
	    verifyIdentityCapture(32, 295) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format("Shangri-La balcony identity, node %d, action %u", _node, _unsupported));
	if (verifyWalkStep(64, 1006, 31, false) != Result::kContinue ||
	    verifyWalkStep(62, 3105, 3105, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 515 ||
	    verifyWalkStep(62, 5155, 5155, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 5 ||
	    verifyWalkStep(62, 4, 1819, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 815 ||
	    verifyWalkStep(90, 46, 815, false) != Result::kContinue || !_state.flag(315))
		return Common::Error(Common::kReadingFailed, Common::String::format("Shangri-La balcony return, node %d, action %u", _node, _unsupported));
	return Common::kNoError;
}

Common::Error GogRuntime::verifyShangriLaFirstDoors() {
	if (!_state.flag(85) || !_state.flag(86) ||
	    verifyWalkStep(64, 2, 1, false) != Result::kContinue ||
	    verifyWalkStep(64, 8, 2, false) != Result::kContinue ||
	    verifyWalkStep(64, 11, 4, false) != Result::kContinue ||
	    verifyWalkStep(64, 13, 5, false) != Result::kContinue ||
	    verifyWalkStep(71, 15, 6, true) != Result::kContinue ||
	    verifyWalkStep(71, 15, 7, true) != Result::kContinue ||
	    verifyWalkStep(71, 15, 8, true) != Result::kContinue ||
	    verifyWalkStep(64, 46, 113, false) != Result::kContinue ||
	    verifyDisguiseDrop(33) != Result::kContinue || !_state.flag(336) || _state.flag(85) ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 13 ||
	    verifyWalkStep(64, 33, 114, false, 1) != Result::kContinue ||
	    verifyDisguiseDrop(34) != Result::kContinue || !_state.flag(337) || _state.flag(86) ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 14)
		return Common::Error(Common::kReadingFailed, Common::String::format("Shangri-La first two doors, node %d, action %u", _node, _unsupported));
	debug("Journeyman 3 Shangri-La door check: captured identities 33 and 34 and opened the first two doors");
	return Common::kNoError;
}

Common::Error GogRuntime::verifyShangriLaTunnelGate(bool fromArrival) {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	if (fromArrival) {
		for (const int16 flag : {308, 309, 310, 313, 314, 315})
			_state.setFlag(flag, 1);
	} else {
		_state.setFlag(312, 1);
		_state.setFlag(315, 1);
	}
	if (!loadInterfacePanels() || enter(23, fromArrival ? 5 : 8, fromArrival ? 2 : 815) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Shangri-La tunnel gate setup");
	if (fromArrival) {
		const Common::Error entry = verifyShangriLaTunnelEntry();
		if (entry.getCode() != Common::kNoError)
			return entry;
		const Common::Error solved = verifyShangriLaTunnelSolution();
		if (solved.getCode() != Common::kNoError)
			return solved;
		return verifyShangriLaGateReward();
	}
	const uint entered = _entered;
	if (verifyWalkStep(90, 45, 815, false) != Result::kContinue || _entered != entered + 1 ||
	    _state.flag(315) || _state.flag(301) != 2 || !_state.flag(302) || !_state.flag(272))
		return Common::Error(Common::kReadingFailed, "Shangri-La tunnel rotation and reload");
	if (verifyWalkStep(62, 8105, 8105, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 105 ||
	    verifyWalkStep(62, 104, 1615, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 615 ||
	    verifyWalkStep(62, 6719, 6719, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 715 ||
	    verifyWalkStep(62, 7315, 7315, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 315 ||
	    verifyWalkStep(62, 3419, 3419, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 415 ||
	    verifyWalkStep(62, 441, 441, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format("Shangri-La tunnel gate approach, node %d, action %u",
		                                                                    _node, _unsupported));
	return verifyShangriLaGateReward();
}

Common::Error GogRuntime::verifyShangriLaTunnelSolution() {
	struct Step {
		uint opcode;
		int16 operand;
		int16 node;
	};
	// An opcode of zero advances the scene's automatic walking script.
	const Step route[] = {
		{62, 8105, 8105}, {0, 0, 105}, {62, 104, 1615}, {0, 0, 615},
		{90, 45, 615}, {62, 6101, 6101}, {0, 0, 101}, {62, 102, 1815}, {0, 0, 815},
		{62, 8716, 8716}, {0, 0, 715}, {90, 45, 715}, {62, 7619, 7619}, {0, 0, 615},
		{62, 6101, 6101}, {0, 0, 101}, {62, 102, 1815}, {0, 0, 815}, {90, 45, 815},
		{62, 8191, 8191}, {0, 0, 1}, {62, 2, 5515}, {0, 0, 515}, {90, 46, 515},
		{62, 5155, 5155}, {0, 0, 5}, {62, 4, 1819}, {0, 0, 815},
		{62, 8105, 8105}, {0, 0, 105}, {62, 104, 1615}, {0, 0, 615},
		{62, 6719, 6719}, {0, 0, 715}, {62, 7315, 7315}, {0, 0, 315}, {90, 45, 315},
		{62, 3419, 3419}, {0, 0, 415}, {62, 441, 441}
	};
	for (const Step &step : route) {
		const int16 from = _node;
		const Result result = step.opcode ? verifyWalkStep(step.opcode, step.operand, step.node, false) : hover(*findNode(*_room, _node));
		if (result != Result::kContinue || _room->key != 8 || _node != step.node)
			return Common::Error(Common::kReadingFailed, Common::String::format("Shangri-La tunnel route from %d to %d, reached %d, action %u",
			                                                                    from, step.node, _node, _unsupported));
	}
	if (_state.flag(301) != 2 || !_state.flag(302) || !_state.flag(272))
		return Common::Error(Common::kReadingFailed, "Shangri-La tunnel solution from initial orientations");
	debug("Journeyman 3 Shangri-La tunnel solution: opened the gate from the initial orientations");
	return Common::kNoError;
}

Common::Error GogRuntime::verifyShangriLaGateReward() {
	if (hover(*findNode(*_room, _node)) != Result::kContinue || _room->key != 7 || _node != 2 ||
	    verifyWalkStep(66, 302, 3, false) != Result::kContinue ||
	    verifyWalkStep(86, 1003, 4, false) != Result::kContinue ||
	    verifyIdentityCapture(39, 3) != Result::kContinue || _state.flag(272))
		return Common::Error(Common::kReadingFailed, Common::String::format("Shangri-La gate reward, room %d, node %d, action %u",
		                                                                    _room->key, _node, _unsupported));
	debug("Journeyman 3 Shangri-La gate check: tunnel rotation unlocked identity 39");
	return Common::kNoError;
}

Common::Error GogRuntime::verifyShangriLaGateToWheels() {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	_state.setFlag(301, 2);
	for (int16 flag : {295, 302, 303, 308, 309, 312, 331})
		_state.setFlag(flag, 1);
	if (!loadInterfacePanels() || enter(23, 7, 4) != Result::kContinue ||
	    grantIdentity(13) != Result::kContinue || grantIdentity(39) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Shangri-La gate to the wheels setup");
	return runShangriLaGateToWheels();
}

Common::Error GogRuntime::runShangriLaGateToWheels() {
	if (verifyWalkStep(64, 6, 3, false) != Result::kContinue || verifyWalkStep(68, 7, 414, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _room->key != 8 || _node != 415 ||
	    verifyWalkStep(62, 4319, 4319, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 315 ||
	    verifyWalkStep(62, 3715, 3715, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 715 ||
	    verifyWalkStep(62, 7619, 7619, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 615 ||
	    verifyWalkStep(62, 6101, 6101, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 101 ||
	    verifyWalkStep(62, 102, 1815, false) != Result::kContinue ||
	    hover(*findNode(*_room, _node)) != Result::kContinue || _node != 815)
		return Common::Error(Common::kReadingFailed, Common::String::format(
		    "Shangri-La return from the gate reward, room %d, node %d, action %u", _room->key, _node, _unsupported));
	const Common::Error approach = runShangriLaTunnelToWheels(true);
	if (approach.getCode() != Common::kNoError)
		return approach;
	return runShangriLaWheels(true);
}

Common::Error GogRuntime::verifyAtlantisArtifactReturn() {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_unpacedNarrative = true;
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	if (!loadInterfacePanels() || enter(21, 5, 1) != Result::kContinue || grantIdentity(2) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Atlantis artifact setup");
	return runAtlantisArtifactReturn();
}

Common::Error GogRuntime::verifyAtlantisArthurClue(bool openRocks) {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	_state.setFlag(47, 1);
	_state.setFlag(195, 3);
	_state.setFlag(202, 1);
	if (openRocks) {
		_state.setFlag(200, 1);
		_state.setFlag(214, 1);
		_state.setFlag(226, 1);
	}
	if (!loadInterfacePanels() || enter(21, 2, 12) != Result::kContinue ||
	    verifyWalkStep(43, 8, 12, false) != Result::kContinue || verifySelectItem(8) != Result::kContinue ||
	    verifyWalkStep(86, 1012, 13, false) != Result::kContinue || verifyWalkStep(66, 203, 8, false) != Result::kContinue ||
	    verifyWalkStep(64, 6, 9, false) != Result::kContinue || verifyWalkStep(43, 7, 9, false) != Result::kContinue ||
	    tickPanorama(*findNode(*_room, _node), 1) != Result::kContinue || _state.flag(196))
		return Common::Error(Common::kReadingFailed, "Atlantis Arthur clue setup");
	if (openRocks) {
		const int16 ferryIdentityChoices[] = {556, 558};
		if (verifyConversationChoices(7, ferryIdentityChoices, ARRAYSIZE(ferryIdentityChoices)) != Result::kContinue || !_state.flag(56))
			return Common::Error(Common::kReadingFailed, "Atlantis dock identity for the ferry");
	}
	return runAtlantisArthurClue(openRocks);
}

Common::Error GogRuntime::runAtlantisArthurClue(bool openRocks) {
	const int16 dockChoices[] = {557, 558};
	if (verifyConversationChoices(7, dockChoices, ARRAYSIZE(dockChoices)) != Result::kContinue ||
	    !_state.flag(567) || _state.flag(196))
		return Common::Error(Common::kReadingFailed, "Atlantis original dock dialogue before the clue");
	if (tickPanorama(*findNode(*_room, _node), 2) != Result::kContinue ||
	    !_state.flag(196) || !_state.flag(1234) ||
	    waitForCondition(27) != Result::kContinue ||
	    tickPanorama(*findNode(*_room, _node), 3) != Result::kContinue ||
	    _system.getMixer()->isSoundHandleActive(_speechSound))
		return Common::Error(Common::kReadingFailed, "Atlantis contextual Arthur clue after the dock dialogue");
	debug("Journeyman 3 Arthur clue check: the dock conversation triggered cue 1234 and unlocked flag 196");
	return openRocks ? verifyAtlantisRockGate() : Common::kNoError;
}

Common::Error GogRuntime::verifyAtlantisRockGate() {
	if (verifyWalkStep(69, 32, 7, false) != Result::kContinue ||
	    verifyWalkStep(69, 5, 8, true) != Result::kContinue ||
	    verifyWalkStep(64, 1007, 13, false) != Result::kContinue ||
	    verifyWalkStep(64, 28, 12, false) != Result::kContinue ||
	    verifySelectItem(7) != Result::kContinue ||
	    verifyWalkStep(86, 2012, 11, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Atlantis walk from the dock conversation to the guard");
	const int16 guardChoices[] = {580, 587, 605, 582};
	if (verifyConversationChoices(8, guardChoices, ARRAYSIZE(guardChoices)) != Result::kContinue || !_state.flag(197) ||
	    walkAtlantisGuardToFerry() != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis guard and ferry pier, node %d, action %u", _node, _unsupported));
	const int16 ferryChoices[] = {452, 457};
	if (verifyConversationChoices(3, ferryChoices, ARRAYSIZE(ferryChoices)) != Result::kContinue ||
	    _room->key != 7 || _node != 1 ||
	    walkAtlantisIslandToPrisoner() != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis ferry to the rock gate, room %d, node %d, action %u",
		                                                                    _room->key, _node, _unsupported));
	const int16 password[] = {511};
	const int16 open[] = {525, 526};
	const int16 askAndOpen[] = {523, 525, 526};
	if ((!_state.flag(103) && verifyWalkStep(43, 6, 9, false) != Result::kContinue) ||
	    verifyConversationChoices(6, password, ARRAYSIZE(password)) != Result::kContinue || !_state.flag(511) ||
	    !_state.flag(214) || (_dialogueRoute == 2 ? verifyConversationChoices(6, askAndOpen, ARRAYSIZE(askAndOpen)) :
	                         verifyConversationChoices(6, open, ARRAYSIZE(open))) != Result::kContinue ||
	    _state.flag(214) || !_state.flag(226) || _node != 9)
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis rock gate password, node %d, action %u", _node, _unsupported));
	if (_dialogueRoute == 2) {
		if (!_state.flag(527))
			return Common::Error(Common::kReadingFailed, "Atlantis optional prisoner reply");
		debug("Journeyman 3 journey dialogue: route 2 prisoner reply 527");
	}
	debug("Journeyman 3 Atlantis rock gate check: Arthur and the dock guard unlocked the prisoner's passage");
	return Common::kNoError;
}

GogRuntime::Result GogRuntime::walkAtlantisGuardToFerry() {
	if (verifyWalkStep(64, 7, 12, false) != Result::kContinue ||
	    verifyWalkStep(86, 1012, 13, false) != Result::kContinue ||
	    verifyWalkStep(66, 203, 8, false) != Result::kContinue ||
	    verifyWalkStep(64, 33, 7, false) != Result::kContinue ||
	    verifyWalkStep(64, 45, 6, false) != Result::kContinue ||
	    verifyWalkStep(64, 34, 5, false) != Result::kContinue ||
	    verifyWalkStep(64, 39, 3, false) != Result::kContinue ||
	    verifyWalkStep(69, 36, 2, true) != Result::kContinue ||
	    verifyWalkStep(69, 40, 10, true) != Result::kContinue ||
	    verifyWalkStep(64, 41, 15, false) != Result::kContinue ||
	    verifyWalkStep(64, 14, 16, false) != Result::kContinue ||
	    verifyWalkStep(64, 17, 18, false) != Result::kContinue ||
	    (!_state.flag(100) && verifyWalkStep(43, 3, 18, false) != Result::kContinue) ||
	    verifyWalkStep(64, 18, 19, false) != Result::kContinue)
		return Result::kInvalid;
	return verifyWalkStep(64, 19, 20, false);
}

GogRuntime::Result GogRuntime::walkAtlantisHarborToGuard() {
	if (verifyWalkStep(64, 21, 18, false) != Result::kContinue ||
	    verifyWalkStep(69, 22, 14, false) != Result::kContinue ||
	    verifyWalkStep(66, 203, 13, false) != Result::kContinue ||
	    verifyWalkStep(64, 28, 12, false) != Result::kContinue ||
	    (!_state.flag(105) && verifyWalkStep(43, 8, 12, false) != Result::kContinue))
		return Result::kInvalid;
	return verifyWalkStep(86, 2012, 11, false);
}

GogRuntime::Result GogRuntime::walkAtlantisIslandToPrisoner() {
	if (verifyWalkStep(64, 1, 2, false) != Result::kContinue ||
	    verifyWalkStep(69, 2, 4, false) != Result::kContinue ||
	    verifyWalkStep(64, 4, 5, false) != Result::kContinue)
		return Result::kInvalid;
	if (!_state.flag(214))
		return verifyWalkStep(69, 7, 9, false);
	if (verifyWalkStep(69, 5, 6, true) != Result::kContinue)
		return Result::kInvalid;
	return verifyWalkStep(64, 6, 9, false);
}

GogRuntime::Result GogRuntime::walkAtlantisPrisonerToFerry() {
	if (verifyWalkStep(69, 30, 5, false) != Result::kContinue ||
	    verifyWalkStep(64, 32, 4, false) != Result::kContinue ||
	    verifyWalkStep(69, 33, 2, false) != Result::kContinue)
		return Result::kInvalid;
	return verifyWalkStep(64, 35, 1, false);
}

Common::Error GogRuntime::verifyAtlantisIslandAndWaterways(bool fromCity) {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_unpacedNarrative = true;
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	for (int16 flag : {47, 200, 202, 214, 221, 226})
		_state.setFlag(flag, 1);
	if (fromCity) {
		for (int16 flag : {1402, 1403, 1404, 1405})
			_state.setFlag(flag, 1);
	}
	if (!loadInterfacePanels() || (fromCity ? enter(21, 1, 18) : enter(21, 7, 1)) != Result::kContinue ||
	    collectItem(2, false) != Result::kContinue || collectItem(7, false) != Result::kContinue ||
	    collectItem(8, false) != Result::kContinue || grantIdentity(2) != Result::kContinue ||
	    grantIdentity(4) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Atlantis setup before returning to the island");
	if (fromCity) {
		if (collectItem(3, false) != Result::kContinue)
			return Common::Error(Common::kReadingFailed, "Atlantis city ferry setup");
		const Common::Error ferry = runAtlantisCityFerry();
		if (ferry.getCode() != Common::kNoError)
			return ferry;
	}
	return runAtlantisIslandAndWaterways();
}

Common::Error GogRuntime::runAtlantisCityFerry() {
	const int16 island[] = {452, 458};
	if (_room->group != 21 || _room->key != 1 || _node != 18 ||
	    verifyWalkStep(69, 47, 4, false) != Result::kContinue || verifyWalkStep(64, 18, 3, false) != Result::kContinue ||
	    verifyWalkStep(69, 7, 1, false) != Result::kContinue || verifySelectItem(7) != Result::kContinue ||
	    verifyConversationChoices(3, island, ARRAYSIZE(island)) != Result::kContinue || _room->key != 7 || _node != 1)
		return Common::Error(Common::kReadingFailed, Common::String::format(
		    "Atlantis city ferry to the island, room %d, node %d, action %u", _room->key, _node, _unsupported));
	debug("Journeyman 3 Atlantis city ferry: returned to the island from 21/1/18");
	return Common::kNoError;
}

Common::Error GogRuntime::runAtlantisIslandAndWaterways() {
	if ((!_state.flag(100) && verifyWalkStep(43, 3, 1, false) != Result::kContinue) ||
	    verifySelectItem(7) != Result::kContinue || walkAtlantisIslandToPrisoner() != Result::kContinue ||
	    (!_state.flag(103) && verifyWalkStep(43, 6, 9, false) != Result::kContinue))
		return Common::Error(Common::kReadingFailed, "Atlantis first approach to the prisoner");
	const int16 prisoner[] = {508};
	const int16 harbor[] = {450, 458};
	if (verifyConversationChoices(6, prisoner, ARRAYSIZE(prisoner)) != Result::kContinue || _state.flag(195) != 2 ||
	    walkAtlantisPrisonerToFerry() != Result::kContinue ||
	    verifyConversationChoices(3, harbor, ARRAYSIZE(harbor)) != Result::kContinue ||
	    _room->key != 2 || _node != 19 || walkAtlantisHarborToGuard() != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format(
		    "Atlantis first visit from the prisoner to the guard, room %d, node %d, action %u", _room->key, _node, _unsupported));
	const int16 guard[] = {580, 585};
	if (verifyConversationChoices(8, guard, ARRAYSIZE(guard)) != Result::kContinue || _state.flag(195) != 3 ||
	    verifyWalkStep(64, 7, 12, false) != Result::kContinue ||
	    verifySelectItem(8) != Result::kContinue ||
	    verifyWalkStep(86, 1012, 13, false) != Result::kContinue ||
	    verifyWalkStep(66, 203, 8, false) != Result::kContinue ||
	    verifyWalkStep(64, 6, 9, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format(
		    "Atlantis first guard dialogue and approach to the dock, node %d, action %u", _node, _unsupported));
	debug("Journeyman 3 Atlantis preliminaries: visited the prisoner and the guard before asking about the weather");
	const Common::Error rocks = runAtlantisArthurClue(true);
	if (rocks.getCode() != Common::kNoError)
		return rocks;
	if (walkAtlantisPrisonerToFerry() != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Atlantis return to the ferry after opening the rock gate");
	const int16 guide[] = {451, 458};
	if (_state.flag(199) && !_state.flag(71)) {
		const Common::Error guardIdentity = runAtlantisReleasedGuard();
		if (guardIdentity.getCode() != Common::kNoError)
			return guardIdentity;
	} else if (verifyConversationChoices(3, guide, ARRAYSIZE(guide)) != Result::kContinue || _room->key != 4 || _node != 1) {
		return Common::Error(Common::kReadingFailed, Common::String::format(
		    "Atlantis travel from the open rock gate to the guide, room %d, node %d, action %u", _room->key, _node, _unsupported));
	}
	return runAtlantisWaterways();
}

Common::Error GogRuntime::verifyAtlantisReleasedGuard() {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	for (int16 flag : {47, 197, 199, 202, 221, 226, 1402, 1403, 1404, 1405})
		_state.setFlag(flag, 1);
	if (!loadInterfacePanels() || enter(21, 7, 9) != Result::kContinue ||
	    collectItem(3, false) != Result::kContinue || collectItem(7, false) != Result::kContinue ||
	    grantIdentity(4) != Result::kContinue || verifySelectItem(7) != Result::kContinue ||
	    walkAtlantisPrisonerToFerry() != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Atlantis released guard setup");
	return runAtlantisReleasedGuard();
}

Common::Error GogRuntime::runAtlantisReleasedGuard() {
	const int16 harbor[] = {450, 458};
	if (verifyConversationChoices(3, harbor, ARRAYSIZE(harbor)) != Result::kContinue ||
	    _room->key != 2 || _node != 19 || walkAtlantisHarborToGuard() != Result::kContinue ||
	    verifyIdentityCapture(19, 199) != Result::kContinue || !_state.flag(71) ||
	    walkAtlantisGuardToFerry() != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format(
		    "Atlantis released guard approach and return, room %d, node %d, action %u", _room->key, _node, _unsupported));
	const int16 guide[] = {451, 458};
	if (verifyConversationChoices(3, guide, ARRAYSIZE(guide)) != Result::kContinue || _room->key != 4 || _node != 1)
		return Common::Error(Common::kReadingFailed, "Atlantis guide ferry with the released guard's identity");
	debug("Journeyman 3 Atlantis released guard: captured identity 19 and returned to the guide");
	return Common::kNoError;
}

Common::Error GogRuntime::verifyAtlantisWaterways() {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_unpacedNarrative = true;
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	_state.setFlag(221, 1);
	_state.setFlag(226, 1);
	if (!loadInterfacePanels() || enter(21, 4, 1) != Result::kContinue ||
	    collectItem(2, false) != Result::kContinue || collectItem(7, false) != Result::kContinue ||
	    collectItem(8, false) != Result::kContinue || grantIdentity(2) != Result::kContinue ||
	    verifySelectItem(7) != Result::kContinue || enter(21, 4, 101) != Result::kContinue ||
	    verifyWalkStep(43, 3, 1, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Atlantis waterways setup");
	return runAtlantisWaterways();
}

Common::Error GogRuntime::runAtlantisWaterways() {
	if (verifyWalkStep(64, 1, 2, false) != Result::kContinue ||
	    (!_state.flag(101) && verifyWalkStep(43, 4, 2, false) != Result::kContinue) ||
	    verifyWalkStep(64, 2, 1, false) != Result::kContinue ||
	    verifySelectItem(2) != Result::kContinue || verifyWalkStep(64, 1, 2, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Atlantis guide preparation for the waterways");
	const int16 guideChoices[] = {468};
	if (verifyConversationChoices(4, guideChoices, ARRAYSIZE(guideChoices)) != Result::kContinue || !_state.flag(161) ||
	    verifyWalkStep(64, 2, 1, false) != Result::kContinue || verifySelectItem(7) != Result::kContinue ||
	    verifyConversationChoices(3, nullptr, 0) != Result::kContinue ||
	    _room->key != 6 || _node != 2 || _state.flag(161))
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis ferry to the waterways, room %d, node %d, action %u",
		                                                                    _room->key, _node, _unsupported));
	if (verifyWalkStep(68, 2, 3, true) != Result::kContinue ||
	    verifyWalkStep(68, 3, 4, true) != Result::kContinue ||
	    verifyWalkStep(64, 5, 5, false) != Result::kContinue ||
	    verifyWalkStep(64, 6, 6, false) != Result::kContinue ||
	    verifyDisguiseDrop(2) != Result::kContinue || _state.flag(226) || !_state.flag(1784) || !_state.flag(54) ||
	    verifyWalkStep(64, 13, 5, false) != Result::kContinue ||
	    verifyWalkStep(64, 14, 4, false) != Result::kContinue ||
	    verifyWalkStep(68, 18, 2, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis draining the waterways, node %d, action %u",
		                                                                    _node, _unsupported));
	debug("Journeyman 3 Atlantis waterways check: the ferry reached the canal controls and identity 2 drained the water");
	const int16 islandChoices[] = {452, 458};
	if (verifyConversationChoices(3, islandChoices, ARRAYSIZE(islandChoices)) != Result::kContinue ||
	    _room->key != 7 || _node != 1 ||
	    walkAtlantisIslandToPrisoner() != Result::kContinue || _state.flag(226))
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis ferry back to the island, room %d, node %d, action %u",
		                                                                    _room->key, _node, _unsupported));
	return runAtlantisIslandArtifact();
}

Common::Error GogRuntime::verifyAtlantisIslandArtifact() {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_unpacedNarrative = true;
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	_state.setFlag(221, 1);
	if (!loadInterfacePanels() || enter(21, 7, 9) != Result::kContinue || collectItem(8, false) != Result::kContinue ||
	    grantIdentity(2) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Atlantis island artifact setup");
	return runAtlantisIslandArtifact();
}

Common::Error GogRuntime::runAtlantisIslandArtifact() {
	const Node &scene = *findNode(*_room, _node);
	const auto rope = Common::find_if(scene.interactions.begin(), scene.interactions.end(), [](const Interaction &input) {
		return input.actions.size() > 1 && input.actions[1].code() == 41;
	});
	const auto fixture = Common::find_if(scene.interactions.begin(), scene.interactions.end(), [](const Interaction &input) {
		return input.spatialWords.size() == 5 && input.spatialWords.back() == -298;
	});
	Common::Event press;
	press.type = Common::EVENT_LBUTTONDOWN;
	if (rope == scene.interactions.end() || fixture == scene.interactions.end() || hover(scene) != Result::kContinue ||
	    !pointAtSceneRect(rope->spatialWords.data(), press.mouse))
		return Common::Error(Common::kReadingFailed, "Atlantis rope hotspot");
	Common::Event release = press;
	release.type = Common::EVENT_LBUTTONUP;
	_system.getEventManager()->pushEvent(release);
	if (handleInput(scene, press) != Result::kContinue || _state.flag(219) || hover(scene) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Atlantis rope release away from its fixture");
	const auto &bounds = fixture->spatialWords;
	_verifyPanoramaLineTarget = Common::Point((bounds[0] + bounds[2]) / 2, (bounds[1] + bounds[3]) / 2);
	const Result attached = handleInput(scene, press);
	_verifyPanoramaLineTarget = Common::Point(-1, -1);
	if (attached != Result::kContinue || _state.flag(219) != 2 || _panoramaLine)
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis rope attachment, flag 219 is %d, action %u",
		                                                                    _state.flag(219), _unsupported));
	debug("Journeyman 3 Atlantis rope check: attached the rope by dragging across the panorama");
	if (verifyWalkStep(64, 11, 10, false) != Result::kContinue ||
	    verifyWalkStep(64, 1006, 110, false) != Result::kContinue || !_state.flag(215) ||
	    verifyWalkStep(68, 20, 109, true) != Result::kContinue ||
	    verifyWalkStep(64, 1007, 8, false) != Result::kContinue || _room->key != 5 ||
	    verifyWalkStep(64, 1012, 7, false) != Result::kContinue ||
	    verifyWalkStep(64, 13, 4, false) != Result::kContinue ||
	    verifyWalkStep(68, 23, 6, false) != Result::kContinue ||
	    verifyWalkStep(43, 5, 6, false) != Result::kContinue || verifySelectItem(8) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis island to temple, room %d, node %d, action %u",
		                                                                    _room->key, _node, _unsupported));
	const int16 choices[] = {496, 497, 498};
	if (verifyConversationChoices(5, choices, ARRAYSIZE(choices)) != Result::kContinue || _state.flag(221) || !_state.flag(73) ||
	    verifyWalkStep(64, 1001, 206, false) != Result::kContinue ||
	    verifyDisguiseDrop(21) != Result::kContinue || !_state.flag(224) ||
	    verifyWalkStep(18, 223, 406, false) != Result::kContinue || !_state.flag(223) ||
	    verifyWalkStep(19, 224, 106, false) != Result::kContinue ||
	    verifyWalkStep(68, 6, 2, false) != Result::kContinue ||
	    verifyWalkStep(64, 10, 1, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis temple passage, room %d, node %d, action %u",
		                                                                    _room->key, _node, _unsupported));
	debug("Journeyman 3 Atlantis temple check: the original gate opened the artifact route from the island");
	return runAtlantisArtifactReturn();
}

Common::Error GogRuntime::runAtlantisArtifactReturn() {
	const int delivered = _state.flag(119);
	if (verifyWalkStep(64, 11, 108, false) != Result::kContinue || _room->key != 6 ||
	    (_state.flag(64) && exchangeAtlantisCanalDisguise() != Result::kContinue) ||
	    verifyWalkStep(64, 22, 105, false) != Result::kContinue || verifyWalkStep(64, 23, 106, false) != Result::kContinue ||
	    verifyDisguiseDrop(2) != Result::kContinue || _node != 206 || !_state.flag(226))
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis artifact entry, node %d, action %u", _node, _unsupported));
	const Node &scene = *findNode(*_room, _node);
	const auto pickup = Common::find_if(scene.interactions.begin(), scene.interactions.end(), [](const Interaction &entry) {
		return entry.spatialWords.size() == 5 && !entry.actions.empty() && entry.actions.front().code() == 109;
	});
	Common::Event press;
	press.type = Common::EVENT_LBUTTONDOWN;
	if (pickup == scene.interactions.end() || !pointAtSceneRect(pickup->spatialWords.data(), press.mouse))
		return Common::Error(Common::kReadingFailed, "Atlantis artifact hotspot");
	Common::Event release = press;
	release.type = Common::EVENT_LBUTTONUP;
	release.mouse = Common::Point(kIdentityPortrait.left + 20, kIdentityPortrait.top + 20);
	_system.getEventManager()->pushEvent(release);
	if (handleInput(scene, press) != Result::kContinue ||
	    !verifiedArtifactDelivery(delivered) || !_state.flag(229) || _state.flag(74) || !_state.flag(38))
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis artifact return, node %d, action %u", _node, _unsupported));
	const auto position = Common::find_if(_timePositions.begin(), _timePositions.end(), [](const TimePosition &entry) {
		return entry.group == 21;
	});
	if (position == _timePositions.end() || position->room != 6 || position->node != 106 ||
	    position->pitch != 0 || position->yaw != 128)
		return Common::Error(Common::kReadingFailed, "Atlantis artifact return destination");
	debug("Journeyman 3 Atlantis artifact check: delivered the artifact and stored return scene 21/6/106");
	return Common::kNoError;
}

Common::Error GogRuntime::verifyAtlantisCanalDisguise(bool continueToShangriLa) {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	_state.setFlag(226, 1);
	if (continueToShangriLa) {
		_state.setFlag(31, 21);
		_state.setFlag(33, 23);
		_state.setFlag(35, 1);
		_state.setFlag(290, 1);
		for (TimePosition &position : _timePositions)
			if (position.group == 23)
				position = TimePosition{23, 3, 17, 0, 0, 0};
	}
	if (!loadInterfacePanels() || enter(21, 6, 106) != Result::kContinue ||
	    grantIdentity(12) != Result::kContinue || grantIdentity(13) != Result::kContinue ||
	    verifyWalkStep(64, 24, 105, false) != Result::kContinue || verifyWalkStep(64, 25, 108, false) != Result::kContinue ||
	    exchangeAtlantisCanalDisguise() != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Atlantis return to the canal disguise exchange");
	if (!continueToShangriLa)
		return Common::kNoError;
	if (grantIdentity(31) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Shangri-La canal disguise setup for the saved arrival");
	return runShangriLaFromCanalDisguise();
}

Common::Error GogRuntime::runShangriLaFromCanalDisguise() {
	if (verifyTimePanelSelection(2) != Result::kContinue ||
	    _room->group != 23 || _room->key != 3 || _node != 17 ||
	    verifyWalkStep(64, 1003, 15, false) != Result::kContinue || verifyWalkStep(71, 3, 16, true) != Result::kContinue ||
	    verifyWalkStep(71, 3, 5, true) != Result::kContinue || verifyWalkStep(71, 3, 6, true) != Result::kContinue ||
	    verifyWalkStep(71, 3, 7, true) != Result::kContinue || verifyWalkStep(61, 8, 33, false) != Result::kContinue || _room->key != 8)
		return Common::Error(Common::kReadingFailed, Common::String::format(
		    "Shangri-La canal disguise approach, room %d, node %d, action %u", _room->key, _node, _unsupported));
	debug("Journeyman 3 Shangri-La canal disguise: reached the tunnel using the return saved at 23/3/17");
	return runShangriLaTunnelDisguise(18, 12);
}

Common::Error GogRuntime::runShangriLaFromTunnelToPalace() {
	for (int16 waypoint : {10, 9, 8, 7, 6, 5}) {
		if (verifyWalkStep(71, 15, waypoint, true) != Result::kContinue)
			return Common::Error(Common::kReadingFailed, Common::String::format(
			    "Shangri-La circular walk from the tunnel disguise, expected node %d, reached %d", waypoint, _node));
	}
	if (verifyWalkStep(64, 27, 4, false) != Result::kContinue ||
	    verifyWalkStep(64, 28, 19, false) != Result::kContinue || _room->key != 5 ||
	    verifyWalkStep(67, 47, 18, false) != Result::kContinue || verifyWalkStep(68, 29, 16, false) != Result::kContinue ||
	    verifyWalkStep(64, 31, 15, false) != Result::kContinue || verifyWalkStep(68, 32, 9, false) != Result::kContinue ||
	    verifyWalkStep(68, 20, 10, true) != Result::kContinue || verifyWalkStep(68, 16, 3, false) != Result::kContinue ||
	    verifyWalkStep(68, 8, 2, true) != Result::kContinue || _room->key != 5)
		return Common::Error(Common::kReadingFailed, Common::String::format(
		    "Shangri-La approach from the tunnel disguise to the palace, room %d, node %d, action %u", _room->key, _node, _unsupported));
	return runShangriLaPalaceDisguise(true);
}

Common::Error GogRuntime::verifyShangriLaFinalJourney() {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_unpacedNarrative = true;
	_unpacedRoute = true;
	_state.setFlag(1, 1);
	_state.setFlag(31, 21);
	_state.setFlag(32, 22);
	_state.setFlag(33, 23);
	_state.setFlag(35, 1);
	_state.setFlag(44, -1);
	_state.setFlag(119, 2);
	_state.setFlag(120, 4);
	_state.setFlag(121, 7);
	_state.setFlag(122, 10);
	for (int16 flag : {229, 245, 290, 295, 303, 308, 309, 310, 313, 314, 315, 331, 342})
		_state.setFlag(flag, 1);
	for (TimePosition &position : _timePositions)
		if (position.group == 23)
			position = TimePosition{23, 3, 17, 0, 0, 0};
	if (!loadInterfacePanels() || enter(2, 1, 101) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Shangri-La journey setup after the second delivery");
	for (int16 identity : {13, 18, 19, 31})
		if (grantIdentity(identity) != Result::kContinue)
			return Common::Error(Common::kReadingFailed, "Shangri-La journey starting identities");
	return runShangriLaFinalJourney();
}

Common::Error GogRuntime::runShangriLaFinalJourney() {
	const Common::Error tunnel = runShangriLaFromCanalDisguise();
	if (tunnel.getCode() != Common::kNoError)
		return tunnel;
	const Common::Error palace = runShangriLaFromTunnelToPalace();
	if (palace.getCode() != Common::kNoError)
		return palace;
	if (!_state.flag(88) || !_state.flag(90) || !_state.flag(92))
		return Common::Error(Common::kReadingFailed, "Shangri-La active identities after visiting the palace");
	if (verifyWalkStep(68, 20, 10, true) != Result::kContinue || verifyWalkStep(68, 16, 3, false) != Result::kContinue ||
	    verifyWalkStep(68, 8, 2, true) != Result::kContinue || _room->key != 5)
		return Common::Error(Common::kReadingFailed, "Shangri-La return from the palace to the tunnel entrance path");
	const Common::Error entry = verifyShangriLaTunnelEntry();
	if (entry.getCode() != Common::kNoError)
		return entry;
	const Common::Error solution = verifyShangriLaTunnelSolution();
	if (solution.getCode() != Common::kNoError)
		return solution;
	const Common::Error reward = verifyShangriLaGateReward();
	if (reward.getCode() != Common::kNoError)
		return reward;
	const Common::Error wheels = runShangriLaGateToWheels();
	if (wheels.getCode() != Common::kNoError)
		return wheels;
	const Common::Error doors = verifyShangriLaRemainingDoors();
	if (doors.getCode() != Common::kNoError)
		return doors;
	const Common::Error delivery = runShangriLaArtifactReturn();
	if (delivery.getCode() != Common::kNoError)
		return delivery;
	if (!verifiedArtifactDelivery(2) || !_state.flag(229) || !_state.flag(245) || !_state.flag(298))
		return Common::Error(Common::kReadingFailed, "Shangri-La delivery did not open the final puzzle");
	debug("Journeyman 3 Shangri-La final journey: reached the final puzzle using the identities earned during the route");
	return runClosingPuzzle();
}

GogRuntime::Result GogRuntime::exchangeAtlantisCanalDisguise() {
	if (verifyDisguiseDrop(12) != Result::kContinue || _state.flag(64) ||
	    !_state.flag(65) || !_state.flag(70) || _state.flag(44) != 18)
		return Result::kInvalid;
	debug("Journeyman 3 Atlantis canal disguise: exchanged identity 12 for 18 and kept identity 13");
	return Result::kContinue;
}

bool GogRuntime::verifiedArtifactDelivery(int previousCount) const {
	if (_state.flag(119) != previousCount + 1 || _room->key != 1)
		return false;
	return previousCount == 2 ? _room->group == 3 && _node == 9 : _room->group == 2 && _node == 101;
}

Common::Error GogRuntime::verifyThreeArtifactsAndCredits(int permutation) {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_unpacedNarrative = true;
	_unpacedRoute = permutation != 0;
	_state.setFlag(1, 1);
	_state.setFlag(31, 21);
	_state.setFlag(32, 22);
	_state.setFlag(33, 23);
	_state.setFlag(35, 1);
	_state.setFlag(44, -1);
	_state.setFlag(120, 4);
	_state.setFlag(121, 7);
	_state.setFlag(122, 10);
	for (int16 flag : {221, 237, 244, 246, 336, 337, 342})
		_state.setFlag(flag, 1);
	const TimePosition stops[] = {{21, 7, 9, 0, 85, 0}, {22, 1, 14, 0, 0, 0}, {23, 6, 14, 0, 0, 0}};
	const int orders[][3] = {{1, 0, 2}, {0, 1, 2}, {0, 2, 1}, {1, 0, 2}, {1, 2, 0}, {2, 0, 1}, {2, 1, 0}};
	for (TimePosition &position : _timePositions)
		if (position.group >= 21 && position.group <= 23)
			position = stops[position.group - 21];
	const TimePosition &first = stops[orders[permutation][0]];
	if (!loadInterfacePanels() || enter(first.group, first.room, first.node) != Result::kContinue ||
	    collectItem(8, false) != Result::kContinue || grantIdentity(2) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Three artifact journey setup");
	for (int16 identity : {36, 39, 38, 40})
		if (grantIdentity(identity) != Result::kContinue)
			return Common::Error(Common::kReadingFailed, "Three artifact journey door identities");

	for (int delivery = 0; delivery < 3; ++delivery) {
		const int slot = orders[permutation][delivery];
		const TimePosition &stop = stops[slot];
		if ((delivery && verifyTimePanelSelection(slot) != Result::kContinue) ||
		    _room->group != stop.group || _room->key != stop.room || _node != stop.node)
			return Common::Error(Common::kReadingFailed, "Three artifact journey destination");
		Common::Error result;
		if (slot == 0) {
			result = runAtlantisIslandArtifact();
		} else if (slot == 1) {
			if (verifyIdentityCapture(16, 237) != Result::kContinue)
				return Common::Error(Common::kReadingFailed, "Three artifact journey temple identity");
			result = runElDoradoArtifactJourney();
		} else {
			result = verifyShangriLaRemainingDoors();
			if (result.getCode() == Common::kNoError)
				result = runShangriLaArtifactReturn();
		}
		if (result.getCode() != Common::kNoError)
			return result;
		debug("Journeyman 3 delivery order check: %d delivered at position %d", stop.group, delivery + 1);
	}
	if (!_state.flag(229) || !_state.flag(245) || !_state.flag(298))
		return Common::Error(Common::kReadingFailed, "Three artifact journey delivery flags");
	debug("Journeyman 3 three artifact check: all three recorded deliveries led to the puzzle without restarting");
	return runClosingPuzzle();
}

Common::Error GogRuntime::verifyWalkStops() {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	if (!loadInterfacePanels() || enter(22, 4, 35) != Result::kContinue ||
	    verifyWalkStep(68, 54, 33, false) != Result::kContinue || !_state.flag(46))
		return Common::Error(Common::kReadingFailed, "Forced walk stop, scene 22/4/33");

	_state.setFlag(45, 1);
	if (enter(22, 4, 35) != Result::kContinue || verifyWalkStep(68, 54, 32, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Walk stop blocked by selected item, scene 22/4/32");

	debug("Journeyman 3 walk stop check: held mouse, stop at 22/4/33 with no item, continue to 22/4/32 with item 1");
	return Common::kNoError;
}

Common::Error GogRuntime::verifyAtlantisFerry() {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	_state.setFlag(202, 1);
	_state.setFlag(203, 1);
	if (!loadInterfacePanels() || enter(21, 2, 9) != Result::kContinue || collectItem(0, false) != Result::kContinue ||
	    verifyWalkStep(43, 7, 9, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Atlantis ferry setup");
	return runAtlantisFerry();
}

Common::Error GogRuntime::runAtlantisFerry() {
	if (verifyWalkStep(69, 32, 7, false) != Result::kContinue ||
	    verifyWalkStep(69, 5, 8, true) != Result::kContinue || verifyIdentityCapture(2, 203) != Result::kContinue ||
	    verifyWalkStep(64, 1007, 13, false) != Result::kContinue || verifyWalkStep(64, 28, 12, false) != Result::kContinue ||
	    verifyWalkStep(43, 8, 12, false) != Result::kContinue || verifySelectItem(8) != Result::kContinue ||
	    verifyWalkStep(86, 1012, 13, false) != Result::kContinue || verifyWalkStep(66, 203, 8, false) != Result::kContinue ||
	    verifyWalkStep(64, 6, 9, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis dock items, node %d, action %u", _node, _unsupported));
	const int16 dockChoices[] = {556, 558};
	if (verifyConversationChoices(7, dockChoices, ARRAYSIZE(dockChoices)) != Result::kContinue || !_state.flag(56) ||
	    verifyWalkStep(69, 32, 7, false) != Result::kContinue || verifySelectItem(7) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis dock identity 4, action %u", _unsupported));

	if (verifyWalkStep(64, 45, 6, false) != Result::kContinue ||
	    verifyWalkStep(64, 34, 5, false) != Result::kContinue ||
	    verifyWalkStep(64, 39, 3, false) != Result::kContinue ||
	    verifyWalkStep(69, 36, 2, true) != Result::kContinue ||
	    verifyWalkStep(69, 40, 10, true) != Result::kContinue || _panoramaPitch != 20 ||
	    verifyWalkStep(64, 41, 15, false) != Result::kContinue || _panoramaPitch != 0 ||
	    verifyWalkStep(64, 14, 16, false) != Result::kContinue ||
	    verifyWalkStep(64, 17, 18, false) != Result::kContinue ||
	    verifyWalkStep(43, 3, 18, false) != Result::kContinue ||
	    verifyWalkStep(64, 18, 19, false) != Result::kContinue ||
	    verifyWalkStep(64, 19, 20, false) != Result::kContinue || _panoramaPitch != -5)
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis ferry path, node %d", _node));

	const int16 ferryChoices[] = {452, 457};
	if (verifyConversationChoices(3, ferryChoices, ARRAYSIZE(ferryChoices)) != Result::kContinue ||
	    _room->group != 21 || _room->key != 7 || _node != 1 || !_state.flag(452) || !_state.flag(457) ||
	    !_state.flag(54) || _state.flag(14))
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis ferry dialogue, room %d, node %d", _room->key, _node));
	debug("Journeyman 3 Atlantis ferry check: obtained and dropped identity 4, reached 21/7/1");
	return Common::kNoError;
}

Common::Error GogRuntime::verifyAtlantisReturnTrip() {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(31, 21);
	_state.setFlag(32, 22);
	_state.setFlag(35, 1);
	_state.setFlag(44, -1);
	_state.setFlag(1402, 1);
	_state.setFlag(164, 1);
	_state.setFlag(171, 1);
	_state.setFlag(185, 1);
	if (!loadInterfacePanels() || enter(21, 7, 1) != Result::kContinue ||
	    collectItem(0, false) != Result::kContinue || collectItem(3, false) != Result::kContinue ||
	    collectItem(7, false) != Result::kContinue || verifySelectItem(7) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Atlantis return trip setup");
	return runAtlantisReturnTrip();
}

Common::Error GogRuntime::runAtlantisReturnTrip() {
	const int16 toGuide[] = {451, 458};
	if (verifyConversationChoices(3, toGuide, ARRAYSIZE(toGuide)) != Result::kContinue || _room->key != 4 ||
	    _node != 1 || !_state.flag(1403) || verifyWalkStep(64, 1, 2, false) != Result::kContinue ||
	    verifyWalkStep(43, 4, 2, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis ferry to guide, room %d, node %d, action %u",
		                                                                    _room->key, _node, _unsupported));
	const int16 guideChoices[] = {467};
	if (verifyConversationChoices(4, guideChoices, ARRAYSIZE(guideChoices)) != Result::kContinue || !_state.flag(166) ||
	    verifyWalkStep(64, 2, 1, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Atlantis guide and return to ferry");

	const int16 toIsland[] = {452, 458};
	if (verifyConversationChoices(3, toIsland, ARRAYSIZE(toIsland)) != Result::kContinue || _room->key != 7 ||
	    _node != 1 || !_state.flag(1404))
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis ferry to island, room %d, node %d, action %u",
		                                                                    _room->key, _node, _unsupported));
	const int16 farewell[] = {455};
	if (verifyConversationChoices(3, farewell, ARRAYSIZE(farewell)) != Result::kContinue || !_state.flag(183))
		return Common::Error(Common::kReadingFailed, "Atlantis ferry opening the city route");
	const int16 toCity[] = {453, 458};
	if (verifyConversationChoices(3, toCity, ARRAYSIZE(toCity)) != Result::kContinue || _room->key != 1 ||
	    _node != 1 || !_state.flag(1405) || _state.flag(14))
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis ferry to city, room %d, node %d, action %u",
		                                                                    _room->key, _node, _unsupported));
	if (verifyWalkStep(69, 1, 3, false) != Result::kContinue || verifyWalkStep(69, 3, 7, false) != Result::kContinue ||
	    verifyWalkStep(66, 185, 8, false) != Result::kContinue || verifyWalkStep(43, 1, 8, false) != Result::kContinue ||
	    verifyWalkStep(89, 1002, 8, false) != Result::kContinue || !_state.flag(167) ||
	    verifyIdentityCapture(5, 167) != Result::kContinue || _state.flag(166))
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis city identity 5, node %d, action %u", _node, _unsupported));
	debug("Journeyman 3 Atlantis return trip: guide and ferry unlocked the city and identity 5");
	const Common::Error journey = runAtlantisIdentityJourney();
	return journey.getCode() == Common::kNoError ? runAtlantisIdentityExchange() : journey;
}

Common::Error GogRuntime::verifyAtlantisIdentity() {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	_state.setFlag(164, 1);
	_state.setFlag(166, 1);
	_state.setFlag(171, 1);
	_state.setFlag(185, 1);
	if (!loadInterfacePanels() || enter(21, 1, 8) != Result::kContinue ||
	    verifyWalkStep(43, 1, 8, false) != Result::kContinue ||
	    verifyWalkStep(89, 1002, 8, false) != Result::kContinue || !_state.flag(167) ||
	    verifyIdentityCapture(5, 167) != Result::kContinue || _state.flag(166))
		return Common::Error(Common::kReadingFailed, "Atlantis identity 5 capture");
	return runAtlantisIdentityJourney();
}

Common::Error GogRuntime::runAtlantisIdentityJourney() {
	if (verifyWalkStep(64, 21, 7, false) != Result::kContinue ||
	    verifyWalkStep(69, 15, 3, false) != Result::kContinue ||
	    verifyWalkStep(69, 3, 4, true) != Result::kContinue ||
	    verifyWalkStep(69, 9, 18, false) != Result::kContinue ||
	    verifyWalkStep(64, 49, 19, false) != Result::kContinue ||
	    verifyWalkStep(64, 51, 20, false) != Result::kContinue ||
	    verifyWalkStep(64, 1022, 120, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis identity path, node %d", _node));
	if (verifyDisguiseDrop(5) != Result::kContinue || _state.flag(57) || !_state.flag(58) ||
	    !_state.flag(1788) || _state.flag(44) != 6 || _node != 120)
		return Common::Error(Common::kReadingFailed, "Atlantis identity 6 replacement");
	debug("Journeyman 3 Atlantis identity check: captured identity 5, replaced by identity 6 in 21/1/120");
	if (verifyWalkStep(64, 1023, 20, false) != Result::kContinue ||
	    verifyWalkStep(43, 2, 20, false) != Result::kContinue || !_state.flag(99) ||
	    verifyWalkStep(64, 52, 19, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Atlantis identity exit and item 2");

	if (verifySelectItem(1) != Result::kContinue ||
	    verifyWalkStep(64, 51, 20, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Atlantis item 1 selection");

	const int16 firstChoices[] = {389, 390};
	if (verifyConversationChoices(2, firstChoices, ARRAYSIZE(firstChoices)) != Result::kContinue ||
	    !_state.flag(188) || !_state.flag(398) || !_state.flag(399) || !_state.flag(189) || _state.flag(190) ||
	    _state.flag(14) || _state.flag(44) != 6 || _node != 20)
		return Common::Error(Common::kReadingFailed, "Atlantis item-dependent dialogue at node 20");
	debug("Journeyman 3 Atlantis item check: item 2 collected, item 1 shown, options 389 and 390 completed in 21/1/20");

	if (verifyWalkStep(64, 52, 19, false) != Result::kContinue || verifySelectItem(2) != Result::kContinue ||
	    verifyWalkStep(64, 50, 18, false) != Result::kContinue ||
	    verifyWalkStep(69, 47, 4, false) != Result::kContinue ||
	    verifyWalkStep(69, 4, 5, true) != Result::kContinue ||
	    verifyWalkStep(69, 5, 6, true) != Result::kContinue ||
	    verifyWalkStep(64, 11, 9, false) != Result::kContinue || !_state.flag(185) || !_state.flag(46))
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis item 2 path, node %d", _node));
	const int16 secondChoices[] = {359, 369};
	const int16 secondWithQuestion[] = {359, 368, 369};
	const Result secondConversation = _dialogueRoute == 1 ?
	    verifyConversationChoices(1, secondWithQuestion, ARRAYSIZE(secondWithQuestion)) :
	    verifyConversationChoices(1, secondChoices, ARRAYSIZE(secondChoices));
	if (secondConversation != Result::kContinue ||
	    !_state.flag(364) || !_state.flag(373) || _state.flag(185) || _state.flag(187) || _state.flag(46) ||
	    _state.flag(14) || _state.flag(44) != 6 || _node != 9)
		return Common::Error(Common::kReadingFailed, "Atlantis item 2 nested dialogue at node 9");
	if (_dialogueRoute == 1) {
		if (!_state.flag(372))
			return Common::Error(Common::kReadingFailed, "Atlantis optional item 2 reply");
		debug("Journeyman 3 journey dialogue: route 1 Atlantis item reply 372");
	}
	debug("Journeyman 3 Atlantis nested dialogue check: item 2, options 359 and 369, unlocked scene 21/1/9");
	if (verifyWalkStep(69, 13, 10, true) != Result::kContinue ||
	    verifyWalkStep(66, 164, 11, false) != Result::kContinue ||
	    verifyWalkStep(18, 169, 111, false) != Result::kContinue ||
	    verifyWalkStep(86, 11111, 112, false) != Result::kContinue ||
	    verifyDisguiseDrop(6) != Result::kContinue || _state.flag(58) || _state.flag(171) || !_state.flag(173))
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis identity 6 use, node %d", _node));
	if (verifyWalkStep(66, 164, 111, false) != Result::kContinue ||
	    verifyWalkStep(95, 26, 10, false) != Result::kContinue || !_state.flag(23) || !_state.flag(173))
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis animation before walking, node %d", _node));
	debug("Journeyman 3 Atlantis identity use check: left identity 6 in 21/1/112, returned to 21/1/10");
	return Common::kNoError;
}

Common::Error GogRuntime::verifyAtlantisIdentityExchange(bool firstArtifact) {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(31, 21);
	_state.setFlag(32, 22);
	_state.setFlag(35, 1);
	_state.setFlag(44, -1);
	_state.setFlag(164, 1);
	_state.setFlag(173, 1);
	if (firstArtifact) {
		_state.setFlag(33, 23);
		_state.setFlag(234, 1);
		_state.setFlag(246, 3);
		_state.setFlag(289, 1);
		_state.setFlag(290, 1);
	}
	if (!loadInterfacePanels() || enter(21, 1, 10) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Atlantis identity exchange setup");
	const Common::Error exchange = runAtlantisIdentityExchange();
	if (exchange.getCode() != Common::kNoError)
		return exchange;
	return firstArtifact ? runFirstArtifactAfterAtlantisExchange() : runAtlantisIdentityVariants();
}

Common::Error GogRuntime::runFirstArtifactAfterAtlantisExchange() {
	const Common::Error variants = runAtlantisIdentityVariants();
	if (variants.getCode() != Common::kNoError)
		return variants;
	if (verifyTimePanelSelection(2) != Result::kContinue || _room->group != 23 || _room->key != 5 || _node != 2)
		return Common::Error(Common::kReadingFailed, "Shangri-La arrival after the Atlantis identity exchange");
	debug("Journeyman 3 time selection check: selected Shangri-La with El Dorado also available");
	return runElDoradoDisguiseJourney(true);
}

Common::Error GogRuntime::runAtlantisIdentityVariants() {
	if (verifyWalkStep(66, 164, 111, false) != Result::kContinue ||
	    verifyIdentityCapture(11, 164, 10011) != Result::kContinue || !_state.flag(64))
		return Common::Error(Common::kReadingFailed, "Atlantis identities 11 and 12 acquisition");
	if (verifyWalkStep(95, 26, 10, false) != Result::kContinue ||
	    verifyWalkStep(69, 39, 6, false) != Result::kContinue ||
	    verifyWalkStep(69, 16, 5, true) != Result::kContinue ||
	    verifyWalkStep(67, 17, 4, false) != Result::kContinue ||
	    verifyWalkStep(69, 9, 18, false) != Result::kContinue ||
	    verifyDisguiseDrop(11) != Result::kContinue || _state.flag(63) || !_state.flag(64) || !_state.flag(65) ||
	    !_state.flag(194) || _state.flag(44) != 13)
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis identity 13 transformation, node %d", _node));
	debug("Journeyman 3 Atlantis identity variants check: captured 11 and 12, transformed 11 into 13");
	return Common::kNoError;
}

Common::Error GogRuntime::runAtlantisIdentityExchange() {
	if (verifyTimePanelSelection(1) != Result::kContinue || _room->group != 22 || _room->key != 1 || _node != 4 ||
	    verifyWalkStep(64, 34, 2, false) != Result::kContinue ||
	    verifyWalkStep(68, 21, 25, false) != Result::kContinue ||
	    verifyWalkStep(64, 50, 26, false) != Result::kContinue ||
	    verifyWalkStep(86, 1026, 1, false) != Result::kContinue || _room->key != 3 ||
	    verifyWalkStep(68, 1, 2, true) != Result::kContinue ||
	    verifyWalkStep(68, 4, 8, false) != Result::kContinue ||
	    verifyWalkStep(68, 12, 10, false) != Result::kContinue ||
	    verifyWalkStep(68, 19, 11, true) != Result::kContinue ||
	    verifyWalkStep(64, 20, 12, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format("El Dorado approach to identity 26, room %d, node %d, action %u",
		                                                                    _room->key, _node, _unsupported));
	if (verifyWalkStep(64, 1006, 112, false) != Result::kContinue ||
	    verifyIdentityCapture(26, 3) != Result::kContinue ||
	    verifyWalkStep(64, 1007, 12, false) != Result::kContinue ||
	    verifyTimePanelSelection(0) != Result::kContinue || _room->group != 21 || _room->key != 1 ||
	    _node != 10 || !_state.flag(78))
		return Common::Error(Common::kReadingFailed, "Identity 26 acquisition and travel to Atlantis");
	debug("Journeyman 3 Atlantis exchange check: captured identity 26 in El Dorado and returned to 21/1/10");
	if (verifyWalkStep(66, 164, 11, false) != Result::kContinue ||
	    verifyWalkStep(18, 169, 111, false) != Result::kContinue ||
	    verifyWalkStep(86, 11111, 112, false) != Result::kContinue ||
	    verifyDisguiseDrop(26) != Result::kContinue || _state.flag(78) || _state.flag(173) || !_state.flag(177))
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis identity 26 target, node %d", _node));
	if (verifyWalkStep(66, 164, 111, false) != Result::kContinue ||
	    verifyWalkStep(86, 10111, 111, false) != Result::kContinue || _state.flag(177) || !_state.flag(181) ||
	    verifyWalkStep(86, 11111, 112, false) != Result::kContinue ||
	    verifyIdentityCapture(8, 181, 9112) != Result::kContinue || !_state.flag(171) || !_state.flag(1314))
		return Common::Error(Common::kReadingFailed, Common::String::format("Atlantis identity 8 reward, node %d", _node));
	debug("Journeyman 3 Atlantis exchange check: original target exchanged identity 26 for identity 8");
	return Common::kNoError;
}

Common::Error GogRuntime::verifyElDoradoDialoguePickup() {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	_state.setFlag(45, 10);
	if (!loadInterfacePanels() || enter(22, 4, 32) != Result::kContinue || collectItem(10, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "El Dorado dialogue pickup entry");
	return runElDoradoDialoguePickup();
}

Common::Error GogRuntime::runElDoradoDialoguePickup() {
	if (verifyWalkStep(43, 13, 32, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "El Dorado dialogue pickup entry");
	const int16 choices[] = {974, 972, 981, 991, 997, 1000, 1004, 973};
	const int16 withQuestions[] = {974, 972, 980, 981, 990, 991, 997, 1000, 1004, 973};
	const int16 pickupAfterQuestions[] = {972, 982, 981, 991, 997, 1000, 1005, 974, 973};
	const Result conversation = _dialogueRoute == 1 ? verifyConversationChoices(13, withQuestions, ARRAYSIZE(withQuestions)) :
	                            _dialogueRoute == 2 ? verifyConversationChoices(13, pickupAfterQuestions, ARRAYSIZE(pickupAfterQuestions)) :
	                            verifyConversationChoices(13, choices, ARRAYSIZE(choices));
	if (conversation != Result::kContinue ||
	    !_state.flag(111) || !_state.flag(235) ||
	    verifyWalkStep(68, 92, 31, true) != Result::kContinue || verifySelectItem(14) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "El Dorado dialogue pickup");
	if (_dialogueRoute) {
		const int16 reply = _dialogueRoute == 1 ? 994 : 1007;
		if (!_state.flag(reply) || !_state.flag(_dialogueRoute == 1 ? 985 : 987))
			return Common::Error(Common::kReadingFailed, "El Dorado optional questions around the pickup");
		debug("Journeyman 3 journey dialogue: route %u El Dorado pickup reply %d", _dialogueRoute, reply);
	}
	debug("Journeyman 3 El Dorado dialogue pickup check: original item 14 selected, flag 235 set");
	return Common::kNoError;
}

Common::Error GogRuntime::verifyWalkAcrossRooms() {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	if (!loadInterfacePanels() || enter(22, 3, 28) != Result::kContinue ||
	    verifyWalkStep(61, 4, 25, false) != Result::kContinue || _room->key != 4)
		return Common::Error(Common::kReadingFailed, "El Dorado first walk into room 4");
	_state.setFlag(257, 1);
	if (enter(22, 3, 28) != Result::kContinue ||
	    verifyWalkStep(61, 4, 32, false) != Result::kContinue || _room->key != 4)
		return Common::Error(Common::kReadingFailed, "El Dorado second walk into room 4");
	debug("Journeyman 3 room walk check: original El Dorado routes to 22/4/25 and 22/4/32");
	if (enter(23, 1, 1) != Result::kContinue || _room->key != 1 || _node != 2 ||
	    enter(23, 3, 1) != Result::kContinue || _room->key != 3 || _node != 4)
		return Common::Error(Common::kReadingFailed, "Shangri-La room entry aliases");
	debug("Journeyman 3 room entry check: original Shangri-La aliases reached 23/1/2 and 23/3/4");
	if (enter(23, 3, 7) != Result::kContinue ||
	    verifyWalkStep(61, 8, 33, false) != Result::kContinue || _room->key != 8)
		return Common::Error(Common::kReadingFailed, "Shangri-La walk into room 8");
	debug("Journeyman 3 room walk check: original Shangri-La route to 23/8/33");
	if (enter(22, 1, 1) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "El Dorado ambient trigger entry");
	const Node &scene = *findNode(*_room, _node);
	_state.setFlag(233, 1);
	_yaw = 270;
	if (hover(scene) != Result::kContinue || !_state.flag(233))
		return Common::Error(Common::kReadingFailed, "El Dorado ambient trigger outside view");
	_yaw = 90;
	if (hover(scene) != Result::kContinue || _state.flag(233) ||
	    _ambientTracks[0].key != 1047 || _ambientTracks[1].key != 1046)
		return Common::Error(Common::kReadingFailed, "El Dorado ambient trigger inside view");
	debug("Journeyman 3 room ambience check: restored cues 1047 and 1046 at 22/1/1");
	return Common::kNoError;
}

Common::Error GogRuntime::verifyElDoradoDisguiseJourney(bool continuous, bool revisit) {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(31, -1);
	_state.setFlag(32, 22);
	_state.setFlag(35, 1);
	_state.setFlag(44, -1);
	_state.setFlag(289, 1);
	_state.setFlag(290, 1);
	_state.setFlag(234, 1);
	_state.setFlag(246, 3);
	if (revisit) {
		const auto position = Common::find_if(_timePositions.begin(), _timePositions.end(), [](const TimePosition &entry) {
			return entry.group == 22;
		});
		if (position == _timePositions.end())
			return Common::Error(Common::kReadingFailed, "El Dorado revisit setup");
		*position = TimePosition{22, 3, 12, 45, 301, 0};
	}
	if (!loadInterfacePanels() || enter(23, continuous ? 5 : 3, continuous ? 2 : 15) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Shangri-La journey entry");
	return runElDoradoDisguiseJourney(continuous);
}

Common::Error GogRuntime::runElDoradoDisguiseJourney(bool continuous) {
	if (continuous && (verifyWalkStep(68, 3, 3, true) != Result::kContinue ||
	    verifyWalkStep(68, 12, 10, false) != Result::kContinue ||
	    verifyWalkStep(68, 21, 11, true) != Result::kContinue ||
	    verifyWalkStep(68, 22, 12, true) != Result::kContinue ||
	    verifyWalkStep(68, 24, 15, false) != Result::kContinue ||
	    verifyWalkStep(64, 26, 16, false) != Result::kContinue ||
	    verifyWalkStep(68, 27, 18, false) != Result::kContinue ||
	    verifyWalkStep(64, 48, 19, false) != Result::kContinue ||
	    verifyWalkStep(64, 49, 4, false) != Result::kContinue || _room->key != 3 ||
	    verifyWalkStep(66, 288, 5, false) != Result::kContinue ||
	    verifyWalkStep(71, 15, 16, true) != Result::kContinue ||
	    verifyWalkStep(71, 15, 15, true) != Result::kContinue))
		return Common::Error(Common::kReadingFailed, Common::String::format("Shangri-La approach, room %d, node %d, opcode %u",
		                                                                  _room->key, _node, _unsupported));
	if (verifyWalkStep(66, 290, 17, false) != Result::kContinue ||
	    verifyIdentityCapture(31, 289) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Shangri-La identity 31 capture");
	if (verifyTimePanelSelection(1) != Result::kContinue || _room->group != 22 || !_state.flag(83))
		return Common::Error(Common::kReadingFailed, "Shangri-La to El Dorado jump");
	if (_room->key == 3 && _node == 12) {
		debug("Journeyman 3 El Dorado journey check: captured identity 31 in Shangri-La and returned to 22/3/12");
		if (verifyWalkStep(68, 21, 10, false) != Result::kContinue ||
		    verifyWalkStep(68, 14, 2, false) != Result::kContinue ||
		    verifyWalkStep(64, 8, 1, false) != Result::kContinue ||
		    verifyWalkStep(64, 1001, 26, false) != Result::kContinue || _room->key != 1 ||
		    verifyWalkStep(68, 51, 25, true) != Result::kContinue ||
		    verifyWalkStep(68, 28, 2, false) != Result::kContinue)
			return Common::Error(Common::kReadingFailed, "El Dorado walk from the saved arrival to the market");
	} else {
		if (_room->key != 1 || _node != 4 || verifyWalkStep(64, 34, 2, false) != Result::kContinue)
			return Common::Error(Common::kReadingFailed, "El Dorado first arrival");
		debug("Journeyman 3 El Dorado journey check: captured identity 31 in Shangri-La and traveled to 22/1/4");
	}
	if (verifyWalkStep(64, 36, 1, false) != Result::kContinue ||
	    verifyWalkStep(43, 10, 1, false) != Result::kContinue || verifySelectItem(10) != Result::kContinue ||
	    verifyWalkStep(19, 233, 2, false) != Result::kContinue ||
	    verifyWalkStep(68, 21, 25, false) != Result::kContinue ||
	    verifyWalkStep(64, 50, 26, false) != Result::kContinue ||
	    verifyWalkStep(86, 1026, 1, false) != Result::kContinue || _room->key != 3 ||
	    verifyWalkStep(68, 1, 2, true) != Result::kContinue ||
	    verifyWalkStep(68, 4, 8, false) != Result::kContinue ||
	    verifyWalkStep(68, 12, 10, false) != Result::kContinue ||
	    verifyWalkStep(68, 44, 28, false) != Result::kContinue ||
	    verifyWalkStep(61, 4, 9, true) != Result::kContinue || _room->key != 4)
		return Common::Error(Common::kReadingFailed, Common::String::format("El Dorado journey, room %d, node %d, opcode %u",
		                                                                  _room->key, _node, _unsupported));
	const int16 waypoints[] = {7, 10, 11, 12, 13, 14};
	for (uint index = 0; index < ARRAYSIZE(waypoints); ++index) {
		const int16 segment = 67 + index;
		if (verifyWalkStep(68, segment, waypoints[index], true) != Result::kContinue)
			return Common::Error(Common::kReadingFailed, Common::String::format("El Dorado approach, segment %d, node %d", segment, _node));
	}
	if (verifyWalkStep(64, 17, 15, false) != Result::kContinue ||
	    verifyWalkStep(64, 20, 16, false) != Result::kContinue ||
	    verifyDisguiseDrop(31) != Result::kContinue || _node != 116 || !_state.flag(257) ||
	    verifyWalkStep(64, 27, 115, false) != Result::kContinue ||
	    verifyWalkStep(64, 91, 114, false) != Result::kContinue ||
	    verifyWalkStep(68, 81, 32, false) != Result::kContinue || _state.flag(45) != 10)
		return Common::Error(Common::kReadingFailed, Common::String::format("El Dorado passage for identity 31, node %d, opcode %u",
		                                                                  _node, _unsupported));
	debug("Journeyman 3 El Dorado journey check: identity 31 opened the path to 22/4/32, item 10 selected");
	if (!continuous)
		return Common::kNoError;
	const Common::Error pickup = runElDoradoDialoguePickup();
	if (pickup.getCode() != Common::kNoError)
		return pickup;
	if (verifyWalkStep(68, 93, 28, false) != Result::kContinue || _room->key != 3 ||
	    verifyWalkStep(68, 46, 27, true) != Result::kContinue ||
	    verifyWalkStep(68, 47, 10, true) != Result::kContinue ||
	    verifyWalkStep(68, 14, 2, false) != Result::kContinue ||
	    verifyWalkStep(64, 8, 1, false) != Result::kContinue ||
	    verifyWalkStep(64, 1001, 26, false) != Result::kContinue || _room->key != 1 ||
	    verifyWalkStep(68, 51, 25, true) != Result::kContinue ||
	    verifyWalkStep(68, 28, 2, false) != Result::kContinue ||
	    verifyWalkStep(64, 36, 1, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format("El Dorado dialogue return, room %d, node %d, opcode %u",
		                                                                  _room->key, _node, _unsupported));
	const Common::Error temple = runElDoradoTemple();
	if (temple.getCode() != Common::kNoError)
		return temple;
	if (verifySelectItem(0) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "El Dorado clear selected item before artifact return");
	_unpacedNarrative = true;
	return runElDoradoArtifactJourney();
}

Common::Error GogRuntime::verifyElDoradoTemple() {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	_state.setFlag(45, 14);
	_state.setFlag(234, 1);
	_state.setFlag(235, 1);
	_state.setFlag(246, 3);
	if (!loadInterfacePanels() || enter(22, 1, 1) != Result::kContinue ||
	    verifyWalkStep(43, 10, 1, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "El Dorado temple dialogue entry");
	return runElDoradoTemple();
}

Common::Error GogRuntime::runElDoradoTemple() {
	const int16 activeIdentity = _state.flag(44);
	const int16 choices[] = {853, 856, 854};
	if (verifyConversationChoices(10, choices, ARRAYSIZE(choices)) != Result::kContinue ||
	    !_state.flag(846) || !_state.flag(79) || _state.flag(44) != activeIdentity || _state.flag(234))
		return Common::Error(Common::kReadingFailed, "El Dorado temple dialogue identity");
	debug("Journeyman 3 El Dorado temple check: dialogue clip 846 granted identity 27");

	if (verifyWalkStep(19, 233, 2, false) != Result::kContinue ||
	    verifyWalkStep(68, 21, 25, false) != Result::kContinue ||
	    verifyWalkStep(64, 50, 26, false) != Result::kContinue ||
	    verifyWalkStep(86, 1026, 1, false) != Result::kContinue || _room->key != 3 ||
	    verifyWalkStep(68, 1, 2, true) != Result::kContinue ||
	    verifyWalkStep(68, 4, 8, false) != Result::kContinue ||
	    verifyWalkStep(68, 12, 10, false) != Result::kContinue ||
	    verifyWalkStep(68, 48, 25, false) != Result::kContinue ||
	    verifyWalkStep(68, 40, 23, false) != Result::kContinue ||
	    verifyWalkStep(68, 29, 301, false) != Result::kContinue || _room->key != 2 ||
	    verifyWalkStep(64, 1001, 501, false) != Result::kContinue ||
	    verifyDisguiseDrop(27) != Result::kContinue || _node != 1 ||
	    _state.flag(79) || !_state.flag(244) || _state.flag(246) ||
	    verifyWalkStep(64, 1, 3, false) != Result::kContinue ||
	    verifyWalkStep(64, 2, 4, false) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format("El Dorado temple entry, node %d, opcode %u", _node, _unsupported));
	debug("Journeyman 3 El Dorado temple check: identity 27 readied the wheels at 22/2/4");
	return runElDoradoWheels();
}

Common::Error GogRuntime::verifyElDoradoWheels() {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	if (!loadInterfacePanels() || enter(22, 2, 4) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "El Dorado wheel entry");
	return runElDoradoWheels();
}

Common::Error GogRuntime::runElDoradoWheels() {
	for (bool opensDoor : {false, true}) {
		if (verifyWalkStep(64, 1020, 504, false) != Result::kContinue ||
		    verifyWheelSetting(247, opensDoor ? 1 : 4) != Result::kContinue ||
		    verifyWalkStep(86, 1504, 4, false) != Result::kContinue ||
		    verifyWalkStep(68, 32, 6, false) != Result::kContinue ||
		    verifyWalkStep(64, 1026, 606, false) != Result::kContinue ||
		    verifyWheelSetting(249, 3) != Result::kContinue ||
		    verifyWalkStep(86, 1606, 6, false) != Result::kContinue ||
		    verifyWalkStep(64, 1032, 506, false) != Result::kContinue ||
		    verifyWheelSetting(248, opensDoor ? 5 : 4) != Result::kContinue ||
		    verifyWalkStep(86, 1506, 6, false) != Result::kContinue ||
		    verifyWalkStep(68, 39, 8, false) != Result::kContinue ||
		    verifyWalkStep(64, 1038, 508, false) != Result::kContinue ||
		    verifyWheelSetting(250, opensDoor ? 5 : 3) != Result::kContinue ||
		    hover(*findNode(*_room, _node)) != Result::kContinue)
			return Common::Error(Common::kReadingFailed, Common::String::format("El Dorado wheel path, node %d, opcode %u", _node, _unsupported));

		if (!opensDoor) {
			if (_node != 508 || _state.flag(246) || !_state.flag(236) || !_state.flag(237) || !_state.flag(23) ||
			    verifyWalkStep(86, 1508, 8, false) != Result::kContinue ||
			    verifyWalkStep(64, 45, 4, false) != Result::kContinue)
				return Common::Error(Common::kReadingFailed, "El Dorado secondary wheel combination");
			debug("Journeyman 3 El Dorado wheels check: secondary combination, flags 236 and 237");
		} else if (_node != 108 || _state.flag(246) != 1 || !_state.flag(1530)) {
			return Common::Error(Common::kReadingFailed, "El Dorado temple door");
		}
	}
	debug("Journeyman 3 El Dorado wheels check: door opened by four wheel inputs, scene 22/2/108");
	if (verifyWalkStep(64, 44, 103, false) != Result::kContinue ||
	    verifyWalkStep(64, 19, 101, false) != Result::kContinue ||
	    verifyWalkStep(68, 20, 23, false) != Result::kContinue || _room->key != 3 ||
	    verifyWalkStep(68, 27, 25, false) != Result::kContinue ||
	    verifyWalkStep(68, 42, 26, true) != Result::kContinue ||
	    verifyWalkStep(68, 43, 10, true) != Result::kContinue ||
	    verifyWalkStep(68, 14, 2, false) != Result::kContinue ||
	    verifyWalkStep(64, 8, 1, false) != Result::kContinue ||
	    verifyWalkStep(64, 1001, 26, false) != Result::kContinue || _room->key != 1 ||
	    verifyWalkStep(68, 51, 25, true) != Result::kContinue ||
	    verifyWalkStep(68, 28, 2, false) != Result::kContinue ||
	    verifyWalkStep(68, 21, 4, true) != Result::kContinue ||
	    verifyWalkStep(68, 2, 11, false) != Result::kContinue ||
	    verifyWalkStep(68, 7, 14, false) != Result::kContinue ||
	    verifyIdentityCapture(16, 237) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, Common::String::format("El Dorado wheel reward, room %d, node %d, opcode %u",
		                                                                  _room->key, _node, _unsupported));
	debug("Journeyman 3 El Dorado wheels check: acquired identity 16 at 22/1/14");
	return Common::kNoError;
}

GogRuntime::Result GogRuntime::verifyPanoramaPickup(const Node &panorama, const Interaction &hotspot) {
	Common::Event event;
	event.type = Common::EVENT_LBUTTONDOWN;
	event.mouse = Common::Point(kViewport.right - 1, kViewport.top + kViewport.height() / 2);
	if (handleInput(panorama, event) != Result::kContinue || !_panning)
		return Result::kInvalid;

	const double initialYaw = _yaw;
	const double initialPitch = _pitch;
	bool crossedSeam = false;
	for (uint i = 0; i < 90; ++i) {
		const double previousYaw = _yaw;
		advancePanoramaDrag(1.0 / 30);
		if (tickPanorama(panorama, 10) != Result::kContinue)
			return Result::kInvalid;
		crossedSeam |= _yaw < previousYaw;
	}
	if (!crossedSeam || fabs(_yaw - fmod(initialYaw + 90 * 319.0 / 64, 360.0)) > 0.001)
		return Result::kInvalid;

	event.type = Common::EVENT_MOUSEMOVE;
	event.mouse = Common::Point(kViewport.width() / 2, kViewport.bottom - 1);
	if (handleInput(panorama, event) != Result::kContinue)
		return Result::kInvalid;
	const double previousYaw = _yaw;
	for (uint i = 0; i < 24; ++i) {
		advancePanoramaDrag(1.0 / 30);
		if (tickPanorama(panorama, 10) != Result::kContinue)
			return Result::kInvalid;
	}
	if (_pitch != 60 || _yaw != previousYaw)
		return Result::kInvalid;

	event.mouse.y = kViewport.top + kViewport.height() / 2 - 128;
	if (handleInput(panorama, event) != Result::kContinue)
		return Result::kInvalid;
	for (uint i = 0; i < 20; ++i) {
		advancePanoramaDrag(1.0 / 30);
		if (tickPanorama(panorama, 10) != Result::kContinue)
			return Result::kInvalid;
	}
	if (_pitch != initialPitch)
		return Result::kInvalid;

	event.type = Common::EVENT_LBUTTONUP;
	if (handleInput(panorama, event) != Result::kContinue || _panning)
		return Result::kInvalid;

	if (!pointAtSceneRect(&hotspot.spatialWords[0], event.mouse))
		return Result::kInvalid;
	event.type = Common::EVENT_LBUTTONDOWN;
	const uint count = _inventory.size();
	if (handleInput(panorama, event) != Result::kContinue || _inventory.size() != count + 1 ||
	    _state.flag(97 + _inventory.back()) != 1 || hitTest(panorama) == &hotspot)
		return Result::kInvalid;
	debug("Journeyman 3 pan check: full rotation, pitch limit, projected click");
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::verifyFirstTimeJump(const Node &departure) {
	if (tickPanorama(departure, 10) != Result::kContinue ||
	    !_timeBanner.getPixels() || _state.flag(4) != 1 || _state.flag(37) != 0)
		return Result::kInvalid;

	Common::Event event;
	event.type = Common::EVENT_LBUTTONUP;
	if (handleInput(departure, event) != Result::kContinue)
		return Result::kInvalid;
	event.type = Common::EVENT_LBUTTONDOWN;
	event.mouse = Common::Point(kTimePanel.left + 5, kTimePanel.top + 5);
	if (handleInput(departure, event) != Result::kContinue || !_timePanelHeld)
		return Result::kInvalid;
	event.type = Common::EVENT_LBUTTONUP;
	if (handleInput(departure, event) != Result::kContinue || !_timePanelHeld || _state.flag(37))
		return Result::kInvalid;
	event.type = Common::EVENT_MOUSEMOVE;
	event.mouse.y = kTimePanel.bottom;
	if (handleInput(departure, event) != Result::kContinue || _timePanelHeld || _state.flag(37) != 1)
		return Result::kInvalid;
	event.type = Common::EVENT_LBUTTONUP;
	if (handleInput(departure, event) != Result::kContinue)
		return Result::kInvalid;

	if (tickPanorama(departure, 10) != Result::kContinue || _room->group != 11 || _room->key != 1 || _node != 9 ||
	    _pitch != 0 || _yaw != 270 || _panorama.w != 1536 || _swayPeriod != 86 ||
	    _inventory.size() != 1 || _state.flag(117) != 1 || _state.flag(36) != 0 ||
	    _inputLocks != 0 || _timeBanner.getPixels() || _ambientTracks[0].key != 1024)
		return Result::kInvalid;

	const Node &arrival = *findNode(*_room, _node);
	if (!pointAtSceneRect(&arrival.interactions.front().spatialWords[0], _mouse) || !hitTest(arrival))
		return Result::kInvalid;

	debug("Journeyman 3 arrival check: scene 11/1/9, ambient cue 1024, sway and navigation hotspot");
	event.type = Common::EVENT_LBUTTONDOWN;
	event.mouse = _mouse;
	if (handleInput(arrival, event) != Result::kContinue || _node != 7 ||
	    fabs(_pitch - 2.4) > 0.001 || fabs(_yaw - 107.8) > 0.001)
		return Result::kInvalid;
	const Node &approach = *findNode(*_room, _node);
	event.type = Common::EVENT_LBUTTONUP;
	if (handleInput(approach, event) != Result::kContinue ||
	    tickPanorama(approach, 10) != Result::kContinue || _node != 207 ||
	    fabs(_pitch - 2.4) > 0.001 || fabs(_yaw - 107.8) > 0.001)
		return Result::kInvalid;
	debug("Journeyman 3 walk check: scene 11/1/207, pitch %.1f, yaw %.1f", _pitch, _yaw);

	return Result::kContinue;
}

GogRuntime::Result GogRuntime::verifyArthurConversation() {
	const Node &approach = *findNode(*_room, _node);
	Common::Event event;
	event.type = Common::EVENT_LBUTTONDOWN;
	event.mouse = Common::Point(620, kViewport.top + kViewport.height() / 2);
	if (handleInput(approach, event) != Result::kContinue || !_panning)
		return Result::kInvalid;
	for (uint i = 0; i < 18; ++i) {
		advancePanoramaDrag(1.0 / 30);
		if (tickPanorama(approach, 10) != Result::kContinue)
			return Result::kInvalid;
	}
	event.type = Common::EVENT_LBUTTONUP;
	if (handleInput(approach, event) != Result::kContinue)
		return Result::kInvalid;

	const Interaction &hotspot = approach.interactions.front();
	if (!pointAtSceneRect(&hotspot.spatialWords[0], event.mouse))
		return Result::kInvalid;
	event.type = Common::EVENT_LBUTTONDOWN;
	if (handleInput(approach, event) != Result::kContinue || _node != 107 ||
	    !_backgroundInViewport || _background.w != kScreenWidth || _background.h != kViewportHeight)
		return Result::kInvalid;
	const Node &conversation = *findNode(*_room, _node);
	event.type = Common::EVENT_LBUTTONUP;
	if (handleInput(conversation, event) != Result::kContinue || tickPanorama(conversation, 10) != Result::kContinue ||
	    _node != 7 || !_panorama.getPixels() || _state.flag(28) != 1 || _state.flag(35) != 1 ||
	    _state.flag(47) != 1 || _state.flag(1118) != 1 || _inputLocks != 0 ||
	    waitForCondition(27) != Result::kContinue)
		return Result::kInvalid;
	debug("Journeyman 3 conversation check: four dialogue cues, Arthur activated, scene 11/1/7");
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::verifyFirstIdentity() {
	const Node &startNode = *findNode(*_room, _node);
	Common::Event event;
	event.type = Common::EVENT_LBUTTONDOWN;
	event.mouse = Common::Point(620, kViewport.top + kViewport.height() / 2);
	if (handleInput(startNode, event) != Result::kContinue || !_panning)
		return Result::kInvalid;
	for (uint i = 0; i < 19; ++i) {
		advancePanoramaDrag(1.0 / 30);
		if (tickPanorama(startNode, 10) != Result::kContinue)
			return Result::kInvalid;
	}
	event.type = Common::EVENT_LBUTTONUP;
	if (handleInput(startNode, event) != Result::kContinue)
		return Result::kInvalid;

	const Interaction *walk = nullptr;
	for (const Interaction &interaction : startNode.interactions)
		if (interaction.selector == 47 && interaction.spatialWords.size() == 5) {
			walk = &interaction;
			break;
		}
	if (!walk || !pointAtSceneRect(&walk->spatialWords[0], event.mouse))
		return Result::kInvalid;
	event.type = Common::EVENT_LBUTTONDOWN;
	if (handleInput(startNode, event) != Result::kContinue || _node != 1)
		return Result::kInvalid;
	const Node &arrival = *findNode(*_room, _node);
	event.type = Common::EVENT_LBUTTONUP;
	if (handleInput(arrival, event) != Result::kContinue || tickPanorama(arrival, 10) != Result::kContinue ||
	    _state.flag(1119) != 1 || _state.flag(1120) != 1 || _state.flag(139) != 1)
		return Result::kInvalid;

	event.type = Common::EVENT_LBUTTONDOWN;
	event.mouse = Common::Point(kViewport.width() / 2, kViewport.bottom - 1);
	if (handleInput(arrival, event) != Result::kContinue || !_panning)
		return Result::kInvalid;
	for (uint i = 0; i < 24; ++i) {
		advancePanoramaDrag(1.0 / 30);
		if (tickPanorama(arrival, 10) != Result::kContinue)
			return Result::kInvalid;
	}
	event.type = Common::EVENT_LBUTTONUP;
	if (handleInput(arrival, event) != Result::kContinue)
		return Result::kInvalid;

	const Interaction *capture = nullptr;
	for (const Interaction &interaction : arrival.interactions)
		if (interaction.selector == -52 && interaction.spatialWords.size() == 5) {
			capture = &interaction;
			break;
		}
	if (!capture || !pointAtSceneRect(&capture->spatialWords[0], event.mouse))
		return Result::kInvalid;

	event.type = Common::EVENT_LBUTTONDOWN;
	Common::Event release = event;
	release.type = Common::EVENT_LBUTTONUP;
	_system.getEventManager()->pushEvent(release);
	if (handleInput(arrival, event) != Result::kContinue || !_identities.empty() ||
	    _state.flag(138) != 1 || _state.flag(52) || _state.flag(44) != -1)
		return Result::kInvalid;

	Common::Event move = event;
	move.type = Common::EVENT_MOUSEMOVE;
	move.mouse = Common::Point(kViewport.width() / 2, kIdentityDropArea.top);
	release.mouse = move.mouse;
	_system.getEventManager()->pushEvent(move);
	_system.getEventManager()->pushEvent(release);
	if (handleInput(arrival, event) != Result::kContinue || !_identities.empty() ||
	    _state.flag(138) != 1 || _state.flag(52) || _state.flag(44) != -1)
		return Result::kInvalid;

	move.mouse = Common::Point(kIdentityDropArea.left + kIdentityDropArea.width() / 2,
	                           kIdentityDropArea.top + kIdentityDropArea.height() / 2);
	release.mouse = move.mouse;
	_system.getEventManager()->pushEvent(move);
	_system.getEventManager()->pushEvent(release);
	if (handleInput(arrival, event) != Result::kContinue || _identities.size() != 1 || _identities.front() != 0 ||
	    _state.flag(52) != 1 || _state.flag(44) != 0 || _state.flag(138) || !_identityPortrait.getPixels())
		return Result::kInvalid;

	debug("Journeyman 3 identity check: scene 11/1/1, canceled drag and successful capture");
	return Result::kContinue;
}

bool GogRuntime::pointAtSceneRect(const int16 *rect, Common::Point &point) {
	const int top = rect[1] >= 1000 ? rect[1] - 1000 : rect[1];
	const double v = (top + rect[3]) / 2.0;
	if (!_panorama.getPixels()) {
		point = Common::Point((rect[0] + rect[2]) / 2, int(v) + (_backgroundInViewport ? kViewportTop : 0));
		return _background.getPixels();
	}
	const double u = fmod((rect[0] + rect[2]) / 2.0, _panorama.w);
	double pitch, yaw;
	panoramaProjection().aimAt(u, v, pitch, yaw);
	if (alignView(pitch, yaw) != Result::kContinue)
		return false;
	ProjectionPoint target;
	if (!panoramaProjection().screenPoint(u, v, target))
		return false;
	point = Common::Point(int(target.x + 0.5), int(target.y + 0.5) + kViewport.top);
	return kViewport.contains(point);
}

GogRuntime::Result GogRuntime::verifySelectItem(int16 item) {
	const Node &node = *findNode(*_room, _node);
	Common::Event click;
	click.type = Common::EVENT_LBUTTONDOWN;
	click.mouse = Common::Point(kInventoryPanel.left + 12, kInventoryPanel.top + 10);
	if (handleInput(node, click) != Result::kContinue || !_inventoryGrid.getPixels())
		return Result::kInvalid;
	if (!inventoryItemPoint(item, click.mouse))
		return Result::kInvalid;
	if (handleInput(node, click) != Result::kContinue || _state.flag(45) != item)
		return Result::kInvalid;
	click.type = Common::EVENT_LBUTTONUP;
	return handleInput(node, click);
}

GogRuntime::Result GogRuntime::verifyConversationChoices(int16 actor, const int16 *choices, uint count) {
	const Node &node = *findNode(*_room, _node);
	const auto talk = Common::find_if(node.interactions.begin(), node.interactions.end(), [actor](const Interaction &entry) {
		for (const Action &step : entry.actions)
			if (step.code() == 96 && step.words[0] == actor)
				return true;
		return false;
	});
	Common::Event click;
	click.type = Common::EVENT_LBUTTONDOWN;
	if (talk == node.interactions.end() || !pointAtSceneRect(&talk->spatialWords[0], click.mouse))
		return Result::kInvalid;
	for (uint index = count; index > 0; --index)
		_verifyDialogueChoices.push_back(DialogueInput{choices[index - 1], -1});
	const Result result = handleInput(node, click);
	return _verifyDialogueChoices.empty() ? result : Result::kInvalid;
}

GogRuntime::Result GogRuntime::verifyWheelSetting(int16 flag, int16 value) {
	const Node &node = *findNode(*_room, _node);
	for (const Interaction &choice : node.interactions) {
		if (choice.spatialWords.size() < 5 || choice.actions.empty())
			continue;
		const Action &setting = choice.actions.back();
		if (setting.code() != 20 || setting.arity() != 2 || setting.words[0] != flag || setting.words[1] != value)
			continue;
		const auto cue = Common::find_if(choice.actions.begin(), choice.actions.end(), [](const Action &step) {
			return step.code() == 85;
		});
		Common::Event click;
		click.type = Common::EVENT_LBUTTONDOWN;
		if (cue == choice.actions.end() || !pointAtSceneRect(&choice.spatialWords[0], click.mouse))
			return Result::kInvalid;
		const uint32 start = _system.getMillis();
		if (handleInput(node, click) != Result::kContinue || _state.flag(flag) != value ||
		    _state.flag(cue->words[0]) || !_state.flag(1531) || _system.getMillis() - start < 1000)
			return Result::kInvalid;
		click.type = Common::EVENT_LBUTTONUP;
		return handleInput(node, click);
	}
	return Result::kInvalid;
}

GogRuntime::Result GogRuntime::verifyInventorySelection() {
	const Node &node = *findNode(*_room, _node);
	const Common::Point panel(kInventoryPanel.left + 12, kInventoryPanel.top + 10);
	for (int cell = 1; cell >= 0; --cell) {
		Common::Event event;
		event.type = Common::EVENT_LBUTTONDOWN;
		event.mouse = panel;
		if (handleInput(node, event) != Result::kContinue || _inventoryGrid.h != 51 ||
		    _inventoryChoices.size() != 2 || _inventoryChoices[0] != 0 || _inventoryChoices[1] != 20)
			return Result::kInvalid;
		event.type = Common::EVENT_LBUTTONUP;
		if (handleInput(node, event) != Result::kContinue)
			return Result::kInvalid;
		event.type = Common::EVENT_LBUTTONDOWN;
		event.mouse = Common::Point(kInventoryGridLeft + cell * kInventoryCellWidth + kInventoryCellWidth / 2,
		                            kViewportBottom - kInventoryCellHeight / 2);
		if (handleInput(node, event) != Result::kContinue || _inventoryGrid.getPixels() || _state.flag(45) != cell * 20)
			return Result::kInvalid;
		event.type = Common::EVENT_LBUTTONUP;
		if (handleInput(node, event) != Result::kContinue)
			return Result::kInvalid;
		present();
		if (!_inventoryPreview.getPixels() || _inventoryPreviewItem != cell * 20)
			return Result::kInvalid;
	}
	debug("Journeyman 3 inventory selection check: original item 20 selected and cleared");
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::verifyWalkStep(uint opcode, int16 segment, int16 destination, bool releaseAtWaypoint, uint actionIndex) {
	const Node &node = *findNode(*_room, _node);
	const Interaction *walk = nullptr;
	for (const Interaction &interaction : node.interactions) {
		if (interaction.spatialWords.size() < 5 || interaction.actions.size() <= actionIndex)
			continue;
		const int16 cursor = interaction.spatialWords.back();
		if (cursor >= -299 && cursor <= -200)
			continue;
		const Action &action = interaction.actions[actionIndex];
		if (action.code() == opcode && action.words[0] == segment) {
			walk = &interaction;
			break;
		}
	}
	Common::Event press;
	press.type = Common::EVENT_LBUTTONDOWN;
	if (!walk || !pointAtSceneRect(&walk->spatialWords[0], press.mouse))
		return Result::kInvalid;
	Common::Event release = press;
	release.type = Common::EVENT_LBUTTONUP;
	if (releaseAtWaypoint)
		_system.getEventManager()->pushEvent(release);
	if (handleInput(node, press) != Result::kContinue || _node != destination)
		return Result::kInvalid;
	trackInput(release);
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::verifyFirstDisguiseUse() {
	if (verifyWalkStep(68, 1, 3, false) != Result::kContinue ||
	    verifyWalkStep(68, 3, 4, true) != Result::kContinue ||
	    verifyWalkStep(68, 4, 5, true) != Result::kContinue ||
	    verifyWalkStep(68, 5, 6, true) != Result::kContinue ||
	    verifyWalkStep(64, 17, 10, false) != Result::kContinue ||
	    verifyWalkStep(64, 21, 11, false) != Result::kContinue ||
	    verifyWalkStep(67, 22, 10, false) != Result::kContinue ||
	    _pitch != 0 || _yaw != 51)
		return Result::kInvalid;
	const Node &node = *findNode(*_room, _node);
	const Interaction *drop = nullptr;
	for (const Interaction &interaction : node.interactions)
		if (interaction.spatialWords.size() == 5 && interaction.spatialWords.back() == -200) {
			drop = &interaction;
			break;
		}
	Common::Point target;
	if (!drop || !pointAtSceneRect(&drop->spatialWords[0], target))
		return Result::kInvalid;
	Common::Event event;
	event.type = Common::EVENT_LBUTTONDOWN;
	event.mouse = target;
	if (handleInput(node, event) != Result::kContinue || _node != 10)
		return Result::kInvalid;
	event.type = Common::EVENT_LBUTTONUP;
	if (handleInput(node, event) != Result::kContinue)
		return Result::kInvalid;

	for (int attempt = 0; attempt < 3; ++attempt) {
		event.type = Common::EVENT_LBUTTONDOWN;
		event.mouse = Common::Point(kIdentityPortrait.left + 12, kIdentityPortrait.top + 12);
		if (handleInput(node, event) != Result::kContinue || !_identityPanelPressed)
			return Result::kInvalid;
		event.type = Common::EVENT_LBUTTONUP;
		if (handleInput(node, event) != Result::kContinue || !_identityGrid.getPixels())
			return Result::kInvalid;
		event.type = Common::EVENT_LBUTTONDOWN;
		event.mouse = Common::Point(kIdentityGridLeft + kIdentityCellWidth / 2, kViewportBottom - kIdentityCellHeight / 2);
		if (handleInput(node, event) != Result::kContinue || _draggedIdentity != 0)
			return Result::kInvalid;
		const bool valid = attempt == 2;
		if (attempt) {
			event.type = Common::EVENT_MOUSEMOVE;
			event.mouse = valid ? target + kIdentityTargetOffset : Common::Point(kViewport.right - 1, kViewport.bottom - 1);
			if (handleInput(node, event) != Result::kContinue)
				return Result::kInvalid;
		}
		event.type = Common::EVENT_LBUTTONUP;
		if (handleInput(node, event) != Result::kContinue || _draggedIdentity >= 0)
			return Result::kInvalid;
		if (!valid && (_node != 10 || _state.flag(44) != 0 || _state.flag(52) != 1))
			return Result::kInvalid;
	}
	if (_node != 14 || _state.flag(44) != -1 || _state.flag(52) || !_identities.empty() || _identityPortrait.getPixels())
		return Result::kInvalid;
	debug("Journeyman 3 disguise use check: identity 0 removed by script, scene 11/1/14");
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::verifyCircularWalk() {
	if (verifyWalkStep(68, 27, 16, false) != Result::kContinue ||
	    verifyWalkStep(64, 1001, 17, false) != Result::kContinue ||
	    verifyWalkStep(71, 31, 18, true) != Result::kContinue ||
	    verifyWalkStep(71, 35, 17, true) != Result::kContinue ||
	    verifyWalkStep(71, 31, 18, true) != Result::kContinue ||
	    verifyWalkStep(64, 1002, 22, false) != Result::kContinue)
		return Result::kInvalid;
	debug("Journeyman 3 circular walk check: original forward and reverse segments, scene 11/1/22");
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::verifyFirstReturn() {
	const Node &node = *findNode(*_room, _node);
	const Interaction *returnHotspot = nullptr;
	for (const Interaction &interaction : node.interactions) {
		if (interaction.spatialWords.size() == 5 && !interaction.actions.empty() &&
		    interaction.actions.front().code() == 140) {
			returnHotspot = &interaction;
			break;
		}
	}
	Common::Event press;
	press.type = Common::EVENT_LBUTTONDOWN;
	if (!returnHotspot || !pointAtSceneRect(&returnHotspot->spatialWords[0], press.mouse))
		return Result::kInvalid;
	if (handleInput(node, press) != Result::kContinue || _room->group != 2 || _room->key != 1 || _node != 100 ||
	    _state.flag(118) != 1 || !_state.flag(1125) || _inputLocks || !_panorama.getPixels())
		return Result::kInvalid;
	Common::Event release = press;
	release.type = Common::EVENT_LBUTTONUP;
	const Node &arrival = *findNode(*_room, _node);
	if (handleInput(arrival, release) != Result::kContinue || tickPanorama(arrival, 11) != Result::kContinue ||
	    !_state.flag(1091) || !_state.flag(1092) || _state.flag(3) || _inputLocks ||
	    _node != 100 || _state.flag(118) != 1)
		return Result::kInvalid;
	debug("Journeyman 3 first return check: scene 2/1/100, Arthur debrief completed, return count 1");
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::verifyTimePanelSelection(int chosenSlot) {
	const Node &current = *findNode(*_room, _node);
	const Room *room = _room;
	const int16 node = _node;
	const Common::Point panel(kTimePanel.left + 12, kTimePanel.top + 10);
	for (int slot = 0; slot <= chosenSlot; ++slot) {
		const int destination = _state.flag(31 + slot);
		if (slot < chosenSlot && destination > 0 && destination != room->group)
			continue;
		Common::Event press;
		press.type = Common::EVENT_LBUTTONDOWN;
		press.mouse = panel;
		if (handleInput(current, press) != Result::kContinue || _timeDestinations.h != 121)
			return Result::kInvalid;
		Common::Event release = press;
		release.type = Common::EVENT_LBUTTONUP;
		press.mouse.y = kViewportTop + slot * kTimeDestinationHeight + 20;
		if (slot == chosenSlot) {
			release.mouse = press.mouse;
			if (handleInput(current, release) != Result::kContinue || _timeDestinations.getPixels())
				return Result::kInvalid;
		} else {
			if (handleInput(current, release) != Result::kContinue || !_timeDestinations.getPixels() ||
			    handleInput(current, press) != Result::kContinue || _timeDestinations.getPixels())
				return Result::kInvalid;
		}
		release.mouse = press.mouse;
		trackInput(release);
		if (slot < chosenSlot && (_room != room || _node != node))
			return Result::kInvalid;
	}
	return Result::kContinue;
}

Common::Error GogRuntime::verifyArthurOptions(Engine &engine) {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_useConfiguredOptions = true;
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	if (!loadInterfacePanels() || enter(21, 2, 9) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Arthur options test setup");
	const auto portraitMatches = [&](const Graphics::Surface &expected, int x, int y) {
		present();
		const Graphics::Surface *screen = _system.lockScreen();
		if (!screen)
			return false;
		bool matches = true;
		for (int row = 0; row < kArthurPortrait.height() && matches; ++row) {
			matches = !memcmp(screen->getBasePtr(kArthurPortrait.left, kArthurPortrait.top + row),
			                  expected.getBasePtr(x, y + row), kArthurPortrait.width() * screen->format.bytesPerPixel);
		}
		_system.unlockScreen();
		return matches;
	};
	if (!portraitMatches(_bottomPanel, kArthurPortrait.left, kArthurPortrait.top - kViewportBottom))
		return Common::Error(Common::kReadingFailed, "Arthur inactive portrait area");
	Common::Event cancel;
	cancel.type = Common::EVENT_KEYDOWN;
	cancel.kbd = Common::KeyState(Common::KEYCODE_ESCAPE, Common::ASCII_ESCAPE);
	Common::Event menu;
	menu.type = Common::EVENT_KEYDOWN;
	menu.kbd = Common::KeyState(Common::KEYCODE_F5, Common::ASCII_F5);
	if (handleInput(*findNode(*_room, _node), menu) != Result::kContinue || _menuCommand != MenuCommand::kScummVM)
		return Common::Error(Common::kReadingFailed, "F5 did not request the ScummVM menu");
	_system.getEventManager()->pushEvent(cancel);
	if (runMenuCommand(engine) != Result::kContinue || engine.isPaused() || _atMenuPoll ||
	    _room->group != 21 || _room->key != 2 || _node != 9)
		return Common::Error(Common::kReadingFailed, "ScummVM menu did not resume the scene after Escape");
	debug("Journeyman 3 ScummVM menu check: F5 opened the global menu and Escape resumed the panorama");
	_system.getEventManager()->pushEvent(cancel);
	_menuCommand = MenuCommand::kOptions;
	if (runMenuCommand(engine) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Arthur options dialog");
	_state.setFlag(47, 1);
	_state.setFlag(207, 1);
	_pitch = 22;
	_yaw = 0;
	const char *domain = Common::ConfigManager::kTransientDomain;
	Audio::Mixer *mixer = _system.getMixer();
	ConfMan.setInt("arthur_comments", int(ArthurMode::kNormal), domain);
	ConfMan.setBool("arthur_comment_cue", true, domain);
	if (updateArthur() != Result::kContinue || _arthurHint != 1223 ||
	    !mixer->isSoundHandleActive(_arthurCueSound) || mixer->isSoundHandleActive(_speechSound))
		return Common::Error(Common::kReadingFailed, Common::String::format(
		    "Arthur Normal mode, hint %d, cue %d", _arthurHint, mixer->isSoundHandleActive(_arthurCueSound)));

	ConfMan.setInt("arthur_comments", int(ArthurMode::kChatty), domain);
	if (updateArthur() != Result::kContinue || !_state.flag(1223) ||
	    !mixer->isSoundHandleActive(_speechSound) || _arthurAutoHintAvailable)
		return Common::Error(Common::kReadingFailed, "Arthur Chatty automatic comment");
	mixer->stopHandle(_speechSound);

	ConfMan.setInt("arthur_comments", int(ArthurMode::kQuiet), domain);
	_state.setFlag(567, 1);
	_state.setFlag(30, 1);
	if (updateArthur() != Result::kContinue || _pendingArthurHint != 1234 ||
	    _arthurHint != 1234 || !_state.flag(196) || _state.flag(1234) || mixer->isSoundHandleActive(_speechSound))
		return Common::Error(Common::kReadingFailed, "Arthur Quiet deferral");
	Common::MemoryWriteStreamDynamic save(DisposeAfterUse::YES);
	_atMenuPoll = true;
	const Common::Error written = writeSave(save);
	_atMenuPoll = false;
	if (written.getCode() != Common::kNoError)
		return written;
	Common::MemoryReadStream savedState(save.getData(), save.size());
	const Common::Error restored = readSave(savedState);
	if (restored.getCode() != Common::kNoError)
		return restored;
	if (updateArthur() != Result::kContinue || _pendingArthurHint != 1234 || _arthurHint != 1234)
		return Common::Error(Common::kReadingFailed, "Reloaded Arthur hint");
	if (!portraitMatches(_arthurPortrait, 0, 0))
		return Common::Error(Common::kReadingFailed, "Reloaded Arthur portrait");
	Common::Event event;
	event.type = Common::EVENT_MOUSEMOVE;
	event.mouse = Common::Point(kArthurHint.left + 5, kArthurHint.top + 5);
	if (handleInput(*findNode(*_room, _node), event) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Arthur hint hover");
	present();
	const Graphics::Surface *screen = _system.lockScreen();
	if (!screen)
		return Common::Error(Common::kReadingFailed, "Arthur hint screen");
	const bool visible = !memcmp(screen->getBasePtr(kArthurHint.left, kArthurHint.top + 10),
	                             _arthurButtons[3].getBasePtr(0, 10),
	                             _arthurButtons[3].w * screen->format.bytesPerPixel);
	_system.unlockScreen();
	if (!visible || _cursorShape != kCursorDialogue)
		return Common::Error(Common::kReadingFailed, "Arthur hint button");
	event.type = Common::EVENT_LBUTTONDOWN;
	if (handleInput(*findNode(*_room, _node), event) != Result::kContinue ||
	    _pendingArthurHint || !_state.flag(1234) || !mixer->isSoundHandleActive(_speechSound))
		return Common::Error(Common::kReadingFailed, "Arthur Quiet manual comment");
	bool scriptedSpeech;
	if (!_state.testCondition(27, scriptedSpeech) || scriptedSpeech || waitForCondition(27) != Result::kContinue ||
	    !mixer->isSoundHandleActive(_speechSound))
		return Common::Error(Common::kReadingFailed, "Arthur hint blocked the scene");
	const Node &scene = *findNode(*_room, _node);
	event.type = Common::EVENT_LBUTTONUP;
	if (handleInput(scene, event) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Arthur hint button release");
	const double beforeTurn = _yaw;
	event.type = Common::EVENT_KEYDOWN;
	event.kbd = Common::KeyState(Common::KEYCODE_RIGHT);
	if (handleInput(scene, event) != Result::kContinue || _yaw != fmod(beforeTurn + 4, 360.0) ||
	    !mixer->isSoundHandleActive(_speechSound))
		return Common::Error(Common::kReadingFailed, "Panorama controls during Arthur hint");
	const double beforeDrag = _yaw;
	event.type = Common::EVENT_LBUTTONDOWN;
	event.mouse = Common::Point(448, 204);
	if (handleInput(scene, event) != Result::kContinue || !_panning)
		return Common::Error(Common::kReadingFailed, "Panorama drag start during Arthur hint");
	advancePanoramaDrag(1.0 / 30);
	event.type = Common::EVENT_LBUTTONUP;
	if (handleInput(scene, event) != Result::kContinue || _panning || _yaw != fmod(beforeDrag + 2, 360.0) ||
	    !mixer->isSoundHandleActive(_speechSound))
		return Common::Error(Common::kReadingFailed, "Panorama drag during Arthur hint");
	ConfMan.setInt("arthur_comments", int(ArthurMode::kNormal), domain);
	_state.setFlag(1223, 0);
	const Action scriptedCue{(1 << 8) | 130, {1223}};
	if (executeHostAction(scriptedCue, _state) != Result::kContinue || !_state.testCondition(27, scriptedSpeech) ||
	    !scriptedSpeech || _speechKey != 1223)
		return Common::Error(Common::kReadingFailed, "Scripted speech did not take precedence over Arthur hint");
	debug("Journeyman 3 Arthur options: notification, automatic comment and saved deferred hint verified");
	debug("Journeyman 3 Arthur panel check: hint button drawn, highlighted and clicked");
	debug("Journeyman 3 Arthur portrait check: empty before activation and visible after save restoration");
	debug("Journeyman 3 Arthur hint playback: scene waits bypassed, camera still moves, scripted voice takes precedence");
	return Common::kNoError;
}

Common::Error GogRuntime::verifyTimeFlybys() {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_useConfiguredOptions = true;
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	if (!loadInterfacePanels() || !ConfMan.getBool("time_flybys"))
		return Common::Error(Common::kReadingFailed, "Time fly-through test setup");
	for (const int16 group : {12, 22}) {
		if (enter(2, 1, 101) != Result::kContinue)
			return Common::Error(Common::kReadingFailed, "Time fly-through test hub");
		const bool intact = group == 22;
		_state.setFlag(32, group);
		_state.setFlag(34, intact);
		Result selection;
		if (intact) {
			_state.setFlag(31, -1);
			const Node &hub = *findNode(*_room, _node);
			Common::Event event;
			event.type = Common::EVENT_KEYDOWN;
			event.kbd = Common::KeyState(Common::KEYCODE_t);
			if (handleInput(hub, event) != Result::kContinue || !_timeDestinations.getPixels())
				return Common::Error(Common::kReadingFailed, "Time fly-through keyboard menu");
			event.kbd = Common::KeyState(Common::KEYCODE_DOWN);
			if (handleInput(hub, event) != Result::kContinue || _timeMenuFocus != 1)
				return Common::Error(Common::kReadingFailed, "Time fly-through keyboard focus");
			event.kbd = Common::KeyState(Common::KEYCODE_RETURN);
			selection = handleInput(hub, event);
		} else {
			selection = verifyTimePanelSelection(1);
		}
		if (selection != Result::kContinue || _room->group != group || _room->key != 1)
			return Common::Error(Common::kReadingFailed, "Time fly-through destination");
	}
	debug("Journeyman 3 time fly-through check: original destroyed and intact films played from the time panel");
	return Common::kNoError;
}

GogRuntime::Result GogRuntime::verifyNextTimeDestination() {
	if (verifyTimePanelSelection(1) != Result::kContinue ||
	    _room->group != 12 || _room->key != 1 || _node != 28 || _pitch != 0 || _yaw != 0 ||
	    tickPanorama(*findNode(*_room, _node), 12) != Result::kContinue || !_state.flag(1158) ||
	    waitForCondition(27) != Result::kContinue)
		return Result::kInvalid;
	debug("Journeyman 3 time selection check: disabled slot 0, selected slot 1, scene 12/1/28");
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::verifySecondIdentity() {
	if (verifyWalkStep(126, 1162, 28, false) != Result::kContinue || !_state.flag(141) || !_state.flag(1162) ||
	    waitForCondition(27) != Result::kContinue ||
	    verifyWalkStep(89, 1001, 28, false) != Result::kContinue || !_state.flag(142) ||
	    verifyWalkStep(64, 1002, 29, false) != Result::kContinue ||
	    verifyWalkStep(64, 1003, 30, false) != Result::kContinue ||
	    verifyIdentityCapture(24, 143) != Result::kContinue)
		return Result::kInvalid;

	if (!_state.flag(1044) && !waitForInputOrTime(4200, false))
		return Result::kHalt;
	if (!_state.flag(1044))
		return Result::kInvalid;
	debug("Journeyman 3 second identity check: identity 24, scene 12/1/30");
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::verifyIdentityCapture(int16 identity, int16 guard, int16 script) {
	const Node &node = *findNode(*_room, _node);
	const Interaction *capture = nullptr;
	const uint opcode = script ? 86 : 109;
	const int16 operand = script ? script : identity;
	for (const Interaction &interaction : node.interactions) {
		if (interaction.spatialWords.size() == 5 && !interaction.actions.empty() && interaction.actions.front().code() == opcode &&
		    interaction.actions.front().words[0] == operand) {
			capture = &interaction;
			break;
		}
	}
	Common::Event press;
	press.type = Common::EVENT_LBUTTONDOWN;
	if (!capture || !pointAtSceneRect(&capture->spatialWords[0], press.mouse))
		return Result::kInvalid;
	Common::Event move;
	move.type = Common::EVENT_MOUSEMOVE;
	move.mouse = Common::Point(kIdentityPortrait.left + 20, kIdentityPortrait.top + 20);
	Common::Event release = move;
	release.type = Common::EVENT_LBUTTONUP;
	_system.getEventManager()->pushEvent(move);
	_system.getEventManager()->pushEvent(release);
	if (handleInput(node, press) != Result::kContinue || !_state.flag(52 + identity) || _state.flag(44) != identity ||
	    _state.flag(guard) || !_identityPortrait.getPixels())
		return Result::kInvalid;
	return Result::kContinue;
}

bool GogRuntime::queueDialogueDisguiseDrop(const Node &node, const ConversationLabel &label) {
	const auto owned = Common::find_if(_identities.begin(), _identities.end(), [&label](int16 identity) {
		return Common::find(label.dropIdentities.begin(), label.dropIdentities.end(), identity) != label.dropIdentities.end();
	});
	if (owned == _identities.end())
		return false;
	const auto target = Common::find_if(node.interactions.begin(), node.interactions.end(), [owned](const Interaction &input) {
		return input.spatialWords.size() >= 5 && input.spatialWords.back() == -200 - *owned;
	});
	Common::Point point;
	if (target == node.interactions.end() || !pointAtSceneRect(target->spatialWords.data(), point))
		return false;
	const uint cell = owned - _identities.begin();
	const uint rows = (_identities.size() + kIdentityColumns - 1) / kIdentityColumns;
	Common::Event event;
	event.type = Common::EVENT_LBUTTONDOWN;
	event.mouse = Common::Point(kIdentityPortrait.left + 12, kIdentityPortrait.top + 12);
	_system.getEventManager()->pushEvent(event);
	event.type = Common::EVENT_LBUTTONUP;
	_system.getEventManager()->pushEvent(event);
	event.type = Common::EVENT_LBUTTONDOWN;
	event.mouse = Common::Point(kIdentityGridLeft + (cell % kIdentityColumns) * kIdentityCellWidth + kIdentityCellWidth / 2,
	                            kViewportBottom - rows * kIdentityCellHeight - 1 + (cell / kIdentityColumns) * kIdentityCellHeight + kIdentityCellHeight / 2);
	_system.getEventManager()->pushEvent(event);
	event.type = Common::EVENT_MOUSEMOVE;
	event.mouse = point + kIdentityTargetOffset;
	_system.getEventManager()->pushEvent(event);
	event.type = Common::EVENT_LBUTTONUP;
	_system.getEventManager()->pushEvent(event);
	return true;
}

GogRuntime::Result GogRuntime::verifyDisguiseDrop(int16 identity) {
	const Node &node = *findNode(*_room, _node);
	const Interaction *drop = nullptr;
	for (const Interaction &interaction : node.interactions) {
		if (interaction.spatialWords.size() >= 5 && interaction.spatialWords.back() == -200 - identity) {
			drop = &interaction;
			break;
		}
	}
	Common::Point target;
	if (!drop || !pointAtSceneRect(&drop->spatialWords[0], target))
		return Result::kInvalid;

	uint cell = 0;
	while (cell < _identities.size() && _identities[cell] != identity)
		++cell;
	if (cell == _identities.size())
		return Result::kInvalid;
	Common::Event event;
	event.type = Common::EVENT_LBUTTONDOWN;
	event.mouse = Common::Point(kIdentityPortrait.left + 12, kIdentityPortrait.top + 12);
	if (handleInput(node, event) != Result::kContinue)
		return Result::kInvalid;
	event.type = Common::EVENT_LBUTTONUP;
	if (handleInput(node, event) != Result::kContinue || !_identityGrid.getPixels())
		return Result::kInvalid;
	event.type = Common::EVENT_LBUTTONDOWN;
	event.mouse = Common::Point(kIdentityGridLeft + (cell % kIdentityColumns) * kIdentityCellWidth + kIdentityCellWidth / 2,
	                            kViewportBottom - _identityGrid.h + (cell / kIdentityColumns) * kIdentityCellHeight + kIdentityCellHeight / 2);
	if (handleInput(node, event) != Result::kContinue || _draggedIdentity != identity)
		return Result::kInvalid;
	event.type = Common::EVENT_MOUSEMOVE;
	event.mouse = target + kIdentityTargetOffset;
	if (handleInput(node, event) != Result::kContinue)
		return Result::kInvalid;
	event.type = Common::EVENT_LBUTTONUP;
	return handleInput(node, event);
}

GogRuntime::Result GogRuntime::verifyElDoradoDisguises() {
	if (verifyWalkStep(66, 143, 1, false) != Result::kContinue ||
	    verifyWalkStep(64, 19, 2, false) != Result::kContinue ||
	    verifyWalkStep(68, 20, 3, true) != Result::kContinue ||
	    verifyWalkStep(68, 21, 4, true) != Result::kContinue ||
	    verifyWalkStep(68, 1, 11, false) != Result::kContinue ||
	    verifyWalkStep(68, 7, 12, true) != Result::kContinue ||
	    verifyIdentityCapture(25, 146) != Result::kContinue || !_state.flag(76) || _identities.size() != 2)
		return Result::kInvalid;
	if (verifyWalkStep(64, 68, 11, false) != Result::kContinue ||
	    verifyWalkStep(68, 13, 4, false) != Result::kContinue ||
	    verifyWalkStep(68, 22, 25, false) != Result::kContinue ||
	    verifyWalkStep(64, 51, 26, false) != Result::kContinue ||
	    verifyDisguiseDrop(24) != Result::kContinue || _node != 26 || !_state.flag(144) ||
	    _state.flag(76) || _state.flag(44) != 25 || !_identityPortrait.getPixels())
		return Result::kInvalid;
	if (verifyWalkStep(64, 1004, 126, false) != Result::kContinue ||
	    verifyDisguiseDrop(25) != Result::kContinue || _node != 226 || _state.flag(77) ||
	    _state.flag(44) != -1 || !_identities.empty() || _identityPortrait.getPixels())
		return Result::kInvalid;
	debug("Journeyman 3 El Dorado disguise check: identities 24 and 25 used and removed, scene 12/1/226");
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::verifySecondReturn() {
	if (verifyWalkStep(64, 1006, 326, false) != Result::kContinue ||
	    verifyWalkStep(140, 0, 100, false) != Result::kContinue || _room->group != 2 || _room->key != 1 ||
	    _state.flag(118) != 2 || _state.flag(32) != -1 || !_state.flag(1096) || _inputLocks)
		return Result::kInvalid;
	const Node &arrival = *findNode(*_room, _node);
	if (tickPanorama(arrival, 13) != Result::kContinue || !_state.flag(1093) || !_state.flag(1094) ||
	    _state.flag(3) || _inputLocks || _node != 100 || _state.flag(118) != 2)
		return Result::kInvalid;
	debug("Journeyman 3 second return check: scene 2/1/100, Arthur debrief completed, return count 2");
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::verifyShangriLaArrival() {
	if (verifyTimePanelSelection(2) != Result::kContinue ||
	    _room->group != 13 || _room->key != 1 || _node != 2 || _pitch != 0 || _yaw != 310 ||
	    _lightning.minDelay != 8 || _lightning.maxDelay != 15 || _lightning.minStrength != 101 ||
	    _lightning.maxStrength != 112)
		return Result::kInvalid;
	const uint32 start = _system.getMillis();
	while (!_lightningStrength && _system.getMillis() - start < 15500 && !Engine::shouldQuit()) {
		present();
		_system.delayMillis(1000 / 30);
	}
	if (Engine::shouldQuit())
		return Result::kHalt;
	if (_lightningStrength < _lightning.minStrength || _lightningStrength > _lightning.maxStrength)
		return Result::kInvalid;
	debug("Journeyman 3 lightning check: authored highlight flash at 13/1/2");
	if (verifyWalkStep(86, 1002, 1, false) != Result::kContinue ||
	    verifyIdentityCapture(29, 150) != Result::kContinue ||
	    verifyIdentityCapture(30, 149) != Result::kContinue || !_state.flag(81) || _identities.size() != 2)
		return Result::kInvalid;
	debug("Journeyman 3 Shangri-La arrival check: selected slot 2, acquired identities 29 and 30, scene 13/1/1");
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::verifyShangriLaPassages() {
	if (verifyWalkStep(64, 1, 2, false) != Result::kContinue ||
	    verifyWalkStep(64, 8, 4, false) != Result::kContinue ||
	    verifyWalkStep(66, 151, 5, false) != Result::kContinue ||
	    verifyDisguiseDrop(29) != Result::kContinue || _node != 5 || !_state.flag(151) || _state.flag(81))
		return Result::kInvalid;
	if (tickPanorama(*findNode(*_room, _node), 14) != Result::kContinue || !_state.flag(3) ||
	    verifyWalkStep(89, 1001, 5, false) != Result::kContinue || !_state.flag(152) ||
	    verifyWalkStep(64, 14, 4, false) != Result::kContinue ||
	    verifyWalkStep(64, 9, 6, false) != Result::kContinue ||
	    verifyWalkStep(68, 17, 8, false) != Result::kContinue ||
	    verifyWalkStep(86, 1008, 9, false) != Result::kContinue ||
	    verifyWalkStep(66, 153, 11, false) != Result::kContinue ||
	    verifyDisguiseDrop(30) != Result::kContinue || _node != 11 || !_state.flag(153) || !_state.flag(82))
		return Result::kInvalid;
	if (verifyWalkStep(64, 29, 12, false) != Result::kContinue ||
	    verifyWalkStep(64, 30, 13, false) != Result::kContinue ||
	    verifyWalkStep(64, 31, 14, false) != Result::kContinue ||
	    verifyWalkStep(64, 1006, 15, false) != Result::kContinue)
		return Result::kInvalid;
	debug("Journeyman 3 Shangri-La passages check: identities 29 and 30 used, scene 13/1/15");
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::verifyThirdReturn() {
	if (verifyWalkStep(140, 0, 100, false) != Result::kContinue || _room->group != 2 || _room->key != 1 ||
	    _state.flag(118) != 3 || _state.flag(33) != -1 || !_state.flag(1086) ||
	    _state.flag(25) || _state.flag(26) || _inputLocks)
		return Result::kInvalid;
	const Node &arrival = *findNode(*_room, _node);
	if (tickPanorama(arrival, 15) != Result::kContinue || !_state.flag(1095) || !_state.flag(34) || _inputLocks ||
	    _node != 101 || _state.flag(31) != 21 || _state.flag(32) != 22 || _state.flag(33) != 23 ||
	    _pitch != 11 || _yaw != 180 || !_pictureEnabled)
		return Result::kInvalid;
	debug("Journeyman 3 third return check: scene 2/1/101, Arthur debrief and NIS 7 completed, return count 3");
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::verifyAtlantisRevisit() {
	if (verifyTimePanelSelection(0) != Result::kContinue ||
	    _room->group != 21 || _room->key != 3 || _node != 7 || _pitch != 0 || _yaw != 90)
		return Result::kInvalid;
	const AmbientTrack &waves = _ambientTracks[1];
	const Audio::Mixer *mixer = _system.getMixer();
	if (waves.key != 1010 || !mixer->isSoundHandleActive(waves.handle) ||
	    mixer->getChannelFaderL(waves.handle) != 255 || mixer->getChannelFaderR(waves.handle) != 237 ||
	    verifyWalkStep(64, 2, 8, false) != Result::kContinue)
		return Result::kInvalid;
	debug("Journeyman 3 directional ambience check: cue 1010, stereo gains 255 and 237");
	const Node &lookout = *findNode(*_room, _node);
	const Action *look = nullptr;
	for (const Interaction &interaction : lookout.interactions) {
		if (interaction.selector == -1 && !interaction.actions.empty() && interaction.actions.front().code() == 59) {
			look = &interaction.actions.front();
			break;
		}
	}
	if (!look || tickPanorama(lookout, 16) != Result::kContinue || _state.flag(209))
		return Result::kInvalid;
	Common::Point center;
	if (!pointAtSceneRect(look->words, center) ||
	    tickPanorama(lookout, 17) != Result::kContinue || !_state.flag(209))
		return Result::kInvalid;
	if (verifyWalkStep(64, 3, 6, false) != Result::kContinue ||
	    verifyWalkStep(64, 7, 2, false) != Result::kContinue ||
	    verifyIdentityCapture(1, 212) != Result::kContinue ||
	    verifyWalkStep(64, 113, 3, false) != Result::kContinue ||
	    verifyDisguiseDrop(1) != Result::kContinue || _node != 103 || _state.flag(53) || _state.flag(213) != 1)
		return Result::kInvalid;
	debug("Journeyman 3 Atlantis revisit check: lookout condition and identity 1 used, scene 21/3/103");
	if (verifyWalkStep(69, 14, 102, true) != Result::kContinue ||
	    verifyWalkStep(69, 15, 105, false) != Result::kContinue)
		return Result::kInvalid;
	debug("Journeyman 3 Atlantis walk check: stopped at 21/3/102 and continued to 21/3/105");
	return Result::kContinue;
}

GogRuntime::Result GogRuntime::verifyAtlantisHarbor() {
	if (verifyWalkStep(18, 210, 705, false) != Result::kContinue ||
	    verifyWalkStep(18, 210, 605, false) != Result::kContinue ||
	    verifyWalkStep(18, 210, 505, false) != Result::kContinue ||
	    verifyWalkStep(18, 210, 405, false) != Result::kContinue ||
	    verifyWalkStep(18, 210, 205, false) != Result::kContinue ||
	    verifyWalkStep(64, 24, 204, false) != Result::kContinue ||
	    verifyWalkStep(64, 1204, 10, false) != Result::kContinue ||
	    verifyWalkStep(68, 51, 12, false) != Result::kContinue ||
	    verifyWalkStep(64, 1012, 1, false) != Result::kContinue || _room->key != 2)
		return Result::kInvalid;
	if (verifyWalkStep(69, 1, 2, true) != Result::kContinue ||
	    verifyWalkStep(69, 2, 3, true) != Result::kContinue ||
	    verifyWalkStep(64, 38, 5, false) != Result::kContinue ||
	    verifyWalkStep(64, 4, 6, false) != Result::kContinue ||
	    verifyWalkStep(64, 44, 7, false) != Result::kContinue ||
	    verifyWalkStep(69, 5, 9, false) != Result::kContinue ||
	    verifyWalkStep(43, 7, 9, false) != Result::kContinue || !_state.flag(104))
		return Result::kInvalid;
	debug("Journeyman 3 Atlantis harbor check: original item 7 acquired in 21/2/9");
	return Result::kContinue;
}

Common::Error GogRuntime::verifySavedArtifactJourney(Engine &engine, int saveSlot) {
	if (saveSlot < 0)
		return Common::Error(Common::kReadingFailed, "The artifact journey requires a save slot");
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_unpacedNarrative = true;
	_unpacedRoute = true;
	const Common::Error restored = engine.loadGameState(saveSlot);
	if (restored.getCode() != Common::kNoError)
		return restored;
	const int delivered = _state.flag(119);
	if (_room->group != 2 || _room->key != 1 || _node != 101 || !_state.flag(245) ||
	    (delivered != 1 && (delivered != 2 || !_state.flag(229))))
		return Common::Error(Common::kReadingFailed, "The save is not at the hub after the first or second delivery");
	debug("Journeyman 3 continuous journey: restored the hub after %d artifact deliveries", delivered);
	if (delivered == 1) {
		const Common::Error atlantis = runAtlantisAfterFirstArtifact();
		if (atlantis.getCode() != Common::kNoError)
			return atlantis;
	}
	return runShangriLaFinalJourney();
}

Common::Error GogRuntime::runAtlantisAfterFirstArtifact() {
	if (verifyTimePanelSelection(0) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "Return to Atlantis after the first delivery");
	const Common::Error cityFerry = runAtlantisCityFerry();
	if (cityFerry.getCode() != Common::kNoError)
		return cityFerry;
	return runAtlantisIslandAndWaterways();
}

void GogRuntime::saveJourneyCheckpoint(Engine &engine, int slot, const char *description) {
	present();
	_atMenuPoll = true;
	const Common::Error written = engine.saveGameState(slot, description);
	_atMenuPoll = false;
	if (written.getCode() != Common::kNoError)
		warning("Journeyman 3 journey checkpoint %d: %s", slot, written.getDesc().c_str());
	else
		debug("Journeyman 3 journey checkpoint: saved artifact journey in slot %d", slot);
}

Common::Error GogRuntime::start(bool verifyPrefix, bool unpacedNarrative, Engine &engine, int saveSlot, bool verifyEnd,
                               bool playIntro, uint dialogueRoute) {
	_unpacedNarrative = unpacedNarrative;
	_unpacedRoute = verifyEnd;
	_dialogueRoute = dialogueRoute;
	_useConfiguredOptions = !verifyPrefix;
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_randomSeed = _timeOrigin;
	if (saveSlot >= 0) {
		const Common::Error restored = engine.loadGameState(saveSlot);
		return restored.getCode() == Common::kNoError ? runMenu(engine) : restored;
	}
	_state.setFlag(1, 1);
	_state.setFlag(29, playIntro);
	_state.setFlag(44, -1);

	const Result result = enter(1, 1, 1);
	if (result == Result::kHalt)
		return Common::kNoError;
	const int group = _room ? _room->group : 0;
	const int room = _room ? _room->key : 0;
	debug("Journeyman 3 startup: %u entries, scene %d/%d/%d, background %d, %u overlays, pending action %u",
	      _entered, group, room, _node, _backgroundKey, _overlays.size(), _unsupported);
	if (result == Result::kContinue && group == 2 && room == 1 && _node == 50) {
		if (!verifyPrefix)
			return runMenu(engine);
		const Node &menu = *findNode(*_room, _node);
		const Interaction *first = nullptr;
		for (const Interaction &interaction : menu.interactions)
			if (interaction.selector == 1 && interaction.spatialWords.size() == 5) {
				first = &interaction;
				break;
			}
		if (!first || _backgroundKey != 50 || _overlays.size() != 10 || _inputLocks != 0 ||
		    _ambientTracks[0].key != 1081 || !_system.getMixer()->isSoundHandleActive(_ambientTracks[0].handle))
			return Common::Error(Common::kReadingFailed, "Menu startup state");
		const int16 *rect = &first->spatialWords[0];
		_mouse = Common::Point((rect[0] + rect[2]) / 2, (rect[1] + rect[3]) / 2);
		if (hover(menu) != Result::kContinue || _state.flag(3) != 1 || hitTest(menu) != first)
			return Common::Error(Common::kReadingFailed, "Menu hover");
		present();
		const Result selection = dispatchInteraction(*first);
		debug("Journeyman 3 menu check: cue 1081, hover 3, scene %d/%d/%d, pending action %u",
		      _room->group, _room->key, _node, _unsupported);
		if (selection == Result::kContinue && _node == 1 && !_unsupported &&
		    _panorama.w == 1536 && _panorama.h == 768 && _overlays.size() == 4 &&
		    _lightCues.size() == 4 && _pitch == 20 && _yaw == 92 && _state.flag(30) == 1 &&
		    _inputLocks == 0 && _topPanel.w == kScreenWidth && _bottomPanel.w == kScreenWidth) {
			const Graphics::Surface *screen = _system.lockScreen();
			// Compare the backing panels outside the live controls and projectors.
			const int bottomFrameRow = 12;
			const bool composited = screen &&
				memcmp(screen->getBasePtr(0, 32), _topPanel.getBasePtr(0, 32), kScreenWidth * 2) == 0 &&
				memcmp(screen->getBasePtr(0, kViewportBottom + bottomFrameRow), _bottomPanel.getBasePtr(0, bottomFrameRow),
				       kScreenWidth * 2) == 0;
			if (screen)
				_system.unlockScreen();
			if (!composited)
				return Common::Error(Common::kReadingFailed, "Panorama panels");
			const Node &panorama = *findNode(*_room, _node);
			const Interaction *hotspot = nullptr;
			for (const Interaction &interaction : panorama.interactions) {
				if (interaction.spatialWords.size() == 5) {
					hotspot = &interaction;
					break;
				}
			}
			if (!hotspot)
				return Common::Error(Common::kReadingFailed, "Panorama hotspot missing");
			const int16 *bounds = &hotspot->spatialWords[0];
			const double u = (bounds[0] + bounds[2]) / 2.0;
			const double v = (bounds[1] + bounds[3]) / 2.0;
			const double previousYaw = _yaw;
			const double previousPitch = _pitch;
			panoramaProjection().aimAt(u, v, _pitch, _yaw);
			_mouse = Common::Point(_panoramaView.w / 2, _panoramaView.h / 2 + kViewportTop);
			const bool inside = hitTest(panorama) == hotspot;
			_yaw = previousYaw;
			_pitch = previousPitch;
			_mouse.y = kViewportTop - 1;
			if (!inside || hitTest(panorama))
				return Common::Error(Common::kReadingFailed, "Panorama hotspot");
			debug("Journeyman 3 interface check: original upper and lower panels, save flag, projected hotspot");
			const uint16 before = _panoramaView.getPixel(320, 140);
			_yaw += 180;
			presentPanorama();
			if (before == _panoramaView.getPixel(320, 140))
				return Common::Error(Common::kReadingFailed, "Panorama yaw");
			debug("Journeyman 3 panorama check: 1536x768, 640x280 viewport, 4 overlays, 4 light cues");
			_yaw -= 180;
			if (tickPanorama(panorama, 0) != Result::kContinue || _state.flag(3) != 1 ||
			    _state.flag(13) != 10 || _state.flag(43) != 0)
				return Common::Error(Common::kReadingFailed, "First panoramic movie and script state");
			if (unpacedNarrative) {
				for (uint32 second = 1; second <= 10; ++second) {
					if (tickPanorama(panorama, second) != Result::kContinue)
						return Common::Error(Common::kReadingFailed, "Panoramic script timer");
				}
				if (_state.flag(13) != 20)
					return Common::Error(Common::kReadingFailed, "Panoramic reminder script state");
				const Result pickup = verifyPanoramaPickup(panorama, *hotspot);
				if (pickup != Result::kContinue)
					return Common::Error(Common::kReadingFailed, "First panoramic pickup");
				if (verifyInventorySelection() != Result::kContinue)
					return Common::Error(Common::kReadingFailed, "Inventory selection");
				if (verifyFirstTimeJump(panorama) != Result::kContinue)
					return Common::Error(Common::kReadingFailed, "First scripted time jump");
				if (verifyArthurConversation() != Result::kContinue)
					return Common::Error(Common::kReadingFailed, Common::String::format(
					    "First conversation at %d/%d/%d, action %u", _room->group, _room->key, _node, _unsupported));
				if (verifyFirstIdentity() != Result::kContinue)
					return Common::Error(Common::kReadingFailed, Common::String::format(
					    "First identity at %d/%d/%d, action %u", _room->group, _room->key, _node, _unsupported));
				if (verifyFirstDisguiseUse() != Result::kContinue)
					return Common::Error(Common::kReadingFailed, Common::String::format(
					    "First disguise use at %d/%d/%d, action %u", _room->group, _room->key, _node, _unsupported));
				if (verifyCircularWalk() != Result::kContinue)
					return Common::Error(Common::kReadingFailed, Common::String::format(
					    "Circular walk at %d/%d/%d, action %u", _room->group, _room->key, _node, _unsupported));
				if (verifyFirstReturn() != Result::kContinue)
					return Common::Error(Common::kReadingFailed, Common::String::format(
					    "First return at %d/%d/%d, action %u", _room->group, _room->key, _node, _unsupported));
				if (verifyNextTimeDestination() != Result::kContinue)
					return Common::Error(Common::kReadingFailed, Common::String::format(
					    "Time destination selection at %d/%d/%d, action %u", _room->group, _room->key, _node, _unsupported));
				if (verifySecondIdentity() != Result::kContinue)
					return Common::Error(Common::kReadingFailed, Common::String::format(
					    "Second identity at %d/%d/%d, action %u", _room->group, _room->key, _node, _unsupported));
				if (verifyElDoradoDisguises() != Result::kContinue)
					return Common::Error(Common::kReadingFailed, Common::String::format(
					    "El Dorado disguises at %d/%d/%d, action %u", _room->group, _room->key, _node, _unsupported));
				if (verifySecondReturn() != Result::kContinue)
					return Common::Error(Common::kReadingFailed, Common::String::format(
					    "Second return at %d/%d/%d, action %u", _room->group, _room->key, _node, _unsupported));
				if (verifyShangriLaArrival() != Result::kContinue)
					return Common::Error(Common::kReadingFailed, Common::String::format(
					    "Shangri-La arrival at %d/%d/%d, action %u", _room->group, _room->key, _node, _unsupported));
				if (verifyShangriLaPassages() != Result::kContinue)
					return Common::Error(Common::kReadingFailed, Common::String::format(
					    "Shangri-La passages at %d/%d/%d, action %u", _room->group, _room->key, _node, _unsupported));
				if (verifyThirdReturn() != Result::kContinue)
					return Common::Error(Common::kReadingFailed, Common::String::format(
					    "Third return at %d/%d/%d, action %u", _room->group, _room->key, _node, _unsupported));
				if (verifyAtlantisRevisit() != Result::kContinue)
					return Common::Error(Common::kReadingFailed, Common::String::format(
					    "Atlantis revisit at %d/%d/%d, action %u", _room->group, _room->key, _node, _unsupported));
				if (verifyAtlantisHarbor() != Result::kContinue)
					return Common::Error(Common::kReadingFailed, Common::String::format(
					    "Atlantis harbor at %d/%d/%d, action %u", _room->group, _room->key, _node, _unsupported));
				const Common::Error ferry = runAtlantisFerry();
				if (ferry.getCode() != Common::kNoError)
					return ferry;
				debug("Journeyman 3 continuous journey: reached the Atlantis ferry destination from New Game");
				const Common::Error returnTrip = runAtlantisReturnTrip();
				if (returnTrip.getCode() != Common::kNoError)
					return returnTrip;
				debug("Journeyman 3 continuous journey: captured identity 8 from New Game");
				if (!verifyEnd)
					return Common::kNoError;
				const Common::Error artifact = runFirstArtifactAfterAtlantisExchange();
				if (artifact.getCode() != Common::kNoError)
					return artifact;
				debug("Journeyman 3 continuous journey: delivered the El Dorado artifact from New Game");
				saveJourneyCheckpoint(engine, 96, "After the El Dorado artifact");
				const Common::Error atlantis = runAtlantisAfterFirstArtifact();
				if (atlantis.getCode() != Common::kNoError)
					return atlantis;
				debug("Journeyman 3 continuous journey: delivered the Atlantis artifact from New Game");
				saveJourneyCheckpoint(engine, 97, "After the Atlantis artifact");
				const Common::Error finale = runShangriLaFinalJourney();
				if (finale.getCode() != Common::kNoError)
					return finale;
				debug("Journeyman 3 continuous journey: reached the credits from New Game");
				if (_dialogueRoute)
					debug("Journeyman 3 journey dialogue: route %u finished in %d/%d/%d with %d artifact deliveries",
					      _dialogueRoute, _room->group, _room->key, _node, _state.flag(119));
			}
			return Common::kNoError;
		}
	}
	return Common::Error(Common::kReadingFailed, Common::String::format(
	    "Early startup stopped at scene %d/%d/%d, action %u", group, room, _node, _unsupported));
}

} // namespace Journeyman3
