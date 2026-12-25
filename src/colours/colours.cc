#include <vector>
#include <cstdint>

#include <Utils.hh>
#include <GameVersion.hh>

#include <HSL.hh>
#include <CARGB.hh>

#include "common/logger.hh"
#include "common/events.hh"
#include "common/config.hh"
#include "common/common.hh"
#include "memory/GameAddress.hh"

class HudRandomizer
{
    inline static GameVariable<CARGB[235], 100024> sm_HudColours{};
    inline static std::vector<CARGB>               sm_OrigHudCols;

    /*******************************************************/
    static size_t
    GetHudColourCount ()
    {
        if (GameVersion::IsEnhanced ())
            return 235;
        return Rainbomizer::Logger::GetGameBuild () >= 2802 ? 234 : 223;
    }

    /*******************************************************/
    static void
    RandomizeColours ()
    {
        using Rainbomizer::HSL;

        CARGB *values = sm_HudColours.Get ();
        size_t count  = GetHudColourCount ();

        if (sm_OrigHudCols.empty ())
            sm_OrigHudCols.assign (values, values + count);

        for (size_t i = 0; i < sm_OrigHudCols.size (); i++)
            {
                const CARGB &orig = sm_OrigHudCols[i];
                HSL          colour (orig);
                colour.h = RandomFloat (360);
                colour.s = RandomFloat (0.5, 1);
                colour.l = RandomFloat (std::max (0.0f, colour.l - 0.25f),
                                        std::min (1.0f, colour.l + 0.25f));

                CARGB newColour = colour.ToARGB ();
                newColour.a     = orig.a;
                values[i]       = newColour;
            }
    }

public:
    /*******************************************************/
    HudRandomizer ()
    {
        if (!ConfigManager::ReadConfig ("HudRandomizer"))
            return;

        InitialiseAllComponents ();

        if (!Rainbomizer::Common::VerifyAndValidatePatterns ("HudRandomizer"))
            return;

        Rainbomizer::Events ().OnInit += [] (bool) { RandomizeColours (); };
        Rainbomizer::Events ().OnFade += RandomizeColours;
    }
} _cols;
