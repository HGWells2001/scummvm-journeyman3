/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "journeyman3/script.h"

namespace Journeyman3 {

namespace {

struct TestStep {
	uint code;
	uint argc;
	int16 words[3];
	uint flag;
	int16 expected;
	ScriptState::ActionResult result;
};

using Result = ScriptState::ActionResult;

const TestStep kSteps[] = {
	{20, 2, {100, 255}, 100, -1, Result::kContinue},
	{21, 1, {100}, 100, 0, Result::kContinue},
	{21, 1, {100}, 100, 1, Result::kContinue},
	{22, 2, {100, 101}, 101, 1, Result::kContinue},
	{24, 2, {6, 101}, 101, 7, Result::kContinue},
	{23, 2, {101, 100}, 100, 7, Result::kContinue},
	{20, 2, {101, 4}, 101, 4, Result::kContinue},
	{25, 2, {101, 100}, 100, 4, Result::kContinue},
	{26, 2, {101, 102}, 102, 4, Result::kContinue},
	{27, 1, {102}, 102, 5, Result::kContinue},
	{28, 2, {102, 5}, 102, 5, Result::kContinue},
	{28, 2, {102, 6}, 102, 6, Result::kContinue},
	{29, 1, {102}, 102, 5, Result::kContinue},
	{31, 3, {100, 103, 3}, 105, 5, Result::kContinue},
	{31, 3, {103, 104, 3}, 106, 4, Result::kContinue},
	{30, 2, {104, 3}, 106, 0, Result::kContinue},
	{20, 2, {100, 9}, 100, 9, Result::kContinue},
	{34, 1, {100}, 100, 1, Result::kContinue},
	{45, 1, {100}, 100, 1, Result::kContinue},
	{45, 1, {-100}, 100, 1, Result::kReturn},
	{46, 2, {-100, 0}, 100, 1, Result::kReturn},
	{47, 2, {100, 0}, 100, 1, Result::kContinue},
	{47, 2, {-100, -102}, 100, 1, Result::kReturn},
	{48, 2, {100, 1}, 100, 1, Result::kContinue},
	{49, 2, {100, 1}, 100, 1, Result::kReturn},
	{50, 2, {100, 102}, 100, 1, Result::kReturn},
	{51, 2, {100, 102}, 100, 1, Result::kContinue},
	{52, 2, {100, 2}, 100, 1, Result::kReturn},
	{53, 2, {100, 1}, 100, 1, Result::kContinue}
};

Action instruction(uint code, uint count, int16 a = 0, int16 b = 0, int16 c = 0) {
	Action action = {};
	action.header = code | (count << 8);
	action.words[0] = a;
	action.words[1] = b;
	action.words[2] = c;
	return action;
}

} // namespace

bool testScriptInterpreter() {
	ScriptState state;
	for (const TestStep &step : kSteps) {
		const Action action = instruction(step.code, step.argc, step.words[0], step.words[1], step.words[2]);
		if (state.execute(action) != step.result || state.flag(step.flag) != step.expected)
			return false;
	}
	if (state.execute(instruction(30, 2, 102, 4096)) != Result::kInvalid || state.flag(102) != 5)
		return false;

	Node node;
	Rule first = {};
	first.condition = 100;
	first.actions.push_back(instruction(45, 1, -100));
	first.actions.push_back(instruction(20, 2, 100, 42));
	node.rules.push_back(first);
	Rule second = {};
	second.condition = 100;
	second.actions.push_back(instruction(27, 1, 100));
	second.actions.push_back(instruction(1, 1, 10));
	second.actions.push_back(instruction(20, 2, 100, 0));
	node.rules.push_back(second);
	uint failed = 0;
	return state.runRules(node.rules, failed) == Result::kUnsupported && failed == 1 && state.flag(100) == 2;
}

} // namespace Journeyman3
