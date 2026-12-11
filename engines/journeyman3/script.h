/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef JOURNEYMAN3_SCRIPT_H
#define JOURNEYMAN3_SCRIPT_H

#include "common/array.h"
#include "common/rect.h"
#include "common/scummsys.h"
#include "common/str.h"

namespace Common {
class SeekableReadStream;
}

namespace Journeyman3 {

struct Action {
	uint16 header;
	int16 words[15];

	uint code() const { return header & 0xff; }
	uint arity() const { return (header >> 8) & 0xf; }
};

struct Rule {
	int16 condition;
	Common::Array<Action> actions;
};

struct Interaction {
	int16 selector;
	Common::Array<int16> spatialWords;
	Common::Array<Action> actions;
};

struct Node {
	Common::Array<int16> keys;
	Common::Array<Rule> rules;
	Common::Array<Interaction> interactions;
};

struct NodeRuleEntry {
	Common::Array<int16> keys;
	Common::Array<Rule> rules;
};

struct NarrativeCue {
	int16 movie;
	int16 bitmap;
	int16 start;
	int16 fadeIn;
	int16 hold;
	int16 fadeOut;
};

struct SoundResource {
	int16 key;
	Common::String stem;
	int16 stingerMin = 0;
	int16 stingerMax = 0;
	Common::Array<int16> stingerVariants;
};

struct MovieEndpoint {
	int16 room, node;
	int16 pitch, yaw;
};

struct MovieSegment {
	MovieEndpoint start;
	MovieEndpoint end;
	uint16 firstFrame, lastFrame;
	int16 viewVariant;
	int16 key;
};

struct WalkStopRule {
	int16 condition;
	Common::Array<int16> nodes;
	Common::Array<int16> items;
};

struct TimePosition {
	int16 group;
	int16 room;
	int16 node;
	float pitch;
	float yaw;
	int16 selectedItem;
};

struct ConversationClip {
	int16 key, firstFrame, lastFrame;
};

struct ConversationLabel {
	int16 key, firstFrame, lastFrame;
	Common::String text;
	int16 pickupItem;
	Common::Rect pickupBounds;
	Common::Array<byte> dropIdentities;
	bool itemDropControl;
};

struct ConversationOption {
	int16 condition, label, reply, nextMenu;
	Common::Array<Action> actions;
};

struct ConversationMenu {
	int16 key;
	Common::Array<ConversationOption> options;
};

struct ConversationRule {
	int16 condition, firstClip, repeatClip, revisitClip;
	Common::Array<int16> items;
	Common::Array<Action> actions;
	Common::Array<ConversationMenu> menus;
};

struct Conversation {
	int16 key;
	Common::String stem;
	Common::String voiceStem;
	int16 voiceKey;
	Common::Array<ConversationClip> clips;
	Common::Array<ConversationLabel> labels;
	Common::Array<ConversationRule> rules;
};

struct Room {
	int16 group;
	int16 key;
	int16 firstInventoryItem;
	int16 lastInventoryItem;
	char archiveTag[3];
	Common::String dialogueDirectory;
	Common::Array<Node> nodes;
	Common::Array<NodeRuleEntry> ambience;
	Common::Array<NodeRuleEntry> arthur;
	Common::Array<MovieSegment> movieSegments;
	Common::Array<WalkStopRule> walkStops;
	Common::Array<Conversation> conversations;
};

struct SoundPanPoint {
	int angle, left, right;
};

struct ArtifactTables {
	byte first[13], last[13];
	byte rotations[13][4];
};

struct CursorTables {
	enum { kCount = 28, kItemCount = 21 };
	byte hotspotX[kCount], hotspotY[kCount];
	byte itemStyle[kItemCount];
};

const Room *findRoom(const Common::Array<Room> &rooms, int16 group, int16 room);
const Node *findNode(const Room &room, int16 node);
bool testScriptInterpreter();
bool loadGogScripts(Common::SeekableReadStream &exe, Common::Array<Room> &rooms,
                    Common::Array<SoundResource> &sounds, Common::Array<NarrativeCue> &narrativeCues,
                    Common::Array<TimePosition> &timePositions, Common::Array<SoundPanPoint> &soundPan,
                    ArtifactTables &artifacts, CursorTables &cursors);

class ScriptState {
public:
	enum class Input { kCtrl, kAlt, kShift, kLeftMouse, kE };
	enum class ActionResult { kContinue, kReturn, kUnsupported, kInvalid, kHalt };

	class Host {
	public:
		virtual ~Host() = default;
		virtual ActionResult executeHostAction(const Action &action, ScriptState &state) = 0;
	};

	void setInput(Input input, bool pressed);
	void setCombinedState(byte first, uint16 second);
	bool testCondition(int16 word, bool &result);
	ActionResult execute(const Action &action, Host *host = nullptr);
	ActionResult runRules(const Common::Array<Rule> &rules, uint &failedOpcode, Host *host = nullptr);
	ActionResult runActions(const Common::Array<Action> &actions, uint &failedOpcode, Host *host = nullptr);
	void setFlag(uint index, int16 value);
	int16 flag(uint index) const;

private:
	byte _flags[2048] = {};
	bool _inputs[5] = {};
	byte _combinedState = 0;
};

} // namespace Journeyman3

#endif
