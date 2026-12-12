/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "common/algorithm.h"
#include "journeyman3/runtime.h"

namespace Journeyman3 {

namespace {

struct Predicate {
	uint flag;
	uint comparison;
	bool inverted;

	bool matches(int16 value) const {
		return (comparison ? value == int(comparison) - 1 : value != 0) != inverted;
	}
};

Predicate decodeCondition(int16 word) {
	const uint magnitude = word < 0 ? -int(word) : word;
	return {magnitude % 2048, magnitude / 2048 % 16, word < 0};
}

bool isInputFlag(uint flag) {
	return flag >= 17 && flag <= 21;
}

class DialogueStates {
public:
	void add(const Predicate &predicate) {
		_comparisons[predicate.flag] |= 1u << predicate.comparison;
	}

	void prepare() {
		for (uint flag = 0; flag < ARRAYSIZE(_values); ++flag) {
			const uint32 mask = _comparisons[flag];
			if (!mask)
				continue;
			Domain domain{};
			domain.flag = flag;
			Common::Array<uint32> seen;
			// Equality operands range from 0 to 14. -1 represents the remaining nonzero values.
			const int last = isInputFlag(flag) || flag == 27 ? 1 : 15;
			for (int candidate = 0; candidate <= last; ++candidate) {
				const int value = candidate == 15 ? -1 : candidate;
				const uint32 outcomes = ((value != 0 ? 1u : 0u) |
				                         (value >= 0 ? 1u << (value + 1) : 0u)) & mask;
				if (Common::find(seen.begin(), seen.end(), outcomes) == seen.end()) {
					seen.push_back(outcomes);
					domain.values.push_back(value);
				}
			}
			_domains.push_back(domain);
		}
	}

	void install(ScriptState &state) {
		state = ScriptState();
		for (const Domain &domain : _domains) {
			const int16 value = domain.values[domain.selected];
			_values[domain.flag] = value;
			state.setFlag(domain.flag, value);
			if (isInputFlag(domain.flag))
				state.setInput(static_cast<ScriptState::Input>(domain.flag - 17), value != 0);
			else if (domain.flag == 27)
				state.setCombinedState(value, 0);
		}
	}

	bool advance() {
		for (Domain &domain : _domains) {
			if (++domain.selected < domain.values.size())
				return true;
			domain.selected = 0;
		}
		return false;
	}

	bool matches(const Predicate &predicate) const {
		return predicate.matches(_values[predicate.flag]);
	}

private:
	struct Domain {
		uint flag;
		uint selected;
		Common::Array<int16> values;
	};
	uint32 _comparisons[2048] = {};
	int16 _values[2048] = {};
	Common::Array<Domain> _domains;
};

struct MenuEntry {
	const ConversationOption *option;
	Common::Array<Predicate> requirements;
};

bool describeMenu(const ConversationRule &rule, const ConversationMenu &menu, Common::Array<int16> &ancestors,
                  const Common::Array<Predicate> &requirements, Common::Array<MenuEntry> &entries,
                  DialogueStates &states) {
	if (ancestors.size() == 8 || Common::find(ancestors.begin(), ancestors.end(), menu.key) != ancestors.end())
		return false;
	ancestors.push_back(menu.key);
	for (const ConversationOption &option : menu.options) {
		MenuEntry entry{&option, requirements};
		const Predicate condition = decodeCondition(option.condition);
		entry.requirements.push_back(condition);
		states.add(condition);
		entries.push_back(entry);
		if (option.nextMenu <= 0)
			continue;
		const auto next = Common::find_if(rule.menus.begin(), rule.menus.end(), [&option](const ConversationMenu &candidate) {
			return candidate.key == option.nextMenu;
		});
		if (next == rule.menus.end() || option.label <= 0 || option.label >= 2048)
			return false;
		const Predicate visited{uint(option.label), 0, false};
		entry.requirements.push_back(visited);
		states.add(visited);
		if (!describeMenu(rule, *next, ancestors, entry.requirements, entries, states))
			return false;
	}
	ancestors.pop_back();
	return true;
}

} // namespace

Common::Error GogRuntime::verifyNarrativeDialogueStates() {
	uint actors = 0, menus = 0, options = 0, menuStates = 0, actorStates = 0, openings = 0;
	uint firstVisits = 0, repeatVisits = 0, changedItems = 0;
	for (const Room &room : _rooms) {
		for (const Conversation &actor : room.conversations) {
			++actors;
			const auto failure = [&](const char *check, int menu, int item, uint state) {
				return Common::Error(Common::kReadingFailed, Common::String::format(
				    "Dialogue state audit %s in %d/%d actor %d menu %d item %d state %u",
				    check, room.group, room.key, actor.key, menu, item, state));
			};
			DialogueStates ruleStates;
			for (const ConversationRule &rule : actor.rules) {
				if (rule.condition == -1)
					continue;
				const Predicate condition = decodeCondition(rule.condition);
				if (condition.flag != 45)
					ruleStates.add(condition);
				for (const ConversationMenu &menu : rule.menus) {
					++menus;
					options += menu.options.size();
					DialogueStates states;
					Common::Array<MenuEntry> entries;
					Common::Array<int16> ancestors;
					if (!describeMenu(rule, menu, ancestors, Common::Array<Predicate>(), entries, states))
						return failure("submenu links", menu.key, 0, 0);
					states.prepare();
					uint state = 0;
					do {
						states.install(_state);
						++state;
						++menuStates;
						Common::Array<const ConversationOption *> actual;
						collectConversationOptions(rule, menu.key, 0, actual);
						uint index = 0;
						for (const MenuEntry &entry : entries) {
							const auto hidden = Common::find_if(entry.requirements.begin(), entry.requirements.end(),
							    [&states](const Predicate &test) { return !states.matches(test); });
							if (hidden != entry.requirements.end())
								continue;
							if (index >= actual.size() || actual[index++] != entry.option)
								return failure("missing or reordered option", menu.key, 0, state);
						}
						if (index != actual.size())
							return failure("unexpected option", menu.key, 0, state);
					} while (states.advance());
				}
			}
			ruleStates.prepare();
			do {
				for (int16 item = 0; item < CursorTables::kItemCount; ++item) {
					ruleStates.install(_state);
					_state.setFlag(45, item);
					++actorStates;
					_conversation = ConversationState();
					int16 defaultFirst = 0, defaultRepeat = 0;
					for (const ConversationRule &rule : actor.rules) {
						if (rule.condition == -1) {
							// Audit opening defaults without changing rooms or running narrative media.
							for (const Action &action : rule.actions) {
								if (action.code() != 98)
									continue;
								if (executeHostAction(action, _state) != Result::kContinue)
									return failure("opening defaults", 0, item, actorStates);
								defaultFirst = action.words[0];
								defaultRepeat = action.words[1];
							}
							continue;
						}
						const Predicate condition = decodeCondition(rule.condition);
						bool acceptsItem = false;
						for (int16 allowed : rule.items)
							acceptsItem |= allowed == 99 || allowed == item;
						const bool enabled = condition.flag == 45 ? condition.matches(item) : ruleStates.matches(condition);
						bool matches;
						if (!matchConversationRule(rule, item, matches) || matches != (enabled && acceptsItem))
							return failure("actor rule", 0, item, actorStates);
						if (!matches)
							continue;
						const int16 first = rule.firstClip == 0 ? defaultFirst : rule.firstClip;
						const int16 repeat = rule.repeatClip == 0 ? defaultRepeat : rule.repeatClip;
						if (first < 0 || first >= 2048)
							return failure("opening cue", 0, item, actorStates);
						const int16 saved = _state.flag(first);
						const bool tracksItem = first > 0 && rule.revisitClip > 0 && rule.items.size() > 1;
						const struct {
							int16 seen, clip, rememberFlag;
							bool revisit;
						} histories[] = {
							{0, first, tracksItem ? first : int16(0), false},
							{int16(item + 1), repeat, 0, false},
							{-1, tracksItem ? rule.revisitClip : repeat, 0, tracksItem}
						};
						for (const auto &history : histories) {
							// Cue 0 has no media and its visit flag starts clear.
							if (!first && history.seen)
								continue;
							_state.setFlag(first, history.seen);
							ConversationOpening actual{};
							if (!selectConversationOpening(rule, item, actual) || actual.clip != history.clip ||
							    actual.rememberFlag != history.rememberFlag || actual.revisit != history.revisit)
								return failure("opening or revisit", 0, item, actorStates);
							++openings;
							if (history.revisit)
								++changedItems;
							else if (history.seen)
								++repeatVisits;
							else
								++firstVisits;
						}
						_state.setFlag(first, saved);
					}
				}
			} while (ruleStates.advance());
		}
	}
	debug("Journeyman 3 dialogue state audit: %u actors, %u menu roots, %u options, %u menu states, %u actor states",
	      actors, menus, options, menuStates, actorStates);
	debug("Journeyman 3 dialogue opening audit: %u cases, %u first, %u repeat, %u changed item",
	      openings, firstVisits, repeatVisits, changedItems);
	return Common::kNoError;
}

Common::Error GogRuntime::verifyElDoradoCloseUpDialogues() {
	initGameScreen();
	_unpacedRoute = true;
	_timeOrigin = _system.getMillis();
	_state.setFlag(1, 1);
	_state.setFlag(44, -1);
	if (!loadInterfacePanels() || collectItem(10, false) != Result::kContinue || enter(22, 1, 1) != Result::kContinue)
		return Common::Error(Common::kReadingFailed, "El Dorado close-up dialogue setup");
	const Node &scene = *findNode(*_room, _node);
	const struct {
		int16 item, first, repeat;
	} cases[] = {{12, 826, 829}, {13, 827, 830}, {11, 828, 831}, {9, 832, 833}, {14, 834, 835}};
	const int16 exit = 854;
	for (const auto &test : cases) {
		const auto failure = [&test](const char *step) {
			return Common::Error(Common::kReadingFailed, Common::String::format(
			    "El Dorado close-up dialogue item %d: %s", test.item, step));
		};
		if (collectItem(test.item, false) != Result::kContinue || verifySelectItem(test.item) != Result::kContinue ||
		    _state.flag(233) || verifyConversationChoices(10, &exit, 1) != Result::kContinue ||
		    !_state.flag(test.first) || !_state.flag(233))
			return failure("first opening");
		// Looking at the actor retains the close-up and locks the inventory.
		_yaw = 270;
		if (hover(scene) != Result::kContinue || !_state.flag(46) || !_state.flag(233) ||
		    verifyConversationChoices(110, &exit, 1) != Result::kContinue || !_state.flag(test.repeat) ||
		    _state.flag(45) != test.item)
			return failure("locked inventory and repeat opening");
		// Turning away clears the close-up. The next hover enables item selection again.
		_yaw = 90;
		if (hover(scene) != Result::kContinue || _state.flag(233) ||
		    hover(scene) != Result::kContinue || _state.flag(46))
			return failure("return to wide view and unlock inventory");
		debug("Journeyman 3 El Dorado close-up dialogue: item %d, first %d, repeat %d", test.item, test.first, test.repeat);
	}
	return Common::kNoError;
}

} // namespace Journeyman3
