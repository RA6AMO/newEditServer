#include "Lan/TableDataService.h"

#include "Lan/TableQueryBuilder.h"
#include "Lan/TableRepository.h"
#include "Lan/ServiceErrors.h"
#include "Lan/GlobalIdService.h"
#include "TableInfoCache.h"
#include "Lan/allTableList.h"
#include "Loger/Logger.h"

#include <drogon/orm/Exception.h>

#include <unordered_set>

namespace
{
constexpr int kDefaultLimit = 20;
constexpr int kMaxLimit = 200;
constexpr Json::ArrayIndex kMaxFilters = 100;

Json::Value fieldToJson(const drogon::orm::Field &f, const std::string &dataType)
{
    if (f.isNull())
        return Json::nullValue;

    try
    {
        if (dataType == "integer")
            return Json::Value(f.as<int32_t>());
        if (dataType == "bigint")
            return Json::Value(static_cast<Json::Int64>(f.as<int64_t>()));
        if (dataType == "boolean")
            return Json::Value(f.as<bool>());

        // numeric/real/double precision
        if (dataType == "numeric" || dataType == "real" || dataType == "double precision")
            return Json::Value(f.as<double>());

        // text/varchar/etc
        return Json::Value(f.as<std::string>());
    }
    catch (...)
    {
        // Фоллбек: как строка (на случай экзотических типов, чтобы не 500-ить).
        try
        {
            return Json::Value(f.as<std::string>());
        }
        catch (...)
        {
            return Json::nullValue;
        }
    }
}
} // namespace

TableDataService::TableDataService()
    : repo_(std::make_shared<TableRepository>("default"))
{
}

drogon::Task<TableDataService::PageResult>
TableDataService::getPage(const std::string &tableName,
                          const Json::Value &filters,
                          int offset,
                          int limit,
                          const std::string &sortBy,
                          const std::string &sortDir) const
{
    using namespace drogon;
    using namespace drogon::orm;

    PageResult out;
    out.offset = offset < 0 ? 0 : offset;
    out.limit = limit <= 0 ? kDefaultLimit : limit;
    if (out.limit > kMaxLimit)
        out.limit = kMaxLimit;

    // filters может быть пустым массивом или Json::nullValue (контроллер шлёт arrayValue).
    if (!filters.isNull())
    {
        if (!filters.isArray())
        {
            LOG_ERROR("TableDataService validation error: filters must be array; table=" + tableName);
            throw BadRequestError("filters must be array");
        }
        if (filters.size() > kMaxFilters)
        {
            LOG_ERROR("TableDataService validation error: too many filters; table=" + tableName +
                      "; filters_count=" + std::to_string(filters.size()));
            throw BadRequestError("too many filters");
        }
    }

    auto cache = app().getPlugin<TableInfoCache>();
    if (!cache)
    {
        LOG_ERROR("TableDataService internal error: TableInfoCache is not initialized; table=" + tableName);
        throw std::runtime_error("TableInfoCache is not initialized");
    }

    const std::string baseTable = resolveBaseTable(tableName);

    // Колонки + whitelist
    auto colsPtr = co_await cache->getColumns(tableName);
    const Json::Value &cols = *colsPtr;

    std::unordered_set<std::string> allowedColumns;
    allowedColumns.reserve(cols.size());
    for (const auto &c : cols)
    {
        if (c.isObject() && c.isMember("name") && c["name"].isString())
            allowedColumns.insert(c["name"].asString());
    }

    if (allowedColumns.find(sortBy) == allowedColumns.end())
    {
        LOG_ERROR("TableDataService validation error: sortBy not allowed; table=" + tableName + "; sortBy=" + sortBy);
        throw BadRequestError("sortBy not allowed");
    }
    if (sortDir != "asc" && sortDir != "desc")
    {
        LOG_ERROR("TableDataService validation error: invalid sortDir; table=" + tableName + "; sortDir=" + sortDir);
        throw BadRequestError("invalid sortDir");
    }

    // WHERE
    std::string whereSql;
    if (!filters.isNull() && filters.isArray() && !filters.empty())
    {
        whereSql = TableQueryBuilder::buildWhere(filters, allowedColumns);
    }

    // Ограничение для дочерних таблиц:
    // выбираем строки по child_type_id = <id дочерней таблицы>.
    if (baseTable != tableName)
    {
        int tableId = 0;
        if (!tryGetTableIdByName(tableName, tableId))
        {
            LOG_ERROR("TableDataService validation error: unknown child table; table=" + tableName);
            throw BadRequestError("unknown child table");
        }
        const std::string childFilter =
            std::string("WHERE ") + kChildTypeIdColumn + " = " + std::to_string(tableId);
        if (whereSql.empty())
        {
            whereSql = childFilter;
        }
        else
        {
            whereSql += " AND " + std::string(kChildTypeIdColumn) + " = " + std::to_string(tableId);
        }
    }

    try
    {
        out.total = co_await repo_->countRows(schema_, baseTable, whereSql);
        auto result =
            co_await repo_->selectPage(schema_, baseTable, whereSql, out.offset, out.limit, sortBy, sortDir);

        std::vector<int64_t> localIds;
        localIds.reserve(result.size());
        for (const auto &r : result)
        {
            const auto &field = r["id"];
            if (!field.isNull())
            {
                localIds.push_back(field.as<int64_t>());
            }
        }

        std::unordered_map<int64_t, int64_t> globalIdsByLocal;
        std::string objectType;
        const bool injectGlobalId = tryGetObjectTypeByTableName(baseTable, objectType);
        if (injectGlobalId)
        {
            GlobalIdService globalIdService;
            globalIdsByLocal = co_await globalIdService.getGlobalIdsByLocalIds(tableName, localIds);
        }

        Json::Value rows(Json::arrayValue);
        rows.resize(0);

        for (const auto &r : result)
        {
            Json::Value obj(Json::objectValue);
            for (const auto &c : cols)
            {
                if (!c.isObject() || !c.isMember("name") || !c["name"].isString())
                    continue;
                const std::string name = c["name"].asString();
                const std::string type = c.get("type", "text").asString();

                if (name == "global_id")
                {
                    continue;
                }

                const auto &field = r[name];
                if (injectGlobalId && name == "id" && !field.isNull())
                {
                    const int64_t localId = field.as<int64_t>();
                    const auto it = globalIdsByLocal.find(localId);
                    if (it != globalIdsByLocal.end())
                    {
                        obj[name] = fieldToJson(field, type);
                        obj["global_id"] = Json::Value(static_cast<Json::Int64>(it->second));
                    }
                    else
                    {
                        LOG_ERROR("GlobalIdService: missing global_id for local id " + std::to_string(localId));
                        throw std::runtime_error("missing global_id for local id " + std::to_string(localId));
                    }
                    continue;
                }

                obj[name] = fieldToJson(field, type);
            }
            rows.append(std::move(obj));
        }

        out.rows = std::move(rows);
        co_return out;
    }
    catch (const DrogonDbException &e)
    {
        LOG_ERROR(std::string("TableDataService DB error: ") + e.base().what());
        throw;
    }
    catch (const std::exception &e)
    {
        LOG_ERROR(std::string("TableDataService error: ") + e.what() + "; table=" + tableName);
        throw;
    }
    catch (...)
    {
        LOG_ERROR("TableDataService unknown error; table=" + tableName);
        throw;
    }
}

drogon::Task<Json::Value> TableDataService::getById(const std::string &tableName, int64_t id) const
{
    (void)tableName;
    (void)id;
    Json::Value notImplemented;
    notImplemented["ok"] = false;
    notImplemented["error"] = "not implemented";
    co_return notImplemented;
}

