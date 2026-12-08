/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "base/plugins.h"
#include "engines/advancedDetector.h"

namespace Journeyman3 {

static const PlainGameDescriptor kGames[] = {
	{"journeyman3", "The Journeyman Project 3: Legacy of Time"},
	{nullptr, nullptr}
};

static const ADGameDescription kEditions[] = {
	{
		"journeyman3", "GOG",
		AD_ENTRY2s("Legacy.exe", "d9437cec76ea8e03ed5ed84dca222739", 443904,
		           "graph.arc", "1854306154aa9deb26b31f98368ca66c", 14238310),
		Common::EN_ANY, Common::kPlatformWindows, ADGF_UNSTABLE, GUIO1(GUIO_NOLAUNCHLOAD)
	},
	AD_TABLE_END_MARKER
};

class Detection final : public AdvancedMetaEngineDetection<ADGameDescription> {
public:
	Detection() : AdvancedMetaEngineDetection(kEditions, kGames) {}

	const char *getName() const override { return "journeyman3"; }
	const char *getEngineName() const override { return "The Journeyman Project 3"; }
	const char *getOriginalCopyright() const override { return "The Journeyman Project 3 (C) Presto Studios"; }
};

} // namespace Journeyman3

REGISTER_PLUGIN_STATIC(JOURNEYMAN3_DETECTION, PLUGIN_TYPE_ENGINE_DETECTION, Journeyman3::Detection);
