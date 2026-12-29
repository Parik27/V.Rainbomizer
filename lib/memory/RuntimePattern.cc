#include "RuntimePattern.hh"
#include "common/logger.hh"
#include "injector/injector.hpp"
#include <memory/MemorySignature.hh>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <optional>
#include <psapi.h>
#include <ranges>
#include <string>
#include <string_view>
#include <windows.h>

using namespace Rainbomizer;

struct ModuleBounds
{
    uint8_t *start = nullptr;
    uint8_t *end   = nullptr;
};

static uint8_t *
GetGameAddressStart ()
{
    HMODULE hModule = GetModuleHandleW (nullptr);
    return reinterpret_cast<uint8_t *> (hModule);
}

static ModuleBounds
GetGameModuleBounds ()
{
    HMODULE hModule = GetModuleHandleW (nullptr);
    if (!hModule)
        return {};

    MODULEINFO moduleInfo{};
    if (!GetModuleInformation (GetCurrentProcess (), hModule, &moduleInfo,
                               sizeof (moduleInfo)))
        return {};

    auto *start = reinterpret_cast<uint8_t *> (moduleInfo.lpBaseOfDll);
    auto *end   = start + moduleInfo.SizeOfImage;
    return {start, end};
}

static constexpr std::string_view
Trim (std::string_view sv)
{
    while (!sv.empty () && std::isspace (static_cast<unsigned char> (sv.front ())))
        sv.remove_prefix (1);
    while (!sv.empty () && std::isspace (static_cast<unsigned char> (sv.back ())))
        sv.remove_suffix (1);
    return sv;
}

static bool
EqualsIgnoreCase (std::string_view a, std::string_view b)
{
    if (a.size () != b.size ())
        return false;

    for (size_t i = 0; i < a.size (); ++i)
        {
            if (std::tolower (static_cast<unsigned char> (a[i]))
                != std::tolower (static_cast<unsigned char> (b[i])))
                return false;
        }
    return true;
}

template <typename T>
static bool
ParseInt (std::string_view sv, T &out, int base = 10)
{
    sv = Trim (sv);
    if (sv.empty ())
        return false;

    if (sv.starts_with ("0x") || sv.starts_with ("0X"))
        {
            sv.remove_prefix (2);
            base = 16;
        }

    auto [ptr, ec] = std::from_chars (sv.data (), sv.data () + sv.size (), out, base);
    return ec == std::errc {} && ptr == sv.data () + sv.size ();
}

RuntimePatternManager::RuntimePattern::RuntimePattern (std::string_view sv)
{
    for (const auto token :
         std::views::split (sv, ' ')
             | std::views::filter ([] (const auto i) { return !i.empty (); }))
        {
            auto [byte, mask] = MemorySignature::NibbleMaskFromString (token);
            bytes.push_back (byte);
            masks.push_back (mask);
        }
}

uintptr_t
RuntimePatternManager::RuntimePattern::Resolve (uintptr_t addr) const
{
    for (const auto &resolver : resolvers)
        {
            switch (resolver.type)
                {
                case Resolver::RESOLVER_OFFSET:
                    addr += resolver.offset;
                    break;

                case Resolver::RESOLVER_BRANCH:
                    addr = injector::GetBranchDestination (addr).as_int ();
                    break;

                case Resolver::RESOLVER_REL_REF: {
                    int32_t offset = injector::ReadMemory<int32_t> (addr);
                    addr = static_cast<uintptr_t> (
                        static_cast<intptr_t> (addr) + offset + resolver.offset);
                    break;
                }

                case Resolver::RESOLVER_RVA: {
                    uint32_t offset = injector::ReadMemory<uint32_t> (addr);
                    addr = offset + reinterpret_cast<uintptr_t> (GetGameAddressStart ());
                    break;
                }
                }
        }

    return addr;
}

void
RuntimePatternManager::ResolvePatterns ()
{
    const auto [start, end] = GetGameModuleBounds ();
    if (!start || !end || start >= end)
        return;

    const uint8_t *current = start;

    auto checkAndResolve = [&] (RuntimePatternBucketEntry &entry) {
        if (entry.resolvedAddress != 0)
            return;

        const uint8_t *patternStart = current + entry.offset;
        if (patternStart < start || patternStart + entry.pattern.bytes.size () > end)
            return;

        if (entry.pattern.Check (patternStart))
            {
                if (--entry.matchIdx == 0)
                    {
                        entry.resolvedAddress = entry.pattern.Resolve (
                            reinterpret_cast<uintptr_t> (patternStart));
                        m_resolvedAddresses[entry.id] = entry.resolvedAddress;
                    }
            }
    };

    while (current < end)
        {
            for (auto &entry : PatternBuckets[*current])
                checkAndResolve (entry);

            for (auto &entry : PatternBuckets.back ())
                checkAndResolve (entry);

            ++current;
        }
}

void
RuntimePatternManager::AddPattern (const RuntimePattern &pattern, int id, int matchIdx)
{
    if (pattern.bytes.empty ())
        return;

    for (size_t i = 0; i < pattern.bytes.size (); ++i)
        {
            if (pattern.masks[i] == 0)
                {
                    PatternBuckets[pattern.bytes[i]].push_back (
                        RuntimePatternBucketEntry{id, pattern, -static_cast<int32_t> (i), matchIdx});
                    return;
                }
        }

    PatternBuckets.back ().push_back (
        RuntimePatternBucketEntry{id, pattern, 0, matchIdx});
}

void
RuntimePatternManager::ReadFromFile (FILE *file)
{
    if (file == nullptr)
        return;

    char buffer[4096];

    struct PendingPattern
    {
        std::optional<int> id;
        std::string patternStr;
        std::vector<RuntimePattern::Resolver> resolvers;
        std::vector<std::string> usedBy;
        int matchIdx = 1;
        bool isOptional = false;

        void Reset ()
        {
            id.reset ();
            patternStr.clear ();
            resolvers.clear ();
            usedBy.clear ();
            matchIdx = 1;
            isOptional = false;
        }
    } pending;

    auto flushCurrent = [&] () {
        if (!pending.id.has_value ())
            return;

        const int id = *pending.id;

        if (pending.isOptional)
            SetOptional (id, true);

        for (const auto &tu : pending.usedBy)
            m_tuDependencies[tu].insert (id);

        if (!pending.patternStr.empty ())
            {
                RuntimePattern pattern (pending.patternStr);
                pattern.resolvers = std::move (pending.resolvers);
                if (!pattern.bytes.empty ())
                    AddPattern (pattern, id, pending.matchIdx);
            }

        pending.Reset ();
    };

    while (std::fgets (buffer, sizeof (buffer), file) != nullptr)
        {
            std::string_view line = Trim (buffer);
            if (line.empty () || line.starts_with ('#') || line.starts_with ("//"))
                continue;

            std::string_view key = line;
            std::string_view value;
            if (const auto commaPos = line.find (','); commaPos != std::string_view::npos)
                {
                    key   = Trim (line.substr (0, commaPos));
                    value = Trim (line.substr (commaPos + 1));
                }

            if (EqualsIgnoreCase (key, "id"))
                {
                    flushCurrent ();
                    int idVal = 0;
                    if (ParseInt (value, idVal))
                        pending.id = idVal;
                    continue;
                }

            if (EqualsIgnoreCase (key, "pattern"))
                {
                    pending.patternStr = value;
                    continue;
                }

            if (EqualsIgnoreCase (key, "optional"))
                {
                    if (value.empty () || EqualsIgnoreCase (value, "true") || value == "1")
                        pending.isOptional = true;
                    else if (EqualsIgnoreCase (value, "false") || value == "0")
                        pending.isOptional = false;
                    continue;
                }

            if (EqualsIgnoreCase (key, "match"))
                {
                    int matchVal = 0;
                    if (ParseInt (value, matchVal))
                        pending.matchIdx = (matchVal == 0) ? 1 : (matchVal + 1);
                    continue;
                }

            if (EqualsIgnoreCase (key, "used_by"))
                {
                    for (const auto part : std::views::split (value, ','))
                        {
                            auto tu = Trim (std::string_view (part.begin (),
                                                              part.end ()));
                            if (!tu.empty ())
                                pending.usedBy.emplace_back (tu);
                        }
                    continue;
                }

            if (EqualsIgnoreCase (key, "offset") || EqualsIgnoreCase (key, "rel_ref")
                || EqualsIgnoreCase (key, "branch") || EqualsIgnoreCase (key, "rva_ref"))
                {
                    RuntimePattern::Resolver resolver{};
                    if (EqualsIgnoreCase (key, "offset"))
                        resolver.type = RuntimePattern::Resolver::RESOLVER_OFFSET;
                    else if (EqualsIgnoreCase (key, "rel_ref"))
                        resolver.type = RuntimePattern::Resolver::RESOLVER_REL_REF;
                    else if (EqualsIgnoreCase (key, "branch"))
                        resolver.type = RuntimePattern::Resolver::RESOLVER_BRANCH;
                    else
                        resolver.type = RuntimePattern::Resolver::RESOLVER_RVA;

                    int32_t offsetVal = 0;
                    if (ParseInt (value, offsetVal))
                        resolver.offset = offsetVal;

                    pending.resolvers.push_back (resolver);
                    continue;
                }
        }

    flushCurrent ();
}

uintptr_t
RuntimePatternManager::GetResolvedAddress (int id) const
{
    const auto it = m_resolvedAddresses.find (id);
    if (it != m_resolvedAddresses.end ())
        return it->second;

    return 0;
}

bool
RuntimePatternManager::IsOptional (int id) const
{
    return m_optionalIds.find (id) != m_optionalIds.end ();
}

RuntimePatternManager &
RuntimePatternManager::Get ()
{
    static RuntimePatternManager s_manager;
    return s_manager;
}

bool
RuntimePatternManager::VerifyTU (std::string_view tuName) const
{
    if (const auto sep = tuName.find_last_of ("/\\");
        sep != std::string_view::npos)
        tuName.remove_prefix (sep + 1);

    const auto it = m_tuDependencies.find (std::string (tuName));
    if (it == m_tuDependencies.end ())
        return true;

    bool allOk = true;
    for (int id : it->second)
        {
            if (GetResolvedAddress (id) == 0 && !IsOptional (id))
                {
                    Logger::LogMessage (
                        "Pattern %d required by %.*s failed to resolve", id,
                        static_cast<int> (tuName.size ()), tuName.data ());
                    allOk = false;
                }
        }
    return allOk;
}

void
RuntimePatternManager::SetOptional (int id, bool optional)
{
    if (optional)
        m_optionalIds.insert (id);
    else
        m_optionalIds.erase (id);
}

