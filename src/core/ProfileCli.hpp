#pragma once
#include <ostream>
#include <string>

#include "MetaBlackboard.hpp"

// ============================================================================
// ProfileCli — headless CLI flags for the installation-wide profile layer.
//
//   --reset-profile-meta  rewrite the profile file with zeroed counters, then
//                         keep booting normally (launches starts again at 1)
//   --dump-profile-meta   print the current profile JSON to stdout and exit 0
//                         without creating the window / launching the game
//
// Kept in its own tiny header so main() stays readable and the flags can be
// unit-tested without spawning the game binary.
// ============================================================================

struct ProfileCliOptions {
    bool resetProfile = false;
    bool dumpProfile = false;
};

// Scans argv[1..argc) for the profile-meta flags; anything else is ignored.
inline ProfileCliOptions parseProfileCliFlags(int argc, const char* const* argv) {
    ProfileCliOptions options;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = (argv != nullptr && argv[i] != nullptr) ? argv[i] : "";
        if (arg == "--reset-profile-meta") {
            options.resetProfile = true;
        } else if (arg == "--dump-profile-meta") {
            options.dumpProfile = true;
        }
    }
    return options;
}

// Executes the flag actions. Returns true when main() must exit 0 right away
// (--dump-profile-meta); false when the game should boot normally.
// Only the JSON is written to `out` for a dump so stdout stays parseable.
inline bool runProfileCli(const ProfileCliOptions& options,
                          const std::string& profilePath,
                          std::ostream& out) {
    if (options.resetProfile) {
        MetaBlackboard::resetProfileFile(profilePath);
        if (!options.dumpProfile) {
            out << "[Meta] Profile counters reset: " << profilePath << "\n";
        }
    }
    if (options.dumpProfile) {
        MetaBlackboard profile;
        profile.loadProfile(profilePath);
        out << profile.profileJson().dump(4) << "\n";
        return true;
    }
    return false;
}
