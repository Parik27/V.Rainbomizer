#pragma once

#include "common/config.hh"
#include "common/logger.hh"
#include "memory/GameAddress.hh"
#include "memory/RuntimePattern.hh"
#include <source_location>
#include <vector>
#include <functional>
#include <cstdio>
#include <string>

class CPed;
class gameSkeleton;

namespace Rainbomizer {
class Common
{
    static inline bool mHashesInitialised = false;

    static inline std::vector<uint32_t> mVehicleHashes;
    static inline std::vector<uint32_t> mPedHashes;

    static void InitialiseHashes ();

public:
    static const std::vector<uint32_t> &GetVehicleHashes ();
    static const std::vector<uint32_t> &GetPedHashes ();

    static std::string GetRainbomizerFileName (const std::string &name,
                                               const std::string &subdirs = "",
                                               bool               temp = false);

    static FILE *GetRainbomizerFile (const std::string &name,
                                     const std::string &mode,
                                     const std::string &subdirs      = "",
                                     bool               tempFallback = false);

    static FILE *GetRainbomizerDataFile (const std::string &name,
                                         const std::string &mode = "r");

    inline static bool
    VerifyAndValidatePatterns (
        const std::string   &randomizerName,
        std::source_location loc = std::source_location::current ())
    {
        if (!ConfigManager::ReadGlobalBool ("ValidatePatterns"))
            return true;

        if (!RuntimePatternManager::Get ().VerifyTU (loc.file_name ()))
            {
                Logger::LogMessage ("Randomizer '%s' will be disabled because "
                                    "its required patterns failed to resolve",
                                    randomizerName.c_str ());
                return false;
            }

        return true;
    }
};
} // namespace Rainbomizer
