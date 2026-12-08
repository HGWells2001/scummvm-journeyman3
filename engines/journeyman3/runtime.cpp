/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "journeyman3/runtime.h"
#include "audio/mixer.h"
#include "common/file.h"
#include "common/ptr.h"
#include "common/system.h"
#include "common/textconsole.h"
#include "engines/util.h"
#include "graphics/cursorman.h"
#include "image/jpeg.h"
#include "journeyman3/archive.h"
#include "journeyman3/media.h"

namespace Journeyman3 {

namespace {

const int kScreenWidth = 640;
const int kScreenHeight = 480;

void initGameScreen() {
	const Graphics::PixelFormat format(2, 5, 6, 5, 0, 11, 5, 0, 0);
	initGraphics(kScreenWidth, kScreenHeight, &format);
}

} // namespace

GogRuntime::GogRuntime(const Common::FSNode &root, OSystem &system, const Common::Array<Room> &rooms)
	: _root(root), _system(system), _rooms(rooms), _previousCursorVisible(CursorMan.isVisible()) {}

GogRuntime::~GogRuntime() {
	CursorMan.showMouse(_previousCursorVisible);
}

GogRuntime::Result GogRuntime::enter(int16 group, int16 room, int16 node) {
	if (_depth >= 64)
		return Result::kInvalid;
	const Room *destination = findRoom(_rooms, group, room);
	const Node *entry = destination ? findNode(*destination, node) : nullptr;
	if (!entry)
		return Result::kInvalid;

	_room = destination;
	_node = node;
	_state.setFlag(22, 100);
	_state.setFlag(23, 1);
	_state.setFlag(40, 0);
	_state.setFlag(46, 0);
	_state.setFlag(49, group);
	_state.setFlag(50, node < 128 ? node : 0);
	_state.setFlag(51, room);
	++_entered;
	++_depth;
	uint unsupported = 0;
	const Result result = _state.runEntryRules(*entry, unsupported, this);
	--_depth;
	if (result == Result::kUnsupported && !_unsupported)
		_unsupported = unsupported;
	return result;
}

GogRuntime::Result GogRuntime::executeHostAction(const Action &action, ScriptState &state) {
	const uint code = action.code();
	const int16 a = action.words[0], b = action.words[1], c = action.words[2];
	switch (code) {
	case 4:
	case 10:
		return loadImage(action);
	case 33: {
		if (action.arity() != 3 || a <= 0 || a >= 2048 || c < b)
			return Result::kInvalid;
		const uint32 elapsed = _system.getMillis() - _timeOrigin;
		const uint32 ticks = uint64(elapsed) * 30 / 1000;
		_randomSeed = _randomSeed * 1664525u + 1013904223u + (ticks & 127);
		state.setFlag(a, b + (_randomSeed & 0x7fff) % (int(c) - b + 1));
		return Result::kContinue;
	}
	case 42:
		if (action.arity() != 1 || a < 0 || a + 97 >= 2048 || _inventory.size() >= 21)
			return Result::kInvalid;
		for (int16 item : _inventory)
			if (item == a)
				return Result::kInvalid;
		_inventory.push_back(a);
		state.setFlag(a + 97, 1);
		return Result::kContinue;
	case 74:
	case 76: {
		if (!_room || action.arity() != (code == 74 ? 1u : 3u))
			return Result::kInvalid;
		const int16 group = code == 76 && a ? a : _room->group;
		const int16 room = code == 76 && b ? b : _room->key;
		const int16 node = code == 76 ? c : a;
		if (node < 0)
			return Result::kUnsupported;
		return enter(group, room, node ? node : _node);
	}
	case 132:
		if (action.arity())
			return Result::kInvalid;
		_system.getMixer()->stopID(5);
		return Result::kContinue;
	case 142:
		if (action.arity() != 1 || a != 0)
			return Result::kUnsupported;
		_system.fillScreen(_system.getScreenFormat().RGBToColor(0, 0, 0));
		_system.updateScreen();
		return Result::kContinue;
	case 151:
	case 152:
		if (action.arity())
			return Result::kInvalid;
		_inputLocks += code == 151 ? 1 : -1;
		CursorMan.showMouse(_inputLocks <= 0);
		return Result::kContinue;
	case 160:
	case 161:
		return playLogo(action);
	default:
		return Result::kUnsupported;
	}
}

GogRuntime::Result GogRuntime::loadImage(const Action &action) {
	const bool background = action.code() == 4;
	if (!_room || action.arity() != (background ? 1u : 2u) || (!background && _overlays.size() >= 20))
		return Result::kInvalid;

	Common::File file;
	ImageArchive archive;
	if (!file.open(gogNodeArchive(_root, _room->archiveTag)) || !archive.readIndex(file, ImageKind::kJpeg))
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
	if (background) {
		if (surface.w != kScreenWidth || surface.h != kScreenHeight)
			return Result::kUnsupported;
		_background.create(surface.w, surface.h, format);
		_background.blitFrom(surface);
		_backgroundKey = action.words[0];
	} else {
		Overlay overlay;
		overlay.image.create(surface.w, surface.h, format);
		overlay.image.blitFrom(surface);
		overlay.position = Common::Point(image->x, image->y);
		overlay.condition = action.words[1];
		_overlays.push_back(Common::move(overlay));
	}
	present();
	return Result::kContinue;
}

void GogRuntime::present() {
	if (!_background.getPixels())
		return;
	Graphics::ManagedSurface buffer;
	buffer.copyFrom(_background);
	for (const Overlay &overlay : _overlays) {
		bool enabled;
		if (_state.testCondition(overlay.condition, enabled) && enabled)
			buffer.blitFrom(overlay.image, overlay.position);
	}
	_system.copyRectToScreen(buffer.getPixels(), buffer.pitch, 0, 0, buffer.w, buffer.h);
	_system.updateScreen();
}

GogRuntime::Result GogRuntime::playLogo(const Action &action) {
	if (action.arity())
		return Result::kInvalid;
	const uint opcode = action.code();
	const char *name = opcode == 160 ? "RedOrb.mov" : "Presto.mov";
	MoviePlayback playback;
	const auto directory = _root.getChild("data").getChild("QT");
	const Common::Error error = playMovie(directory.getChild(name), _system, playback);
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

Common::Error GogRuntime::start(bool verifyPrefix) {
	initGameScreen();
	_timeOrigin = _system.getMillis();
	_randomSeed = _timeOrigin;
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);

	const Result result = enter(1, 1, 1);
	if (result == Result::kHalt)
		return Common::kNoError;
	const int group = _room ? _room->group : 0;
	const int room = _room ? _room->key : 0;
	debug("Journeyman 3 startup: %u entries, scene %d/%d/%d, background %d, %u overlays, pending action %u",
	      _entered, group, room, _node, _backgroundKey, _overlays.size(), _unsupported);
	if (verifyPrefix && result == Result::kUnsupported && group == 2 && room == 1 && _node == 50 &&
	    _backgroundKey == 50 && _overlays.size() == 10 && _unsupported == 141)
		return Common::kNoError;
	return Common::Error(Common::kReadingFailed, Common::String::format(
	    "Early startup stopped at scene %d/%d/%d, action %u", group, room, _node, _unsupported));
}

} // namespace Journeyman3
