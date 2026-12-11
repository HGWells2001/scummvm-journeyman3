/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "journeyman3/script.h"
#include "common/endian.h"
#include "common/md5.h"
#include "common/stream.h"
#include "common/util.h"

namespace Journeyman3 {

namespace {

struct DataSection {
	const byte *bytes;
	uint32 base;
	uint32 size;

	const byte *at(uint32 address, uint32 length) const {
		if (address < base || address - base > size || length > size - (address - base))
			return nullptr;
		return bytes + (address - base);
	}
};

class WordStream {
public:
	WordStream(const DataSection &data, uint32 start) : _data(data), address(start) {}

	bool take(int16 &word) {
		const byte *p = _data.at(address, 2);
		if (!p)
			return false;
		word = READ_LE_INT16(p);
		address += 2;
		return true;
	}

private:
	const DataSection &_data;

public:
	uint32 address;
};

bool readActions(WordStream &stream, Common::Array<Action> &actions) {
	for (;;) {
		int16 header;
		if (!stream.take(header))
			return false;
		if (!header)
			return true;
		Action action = {};
		action.header = header;
		for (uint i = 0; i < action.arity(); ++i)
			if (!stream.take(action.words[i]))
				return false;
		actions.push_back(action);
	}
}

bool readRules(WordStream &stream, Common::Array<Rule> &rules) {
	for (;;) {
		Rule rule;
		if (!stream.take(rule.condition))
			return false;
		if (!rule.condition)
			return true;
		if (!readActions(stream, rule.actions))
			return false;
		rules.push_back(Common::move(rule));
	}
}

bool readInteractions(WordStream &stream, Node &node) {
	for (;;) {
		Interaction interaction;
		if (!stream.take(interaction.selector))
			return false;
		if (!interaction.selector)
			return true;
		if (interaction.selector != -1) {
			int16 spatial[4];
			do {
				for (int16 &word : spatial) {
					if (!stream.take(word))
						return false;
					interaction.spatialWords.push_back(word);
				}
			} while (spatial[1] > 1000);
			int16 trailing;
			if (!stream.take(trailing))
				return false;
			interaction.spatialWords.push_back(trailing);
		}
		if (!readActions(stream, interaction.actions))
			return false;
		node.interactions.push_back(Common::move(interaction));
	}
}

bool readKeys(WordStream &stream, int16 key, Common::Array<int16> &keys) {
	if (key < -30 || key > 0) {
		keys.push_back(key);
		return true;
	}
	for (int i = 0; i < -key; ++i) {
		int16 member;
		if (!stream.take(member))
			return false;
		keys.push_back(member);
	}
	return true;
}

bool readNodeRuleEntries(WordStream &stream, Common::Array<NodeRuleEntry> &entries) {
	for (;;) {
		int16 key;
		if (!stream.take(key))
			return false;
		if (!key)
			return true;
		NodeRuleEntry entry;
		if (!readKeys(stream, key, entry.keys) || !readRules(stream, entry.rules))
			return false;
		entries.push_back(Common::move(entry));
	}
}

bool readMovieSegments(const DataSection &data, uint32 address, Room &room) {
	while (address) {
		const byte *record = data.at(address, 24);
		if (!record)
			return false;
		if (!READ_LE_INT16(record))
			return true;
		const MovieSegment segment = {
			{READ_LE_INT16(record), READ_LE_INT16(record + 2), READ_LE_INT16(record + 4), READ_LE_INT16(record + 6)},
			{READ_LE_INT16(record + 8), READ_LE_INT16(record + 10), READ_LE_INT16(record + 12), READ_LE_INT16(record + 14)},
			READ_LE_UINT16(record + 16), READ_LE_UINT16(record + 18),
			READ_LE_INT16(record + 20), READ_LE_INT16(record + 22)};
		if (segment.key <= 0 || segment.lastFrame < segment.firstFrame)
			return false;
		room.movieSegments.push_back(segment);
		address += 24;
	}
	return true;
}

bool readTerminatedWords(WordStream &stream, Common::Array<int16> &words) {
	int16 value;
	while (stream.take(value)) {
		if (!value)
			return true;
		words.push_back(value);
	}
	return false;
}

bool readWalkStops(const DataSection &data, uint32 address, Room &room) {
	while (address) {
		const byte *header = data.at(address, 2);
		if (!header)
			return false;
		if (!READ_LE_INT16(header))
			return true;
		const byte *field = data.at(address + 24, 4);
		if (!field)
			return false;
		const uint32 pointer = READ_LE_UINT32(field);
		if (pointer) {
			WordStream stream(data, pointer);
			WalkStopRule rule;
			if (!stream.take(rule.condition) || !rule.condition ||
			    !readTerminatedWords(stream, rule.nodes) || !readTerminatedWords(stream, rule.items))
				return false;
			room.walkStops.push_back(Common::move(rule));
		}
		address += 28;
	}
	return true;
}

bool readConversationRules(WordStream &stream, Common::Array<ConversationRule> &rules) {
	for (;;) {
		ConversationRule rule{};
		if (!stream.take(rule.condition))
			return false;
		if (!rule.condition)
			return true;
		if (rule.condition == -1) {
			if (!readActions(stream, rule.actions))
				return false;
			rules.push_back(Common::move(rule));
			continue;
		}

		int16 header;
		if (!stream.take(header))
			return false;
		const uint itemCount = uint16(header) >> 12;
		const uint wordCount = (uint16(header) >> 8) & 15;
		if (!itemCount || (wordCount != itemCount + 2 && wordCount != itemCount + 3))
			return false;
		rule.items.push_back(header & 255);
		for (uint i = 1; i < itemCount; ++i) {
			int16 item;
			if (!stream.take(item))
				return false;
			rule.items.push_back(item);
		}
		if (!stream.take(rule.firstClip) || !stream.take(rule.repeatClip) ||
		    (wordCount == itemCount + 3 && !stream.take(rule.revisitClip)) || !readActions(stream, rule.actions))
			return false;

		int16 menuCount;
		if (!stream.take(menuCount) || menuCount < 0 || menuCount > 32)
			return false;
		for (int i = 0; i < menuCount; ++i) {
			ConversationMenu menu{};
			if (!stream.take(menu.key) || menu.key <= 0)
				return false;
			for (;;) {
				ConversationOption option{};
				if (!stream.take(option.condition))
					return false;
				if (!option.condition)
					break;
				if (!stream.take(option.label) || !stream.take(option.reply) || !stream.take(option.nextMenu) ||
				    !readActions(stream, option.actions))
					return false;
				menu.options.push_back(Common::move(option));
			}
			rule.menus.push_back(Common::move(menu));
		}
		rules.push_back(Common::move(rule));
	}
}

bool readConversationClips(WordStream &stream, Common::Array<ConversationClip> &clips) {
	for (;;) {
		ConversationClip clip{};
		if (!stream.take(clip.key))
			return false;
		if (!clip.key)
			return true;
		if (!stream.take(clip.firstFrame) || !stream.take(clip.lastFrame))
			return false;
		clips.push_back(clip);
	}
}

bool readConversationLabels(const DataSection &data, uint32 address, Conversation &conversation) {
	for (;; address += 12) {
		const byte *record = data.at(address, 12);
		if (!record)
			return false;
		const int16 key = READ_LE_INT16(record);
		if (!key)
			return true;
		const uint32 text = READ_LE_UINT32(record + 8);
		if (key == -1)
			conversation.voiceKey = READ_LE_INT16(record + 2);
		if (key == -2) {
			for (uint i = 0; i < 10; ++i) {
				const byte *ch = data.at(text + i, 1);
				if (!ch)
					return false;
				if (!*ch)
					break;
				conversation.voiceStem += char(*ch);
			}
		}
		if (key < 0 || !text)
			continue;
		ConversationLabel label{};
		label.key = key;
		label.firstFrame = READ_LE_INT16(record + 2);
		label.lastFrame = READ_LE_INT16(record + 4);
		label.pickupItem = -1;
		const byte *first = data.at(text, 1);
		if (!first)
			return false;
		if (*first == 1 || *first == 2) {
			label.itemDropControl = *first == 2;
			if (*first == 1) {
				for (uint index = 1; index <= 45; ++index) {
					const byte *identity = data.at(text + index, 1);
					if (!identity || *identity >= 45 || (index == 45 && *identity))
						return false;
					if (!*identity)
						break;
					label.dropIdentities.push_back(*identity);
				}
				if (label.dropIdentities.empty())
					return false;
			}
			conversation.labels.push_back(Common::move(label));
			continue;
		}
		if (*first == 3) {
			const byte *pickup = data.at(text, 10);
			if (!pickup || pickup[1] > 20)
				return false;
			const int16 left = READ_LE_INT16(pickup + 2), top = READ_LE_INT16(pickup + 4);
			const int16 right = READ_LE_INT16(pickup + 6), bottom = READ_LE_INT16(pickup + 8);
			if (left >= right || top >= bottom)
				return false;
			label.pickupItem = pickup[1];
			label.pickupBounds = Common::Rect(left, top, right, bottom);
			conversation.labels.push_back(Common::move(label));
			continue;
		}
		for (uint i = 0; i < 256; ++i) {
			const byte *ch = data.at(text + i, 1);
			if (!ch || (i == 255 && *ch))
				return false;
			if (!*ch)
				break;
			label.text += char(*ch);
		}
		conversation.labels.push_back(Common::move(label));
	}
}

bool readConversations(const DataSection &data, uint32 address, Room &room) {
	while (address) {
		const byte *record = data.at(address, 28);
		if (!record)
			return false;
		const int16 key = READ_LE_INT16(record);
		if (!key)
			return true;
		Conversation conversation{};
		conversation.key = key;
		for (uint i = 2; i < 12 && record[i]; ++i) {
			const byte ch = record[i];
			if (!((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')))
				return false;
			conversation.stem += char(ch);
		}
		const uint32 clipsAddress = READ_LE_UINT32(record + 12);
		const uint32 labelsAddress = READ_LE_UINT32(record + 16);
		const uint32 rulesAddress = READ_LE_UINT32(record + 20);
		WordStream clips(data, clipsAddress), rules(data, rulesAddress);
		if (key < 0 || conversation.stem.empty() || !readConversationClips(clips, conversation.clips) ||
		    !readConversationLabels(data, labelsAddress, conversation) || !readConversationRules(rules, conversation.rules))
			return false;
		room.conversations.push_back(Common::move(conversation));
		address += 28;
	}
	return true;
}

bool readNarrativeCues(const DataSection &data, Common::Array<NarrativeCue> &cues) {
	for (uint32 address = 0x44e520;; address += 12) {
		const byte *record = data.at(address, 12);
		if (!record)
			return false;
		const NarrativeCue cue = {READ_LE_INT16(record), READ_LE_INT16(record + 2),
			READ_LE_INT16(record + 4), READ_LE_INT16(record + 6),
			READ_LE_INT16(record + 8), READ_LE_INT16(record + 10)};
		if (!cue.movie)
			return true;
		if (cue.movie < 0 || cue.bitmap < 1 || cue.start < 0 || cue.fadeIn < 1 || cue.hold < 0 || cue.fadeOut < 1)
			return false;
		cues.push_back(cue);
	}
}

bool readSounds(const DataSection &data, Common::Array<SoundResource> &loaded) {
	for (uint32 address = 0x44c5f8;; address += 10) {
		const byte *record = data.at(address, 10);
		if (!record)
			return false;
		SoundResource sound;
		sound.key = READ_LE_INT16(record);
		if (!sound.key)
			return true;
		for (uint i = 2; i < 10 && record[i]; ++i) {
			const byte ch = record[i];
			if (!((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
			      (ch >= '0' && ch <= '9') || ch == '_'))
				return false;
			sound.stem += char(ch);
		}
		if (sound.stem.empty())
			return false;
		loaded.push_back(Common::move(sound));
	}
}

bool readStingers(const DataSection &data, Common::Array<SoundResource> &sounds) {
	WordStream stream(data, 0x44e448);
	int16 key;
	while (stream.take(key)) {
		if (!key)
			return true;
		SoundResource *resource = nullptr;
		for (SoundResource &sound : sounds)
			if (sound.key == key) {
				resource = &sound;
				break;
			}
		if (!resource || !resource->stingerVariants.empty() || !stream.take(resource->stingerMin) ||
		    !stream.take(resource->stingerMax) || resource->stingerMin <= 0 || resource->stingerMax < resource->stingerMin ||
		    !readTerminatedWords(stream, resource->stingerVariants) || resource->stingerVariants.empty())
			return false;
		for (int16 duration : resource->stingerVariants)
			if (duration < 0)
				return false;
	}
	return false;
}

bool readNodes(WordStream &stream, Room &room) {
	for (;;) {
		int16 key;
		if (!stream.take(key))
			return false;
		if (!key)
			return true;
		Node node;
		if (!readKeys(stream, key, node.keys) || !readRules(stream, node.rules) || !readInteractions(stream, node))
			return false;
		room.nodes.push_back(Common::move(node));
	}
}

} // namespace

bool loadGogScripts(Common::SeekableReadStream &exe, Common::Array<Room> &rooms,
                    Common::Array<SoundResource> &sounds, Common::Array<NarrativeCue> &narrativeCues,
                    Common::Array<TimePosition> &timePositions, Common::Array<SoundPanPoint> &soundPan,
                    ArtifactTables &artifacts, CursorTables &cursors) {
	if (exe.size() != 443904 || !exe.seek(0) ||
	    Common::computeStreamMD5AsString(exe) != "0a16615d63426eaa3efc31743259e293" || !exe.seek(0))
		return false;

	Common::Array<byte> contents(exe.size());
	if (exe.read((&contents[0]), contents.size()) != contents.size())
		return false;

	const byte *pe = (&contents[0]) + READ_LE_UINT32((&contents[0]) + 0x3c);
	const byte *sections = pe + 24 + READ_LE_UINT16(pe + 20);
	DataSection data = {nullptr, 0, 0};
	for (uint i = 0; i < READ_LE_UINT16(pe + 6); ++i) {
		const byte *section = sections + i * 40;
		if (memcmp(section, ".data\0\0\0", 8) == 0) {
			data.bytes = (&contents[0]) + READ_LE_UINT32(section + 20);
			data.base = READ_LE_UINT32(pe + 52) + READ_LE_UINT32(section + 12);
			data.size = MIN(READ_LE_UINT32(section + 8), READ_LE_UINT32(section + 16));
			break;
		}
	}
	if (!data.bytes)
		return false;
	const byte *first = data.at(0x44179f, sizeof(artifacts.first));
	const byte *last = data.at(0x4417af, sizeof(artifacts.last));
	const byte *rotations = data.at(0x445a94, sizeof(artifacts.rotations));
	if (!first || !last || !rotations)
		return false;
	memcpy(artifacts.first, first, sizeof(artifacts.first));
	memcpy(artifacts.last, last, sizeof(artifacts.last));
	memcpy(artifacts.rotations, rotations, sizeof(artifacts.rotations));

	const byte *hotspotX = data.at(0x453c88, 2 * CursorTables::kCount);
	const byte *hotspotY = data.at(0x453cc0, 2 * CursorTables::kCount);
	const byte *itemStyle = data.at(0x4458a0, CursorTables::kItemCount);
	if (!hotspotX || !hotspotY || !itemStyle)
		return false;
	for (uint i = 0; i < CursorTables::kCount; ++i) {
		const uint x = READ_LE_UINT16(hotspotX + 2 * i);
		const uint y = READ_LE_UINT16(hotspotY + 2 * i);
		if (x >= 32 || y >= 32)
			return false;
		cursors.hotspotX[i] = x;
		cursors.hotspotY[i] = y;
	}
	for (uint i = 0; i < CursorTables::kItemCount; ++i) {
		if (itemStyle[i] > 2)
			return false;
		cursors.itemStyle[i] = itemStyle[i];
	}

	Common::Array<SoundPanPoint> loadedPan;
	for (uint i = 0; i < 5; ++i) {
		const byte *record = data.at(0x456e28 + i * 12, 12);
		if (!record)
			return false;
		const SoundPanPoint point{READ_LE_INT32(record), READ_LE_INT32(record + 4), READ_LE_INT32(record + 8)};
		if ((i && point.angle <= loadedPan.back().angle) || point.left < 0 || point.left > 100 ||
		    point.right < 0 || point.right > 100)
			return false;
		loadedPan.push_back(point);
	}
	if (loadedPan.front().angle != -180 || loadedPan.back().angle != 180)
		return false;

	Common::Array<SoundResource> loadedSounds;
	Common::Array<NarrativeCue> loadedCues;
	if (!readSounds(data, loadedSounds) || !readStingers(data, loadedSounds) || !readNarrativeCues(data, loadedCues))
		return false;
	Common::Array<Room> loaded;
	Common::Array<TimePosition> positions;
	struct Span { uint32 begin, end; };
	Common::Array<Span> spans;
	for (uint row = 0; row < 9; ++row) {
		const byte *outer = data.at(0x44c4a0 + row * 36, 32);
		if (!outer)
			return false;
		const int16 group = READ_LE_INT16(outer);
		const int inventoryEra = group == 2 || group == 3 ? 3 : (group - 1) % 10;
		const byte *firstItem = data.at(0x45cdf8 + inventoryEra * 2, 2);
		const byte *lastItem = data.at(0x45ce00 + inventoryEra * 2, 2);
		if (!firstItem || !lastItem)
			return false;
		const int firstInventoryItem = READ_LE_INT16(firstItem) - 97;
		const int lastInventoryItem = READ_LE_INT16(lastItem) - 97;
		if (firstInventoryItem <= 0 || lastInventoryItem > 20 || firstInventoryItem > lastInventoryItem)
			return false;
		positions.push_back(TimePosition{group, READ_LE_INT16(outer + 16), READ_LE_INT16(outer + 18),
			READ_LE_FLOAT32(outer + 20), READ_LE_FLOAT32(outer + 24), READ_LE_INT16(outer + 28)});
		const int16 disc = READ_LE_INT16(outer + 2);
		if (disc < 0 || disc > 4)
			return false;
		Common::String dialogueDirectory;
		if (disc) {
			const byte *entry = data.at(0x44c5e4 + 4 * disc, 4);
			const byte *name = entry ? data.at(READ_LE_UINT32(entry), 9) : nullptr;
			if (!name || name[8] != 0 || memcmp(name + 1, "_sounds", 7) != 0)
				return false;
			dialogueDirectory = reinterpret_cast<const char *>(name);
		}
		const int16 count = READ_LE_INT16(outer + 4);
		const byte *pointers = count >= 0 ? data.at(READ_LE_UINT32(outer + 8), count * 4) : nullptr;
		if (!pointers)
			return false;
		for (int i = 0; i < count; ++i) {
			const byte *record = data.at(READ_LE_UINT32(pointers + i * 4), 24);
			if (!record)
				return false;
			const uint32 start = READ_LE_UINT32(record + 4);
			WordStream stream(data, start);
			Room room;
			room.group = group;
			room.firstInventoryItem = firstInventoryItem;
			room.lastInventoryItem = lastInventoryItem;
			room.dialogueDirectory = dialogueDirectory;
			room.key = READ_LE_INT16(record);
			room.archiveTag[0] = record[2];
			room.archiveTag[1] = record[3];
			room.archiveTag[2] = 0;
			if (room.archiveTag[0] < 'A' || room.archiveTag[0] > 'Z' ||
			    room.archiveTag[1] < 'A' || room.archiveTag[1] > 'Z')
				return false;
			const uint32 conversations = READ_LE_UINT32(record + 16);
			if (!readNodes(stream, room) || !readMovieSegments(data, READ_LE_UINT32(record + 12), room) ||
			    !readWalkStops(data, conversations, room) || !readConversations(data, conversations, room))
				return false;
			const uint32 ambient = READ_LE_UINT32(record + 8);
			if (ambient) {
				WordStream ambientStream(data, ambient);
				if (!readNodeRuleEntries(ambientStream, room.ambience))
					return false;
			}
			const uint32 arthur = READ_LE_UINT32(record + 20);
			if (arthur) {
				WordStream arthurStream(data, arthur);
				if (!readNodeRuleEntries(arthurStream, room.arthur))
					return false;
			}
			for (const Span &existing : spans)
				if (start < existing.end && existing.begin < stream.address &&
				    (start != existing.begin || stream.address != existing.end))
					return false;
			spans.push_back(Span{start, stream.address});
			loaded.push_back(Common::move(room));
		}
	}
	rooms.swap(loaded);
	sounds.swap(loadedSounds);
	narrativeCues.swap(loadedCues);
	timePositions.swap(positions);
	soundPan.swap(loadedPan);
	return true;
}

const Room *findRoom(const Common::Array<Room> &rooms, int16 group, int16 room) {
	for (const Room &entry : rooms)
		if (entry.group == group && entry.key == room)
			return &entry;
	return nullptr;
}

const Node *findNode(const Room &room, int16 node) {
	for (const Node &entry : room.nodes)
		for (int16 key : entry.keys)
			if (key == node)
				return &entry;
	return nullptr;
}

void ScriptState::setInput(Input input, bool pressed) {
	_inputs[static_cast<uint>(input)] = pressed;
}

void ScriptState::setCombinedState(byte first, uint16 second) {
	_combinedState = first | second;
}

int16 ScriptState::flag(uint index) const {
	assert(index < ARRAYSIZE(_flags));
	const byte value = _flags[index];
	return value < 128 ? value : int16(value) - 256;
}

bool ScriptState::testCondition(int16 word, bool &result) {
	if (!word)
		return false;
	const uint magnitude = word < 0 ? -int(word) : word;
	const uint index = magnitude & 0x7ff;
	if (index >= 17 && index <= 21)
		_flags[index] = _inputs[index - 17];
	else if (index == 27)
		_flags[index] = _combinedState;
	const uint comparison = (magnitude & 0x7fff) >> 11;
	const int16 value = flag(index);
	const bool matches = comparison ? value == int(comparison) - 1 : value != 0;
	result = matches != (word < 0);
	return true;
}

namespace {

bool validFlag(int index) {
	return index >= 0 && index < 2048;
}

bool validWriteFlag(int index) {
	return index > 0 && validFlag(index);
}

} // namespace

void ScriptState::setFlag(uint index, int16 value) {
	assert(index < ARRAYSIZE(_flags));
	_flags[index] = value;
}

ScriptState::ActionResult ScriptState::execute(const Action &action, Host *host) {
	const uint code = action.code();
	if (code == 18 || code == 19) {
		const int index = action.words[0];
		if (action.arity() != 1 || !validWriteFlag(index))
			return ActionResult::kInvalid;
		if ((code == 18 && (index == 30 || (index == 34 && !flag(34)))) || (code == 19 && index == 43))
			return host ? host->executeHostAction(action, *this) : ActionResult::kUnsupported;
		setFlag(index, code == 18);
		return ActionResult::kContinue;
	}

	if (code < 20 || (code > 31 && code != 34 && (code < 45 || code > 53)))
		return host ? host->executeHostAction(action, *this) : ActionResult::kUnsupported;

	const int a = action.words[0], b = action.words[1], c = action.words[2];
	const uint expected = code == 31 ? 3 :
	                      (code == 21 || code == 27 || code == 29 || code == 34 || code == 45) ? 1 : 2;
	if (action.arity() != expected)
		return ActionResult::kInvalid;

	if (code >= 45 && code <= 47) {
		bool first;
		if (!testCondition(a, first))
			return ActionResult::kInvalid;
		if (code == 45 || (code == 46 && !first) || (code == 47 && first))
			return first ? ActionResult::kContinue : ActionResult::kReturn;
		bool second;
		if (!testCondition(b, second))
			return ActionResult::kInvalid;
		return second ? ActionResult::kContinue : ActionResult::kReturn;
	}

	if (code >= 48) {
		if (!validFlag(a) || ((code == 50 || code == 51) && !validFlag(b)))
			return ActionResult::kInvalid;
		const int value = flag(a);
		const bool passes = code == 48 ? value == b :
		                    code == 49 ? value != b :
		                    code == 50 ? value == flag(b) :
		                    code == 51 ? value != flag(b) :
		                    code == 52 ? value >= b : value <= b;
		return passes ? ActionResult::kContinue : ActionResult::kReturn;
	}

	switch (code) {
	case 20:
	case 21:
	case 27:
	case 28:
	case 29:
	case 34:
		if (!validWriteFlag(a))
			return ActionResult::kInvalid;
		if (code == 20)
			_flags[a] = b;
		else if (code == 21)
			_flags[a] = !_flags[a];
		else if (code == 27)
			++_flags[a];
		else if (code == 28) {
			if (flag(a) + 1 <= b)
				++_flags[a];
		} else if (code == 29)
			--_flags[a];
		else {
			const int next = flag(a) + 1;
			_flags[a] = next == 10 ? 1 : next;
		}
		break;
	case 22:
	case 23:
	case 24:
	case 25:
	case 26:
		if (!validWriteFlag(b) || (code != 24 && !validFlag(a)) || (code == 26 && !validWriteFlag(a)))
			return ActionResult::kInvalid;
		if (code == 22)
			_flags[b] = _flags[a];
		else if (code == 23)
			_flags[b] |= _flags[a];
		else if (code == 24)
			_flags[b] |= byte(a);
		else if (code == 25)
			_flags[b] &= _flags[a];
		else
			SWAP(_flags[a], _flags[b]);
		break;
	case 30:
		if (b > 0) {
			if (!validWriteFlag(a) || !validWriteFlag(a + b - 1))
				return ActionResult::kInvalid;
			memset(_flags + a, 0, b);
		}
		break;
	case 31:
		if (c > 0) {
			if (!validFlag(a) || !validFlag(a + c - 1) || !validWriteFlag(b) || !validWriteFlag(b + c - 1))
				return ActionResult::kInvalid;
			for (int i = 0; i < c; ++i)
				_flags[b + i] = _flags[a + i];
		}
		break;
	}

	return ActionResult::kContinue;
}

ScriptState::ActionResult ScriptState::runActions(const Common::Array<Action> &actions, uint &failedOpcode, Host *host) {
	failedOpcode = 0;
	for (const Action &action : actions) {
		const ActionResult result = execute(action, host);
		if (result != ActionResult::kContinue) {
			failedOpcode = action.code();
			return result;
		}
	}
	return ActionResult::kContinue;
}

ScriptState::ActionResult ScriptState::runRules(const Common::Array<Rule> &rules, uint &failedOpcode, Host *host) {
	failedOpcode = 0;
	for (const Rule &rule : rules) {
		bool enabled;
		if (!testCondition(rule.condition, enabled))
			return ActionResult::kInvalid;
		if (!enabled)
			continue;
		const ActionResult result = runActions(rule.actions, failedOpcode, host);
		if (result != ActionResult::kContinue && result != ActionResult::kReturn)
			return result;
	}
	return ActionResult::kContinue;
}

} // namespace Journeyman3
