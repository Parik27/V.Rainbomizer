#pragma once

#include <string>
#include <string_view>
#include <vector>
#include <cstdint>
#include <array>
#include <unordered_set>
#include <unordered_map>
#include <cstdio>

namespace Rainbomizer {

class RuntimePatternManager
{
public:
    struct RuntimePattern
    {
        struct Resolver
        {
            enum ResolverType
            {
                RESOLVER_OFFSET,
                RESOLVER_REL_REF,
                RESOLVER_BRANCH,
                RESOLVER_RVA
            } type = RESOLVER_OFFSET;

            int32_t offset = 0;
        };

        std::vector<uint8_t> bytes;
        std::vector<uint8_t> masks;
        std::vector<Resolver> resolvers;

        RuntimePattern () = default;
        RuntimePattern (std::string_view sv);

        bool Check (const uint8_t *addr) const
        {
            for (size_t i = 0; i < bytes.size (); ++i)
                {
                    if ((addr[i] & ~masks[i]) != bytes[i])
                        return false;
                }

            return true;
        }

        uintptr_t Resolve (uintptr_t addr) const;
    };

private:
    struct RuntimePatternBucketEntry
    {
        int id = 0;
        RuntimePattern pattern;
        int32_t offset = 0;
        int matchIdx = 1;
        uintptr_t resolvedAddress = 0;
    };

    std::array<std::vector<RuntimePatternBucketEntry>, 257> PatternBuckets;
    std::unordered_set<int> m_optionalIds;
    std::unordered_map<int, uintptr_t> m_resolvedAddresses;
    std::unordered_map<std::string, std::unordered_set<int>> m_tuDependencies;

public:
    static RuntimePatternManager &Get ();

    void ResolvePatterns ();
    void AddPattern (const RuntimePattern &pattern, int id, int matchIdx = 1);

    void ReadFromFile (FILE *file);
    uintptr_t GetResolvedAddress (int id) const;

    bool IsOptional (int id) const;
    void SetOptional (int id, bool optional = true);

    bool VerifyTU (std::string_view tuName) const;
};

} // namespace Rainbomizer

