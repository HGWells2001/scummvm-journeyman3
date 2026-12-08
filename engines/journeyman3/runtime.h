/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef JOURNEYMAN3_RUNTIME_H
#define JOURNEYMAN3_RUNTIME_H

#include "common/error.h"
#include "common/fs.h"
#include "graphics/managed_surface.h"
#include "journeyman3/script.h"

class OSystem;

namespace Journeyman3 {

class GogRuntime final : public ScriptState::Host {
public:
	GogRuntime(const Common::FSNode &root, OSystem &system, const Common::Array<Room> &rooms);
	~GogRuntime() override;

	Common::Error playLogoActions();
	Common::Error start(bool verifyPrefix);

private:
	struct Overlay {
		Graphics::ManagedSurface image;
		Common::Point position;
		int16 condition;
	};

	using Result = ScriptState::ActionResult;

	Result enter(int16 group, int16 room, int16 node);
	Result executeHostAction(const Action &action, ScriptState &state) override;
	Result loadImage(const Action &action);
	Result playLogo(const Action &action);
	void present();

	const Common::FSNode _root;
	OSystem &_system;
	const Common::Array<Room> &_rooms;
	ScriptState _state;
	const Room *_room = nullptr;
	int16 _node = 0;
	uint _depth = 0;
	uint _entered = 0;
	uint _unsupported = 0;
	int _inputLocks = 0;
	bool _previousCursorVisible;
	int16 _backgroundKey = 0;
	uint32 _timeOrigin = 0;
	uint32 _randomSeed = 0;
	Common::Array<int16> _inventory;
	Common::Array<Overlay> _overlays;
	Graphics::ManagedSurface _background;
};

} // namespace Journeyman3

#endif
