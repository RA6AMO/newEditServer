#pragma once

#include <drogon/utils/coroutine.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class InterfaceCatalogLookupRepository;

class InterfaceCatalogLookupService
{
public:
    struct Item
    {
        int64_t id{0};
        std::string name;
        std::optional<std::string> description;
    };

    struct PageResult
    {
        int64_t total{0};
        int offset{0};
        int limit{50};
        std::vector<Item> items;
    };

    InterfaceCatalogLookupService();

    drogon::Task<PageResult> lookup(std::string query, int offset, int limit) const;

private:
    static std::string trimAscii(std::string value);
    static int normalizeOffset(int offset);
    static int normalizeLimit(int limit);

    std::shared_ptr<InterfaceCatalogLookupRepository> repo_;
};
