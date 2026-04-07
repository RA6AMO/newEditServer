#pragma once

#include <drogon/orm/DbClient.h>
#include <drogon/utils/coroutine.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class InterfaceCatalogLookupRepository
{
public:
    struct Row
    {
        int64_t id{0};
        std::string name;
        std::optional<std::string> description;
    };

    explicit InterfaceCatalogLookupRepository(std::string dbClientName = "default")
        : dbClientName_(std::move(dbClientName))
    {
    }

    drogon::Task<int64_t> countRows(const std::string &trimmedQuery) const;
    drogon::Task<std::vector<Row>> selectPage(const std::string &trimmedQuery,
                                              int offset,
                                              int limit) const;

private:
    static std::string makeLikePattern(const std::string &trimmedQuery);

    std::string dbClientName_;
};
