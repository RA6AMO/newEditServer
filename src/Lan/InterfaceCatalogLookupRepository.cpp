#include "Lan/InterfaceCatalogLookupRepository.h"

#include <drogon/drogon.h>

namespace
{
constexpr std::string_view kBaseCountSql =
    "SELECT COUNT(*) AS cnt "
    "FROM public.interface_catalog "
    "WHERE is_deleted = false";

constexpr std::string_view kBaseSelectSql =
    "SELECT id, name, description "
    "FROM public.interface_catalog "
    "WHERE is_deleted = false";

constexpr std::string_view kSearchClause =
    " AND (btrim(name) ILIKE $1 OR COALESCE(description, '') ILIKE $1)";
} // namespace

drogon::Task<int64_t> InterfaceCatalogLookupRepository::countRows(const std::string &trimmedQuery) const
{
    auto dbClient = drogon::app().getDbClient(dbClientName_);
    if (trimmedQuery.empty())
    {
        const std::string sql(kBaseCountSql);
        const auto rows = co_await dbClient->execSqlCoro(sql);
        co_return rows.empty() ? 0 : rows.front()["cnt"].as<int64_t>();
    }

    const std::string sql = std::string(kBaseCountSql) + std::string(kSearchClause);
    const std::string likePattern = makeLikePattern(trimmedQuery);
    const auto rows = co_await dbClient->execSqlCoro(sql, likePattern);
    co_return rows.empty() ? 0 : rows.front()["cnt"].as<int64_t>();
}

drogon::Task<std::vector<InterfaceCatalogLookupRepository::Row>>
InterfaceCatalogLookupRepository::selectPage(const std::string &trimmedQuery,
                                            const int offset,
                                            const int limit) const
{
    auto dbClient = drogon::app().getDbClient(dbClientName_);
    if (trimmedQuery.empty())
    {
        const std::string sql =
            std::string(kBaseSelectSql) + " ORDER BY name ASC, id ASC LIMIT " +
            std::to_string(limit) + " OFFSET " + std::to_string(offset);
        const auto rows = co_await dbClient->execSqlCoro(sql);
        std::vector<Row> out;
        out.reserve(rows.size());
        for (const auto &row : rows)
        {
            Row item;
            item.id = row["id"].as<int64_t>();
            item.name = row["name"].as<std::string>();
            if (!row["description"].isNull())
            {
                item.description = row["description"].as<std::string>();
            }
            out.push_back(std::move(item));
        }
        co_return out;
    }

    const std::string sql = std::string(kBaseSelectSql) + std::string(kSearchClause) +
                            " ORDER BY name ASC, id ASC LIMIT " + std::to_string(limit) +
                            " OFFSET " + std::to_string(offset);
    const std::string likePattern = makeLikePattern(trimmedQuery);
    const auto rows = co_await dbClient->execSqlCoro(sql, likePattern);
    std::vector<Row> out;
    out.reserve(rows.size());
    for (const auto &row : rows)
    {
        Row item;
        item.id = row["id"].as<int64_t>();
        item.name = row["name"].as<std::string>();
        if (!row["description"].isNull())
        {
            item.description = row["description"].as<std::string>();
        }
        out.push_back(std::move(item));
    }

    co_return out;
}

std::string InterfaceCatalogLookupRepository::makeLikePattern(const std::string &trimmedQuery)
{
    return "%" + trimmedQuery + "%";
}
