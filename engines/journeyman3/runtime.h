/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef JOURNEYMAN3_RUNTIME_H
#define JOURNEYMAN3_RUNTIME_H

#include "audio/mixer.h"
#include "common/error.h"
#include "common/fs.h"
#include "graphics/managed_surface.h"
#include "journeyman3/script.h"

class OSystem;

namespace Common {
struct Event;
}

namespace Journeyman3 {

class PanoramaProjection;
struct MoviePlayback;

class GogRuntime final : public ScriptState::Host {
public:
	GogRuntime(const Common::FSNode &root, OSystem &system, const Common::Array<Room> &rooms,
	           const Common::Array<SoundResource> &sounds, const Common::Array<NarrativeCue> &narrativeCues,
	           const Common::Array<TimePosition> &timePositions);
	~GogRuntime() override;

	Common::Error playLogoActions();
	Common::Error start(bool verifyPrefix, bool unpacedNarrative = false);

private:
	struct Overlay {
		Graphics::ManagedSurface image;
		Common::Point position;
		int16 condition;
		uint frames;
		uint frameRate;
	};

	struct LightCue {
		int16 x, y, brightness;
	};

	struct AmbientCue {
		int16 key;
		int16 volume;
	};

	struct AmbientTrack {
		Audio::SoundHandle handle;
		int16 key = 0;
		int startVolume = 0;
		int targetVolume = 0;
		uint32 startTime = 0;
		uint32 duration = 0;
	};

	using Result = ScriptState::ActionResult;

	Result enter(int16 group, int16 room, int16 node);
	Result executeHostAction(const Action &action, ScriptState &state) override;
	Result loadImage(const Action &action);
	Result collectItem(int16 item, bool showPickup);
	Common::String soundFilename(int16 key) const;
	bool playEffect(int16 key);
	Result showTimeBanner();
	Result jumpToTimeZone(int16 slot);
	Result playLogo(const Action &action);
	Result playNarrative(const Action &action);
	Result playMovieSegment(const Action &action);
	Result walkMovieSegments(const Action &action);
	Result alignForMovie(const MovieSegment &segment);
	Result enterMovieDestination(const MovieSegment &segment, uint index);
	Result playMovieRange(const Room &room, const MovieSegment &first,
	                      const MovieSegment &last, MoviePlayback &playback);
	Result setAmbience(int level, uint32 duration);
	Result selectAmbience(int16 key);
	void updateAmbience();
	Result dispatchRules(const Node &node);
	Result dispatchInteraction(const Interaction &interaction);
	Result hover(const Node &node);
	Result tickPanorama(const Node &node, uint32 second);
	Result handleInput(const Node &node, const Common::Event &event);
	Result verifyPanoramaPickup(const Node &node, const Interaction &hotspot);
	Result verifyFirstTimeJump(const Node &departure);
	const Interaction *hitTest(const Node &node);
	Common::Error runMenu();
	void trackInput(const Common::Event &event);
	bool waitForInputOrTime(uint32 millis, bool waitForMouseRelease);
	void present();
	void presentPanorama();
	PanoramaProjection panoramaProjection() const;
	bool loadInterfacePanels();

	const Common::FSNode _root;
	OSystem &_system;
	const Common::Array<Room> &_rooms;
	const Common::Array<SoundResource> &_sounds;
	const Common::Array<NarrativeCue> &_narrativeCues;
	Common::Array<TimePosition> _timePositions;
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
	uint32 _lastScriptSecond = 0;
	uint32 _randomSeed = 0;
	Common::Array<int16> _inventory;
	int16 _movieFallbackRoom = 0;
	Common::Array<int16> _movieFallbackNodes;
	Common::Array<Overlay> _overlays;
	Common::Array<LightCue> _lightCues;
	double _pitch = 0;
	double _yaw = 90;
	uint32 _panoramaStart = 0;
	uint32 _swayStart = 0;
	uint32 _swayPeriod = 0;
	double _swayAmplitude = 0;
	double _swayDirection = 0;
	Graphics::ManagedSurface _panorama;
	Graphics::ManagedSurface _panoramaView;
	Graphics::ManagedSurface _topPanel;
	Graphics::ManagedSurface _bottomPanel;
	Graphics::ManagedSurface _timeBanner;
	Common::Array<AmbientCue> _ambientPlan;
	AmbientTrack _ambientTracks[2];
	Common::Point _mouse;
	Audio::SoundHandle _effectSound;
	bool _mouseDown = false;
	bool _panning = false;
	bool _timePanelHeld = false;
	bool _pictureEnabled = true;
	bool _selectingAmbience = false;
	bool _unpacedNarrative = false;
	Graphics::ManagedSurface _background;
};

} // namespace Journeyman3

#endif
