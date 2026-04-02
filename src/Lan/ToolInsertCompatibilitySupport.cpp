#include "Lan/ToolInsertCompatibilitySupport.h"

#include "Lan/RowAdd/RowValidationGuards.h"
#include "Loger/Logger.h"

#include <drogon/drogon.h>

#include <cctype>
#include <limits>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace
{
const std::set<std::string> kWritableFields = {
    "tool_global_id",
    "insert_global_id",
    "insert_role",
    "seat_code",
    "positions_count",
    "is_preferred",
    "compatibility_source",
    "notes"};

const std::set<std::string> kServerManagedFields = {
    "id",
    "tool_object_type",
    "insert_object_type",
    "is_deleted",
    "deleted_at",
    "created_at",
    "updated_at"};

const std::unordered_set<std::string> kAllowedInsertRoles = {
    "main",
    "wiper",
    "corner",
    "center",
    "other"};

const std::unordered_map<std::string, std::string> kInsertRoleAliases = {
    {"main", "main"},
    {"основная", "main"},
    {"wiper", "wiper"},
    {"вайпер", "wiper"},
    {"corner", "corner"},
    {"угловая", "corner"},
    {"center", "center"},
    {"центральная", "center"},
    {"other", "other"},
    {"другая", "other"}};

bool isSafeIdentifier(const std::string &name)
{
    if (name.empty())
    {
        return false;
    }
    for (const char c : name)
    {
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_'))
        {
            return false;
        }
    }
    return true;
}

std::string quoteIdent(const std::string &name)
{
    return "\"" + name + "\"";
}

std::optional<std::string> tableNameForObjectType(const std::string &objectType, const bool toolSide)
{
    if (objectType == "milling_tool")
    {
        return "milling_tool_catalog";
    }
    if (objectType == "special_milling_tool")
    {
        return "special_milling_tool_catalog";
    }
    if (objectType == "drilling_tool")
    {
        return "drilling_tool_catalog";
    }
    if (objectType == "thread_milling_tool")
    {
        return "thread_milling_tool_catalog";
    }
    if (objectType == "turning_holder")
    {
        return "turning_holder_catalog";
    }
    if (toolSide)
    {
        return std::nullopt;
    }
    if (objectType == "milling_insert")
    {
        return "milling_insert_catalog";
    }
    if (objectType == "drilling_insert")
    {
        return "drilling_insert_catalog";
    }
    if (objectType == "thread_mill_insert")
    {
        return "thread_mill_insert_catalog";
    }
    if (objectType == "turning_insert")
    {
        return "turning_insert_catalog";
    }
    return std::nullopt;
}

bool isAllowedDomainPair(const std::string &toolObjectType, const std::string &insertObjectType)
{
    return (toolObjectType == "milling_tool" && insertObjectType == "milling_insert") ||
           (toolObjectType == "special_milling_tool" && insertObjectType == "milling_insert") ||
           (toolObjectType == "drilling_tool" && insertObjectType == "drilling_insert") ||
           (toolObjectType == "thread_milling_tool" && insertObjectType == "thread_mill_insert") ||
           (toolObjectType == "turning_holder" && insertObjectType == "turning_insert");
}

std::string normalizedSeatCode(const std::optional<std::string> &seatCode)
{
    return seatCode.value_or("");
}

drogon::Task<std::optional<ValidationError>> resolveLinkedEntity(const int64_t globalId,
                                                                 const bool toolSide,
                                                                 toolinsertcompat::LinkedEntity &outEntity)
{
    auto dbClient = drogon::app().getDbClient("default");
    const auto registryRows = co_await dbClient->execSqlCoro(
        "SELECT object_type, object_id FROM public.global_object_registry WHERE global_id = $1",
        globalId);

    Json::Value details(Json::objectValue);
    details["side"] = toolSide ? "tool" : "insert";
    details["globalId"] = static_cast<Json::Int64>(globalId);

    if (registryRows.empty())
    {
        co_return toolinsertcompat::makeBadRequestError(
            toolSide ? "Invalid payload: tool_global_id is not registered"
                     : "Invalid payload: insert_global_id is not registered",
            std::move(details));
    }

    const auto &registryRow = registryRows.front();
    outEntity.globalId = globalId;
    outEntity.objectType = registryRow["object_type"].as<std::string>();
    outEntity.objectId = registryRow["object_id"].as<int64_t>();

    const auto tableName = tableNameForObjectType(outEntity.objectType, toolSide);
    if (!tableName)
    {
        details["objectType"] = outEntity.objectType;
        co_return toolinsertcompat::makeBadRequestError(
            toolSide ? "Invalid payload: tool_global_id points to unsupported object type"
                     : "Invalid payload: insert_global_id points to unsupported object type",
            std::move(details));
    }

    outEntity.tableName = *tableName;
    details["objectType"] = outEntity.objectType;
    details["table"] = outEntity.tableName;
    details["objectId"] = static_cast<Json::Int64>(outEntity.objectId);

    if (!isSafeIdentifier(outEntity.tableName))
    {
        Logger::instance().error("ToolInsertCompatibilitySupport: unsafe table name: " + outEntity.tableName);
        throw std::runtime_error("Unsafe compatibility table name");
    }

    const std::string sql =
        "SELECT is_deleted FROM public." + quoteIdent(outEntity.tableName) + " WHERE id = $1";
    const auto objectRows = co_await dbClient->execSqlCoro(sql, outEntity.objectId);
    if (objectRows.empty())
    {
        co_return toolinsertcompat::makeBadRequestError(
            toolSide ? "Invalid payload: tool object is missing in catalog"
                     : "Invalid payload: insert object is missing in catalog",
            std::move(details));
    }

    if (!objectRows.front()["is_deleted"].isNull() && objectRows.front()["is_deleted"].as<bool>())
    {
        co_return toolinsertcompat::makeBadRequestError(
            toolSide ? "Invalid payload: tool object is soft deleted"
                     : "Invalid payload: insert object is soft deleted",
            std::move(details));
    }

    co_return std::nullopt;
}
} // namespace

namespace toolinsertcompat
{
bool isWritableField(const std::string_view fieldName)
{
    return kWritableFields.find(std::string(fieldName)) != kWritableFields.end();
}

bool isKnownField(const std::string_view fieldName)
{
    return isWritableField(fieldName) || isServerManagedField(fieldName);
}

bool isServerManagedField(const std::string_view fieldName)
{
    return kServerManagedFields.find(std::string(fieldName)) != kServerManagedFields.end();
}

std::optional<std::string> normalizeInsertRole(const std::string_view value)
{
    const auto it = kInsertRoleAliases.find(std::string(value));
    if (it == kInsertRoleAliases.end())
    {
        return std::nullopt;
    }
    return it->second;
}

bool isAllowedInsertRole(const std::string &value)
{
    return normalizeInsertRole(value).has_value();
}

bool isScalarOrNull(const Json::Value &value)
{
    return value.isNull() || value.isBool() || value.isInt() || value.isInt64() ||
           value.isUInt() || value.isUInt64() || value.isDouble() || value.isString();
}

bool parsePositiveInt64(const Json::Value &value, int64_t &out)
{
    if (value.isInt64())
    {
        out = value.asInt64();
        return out > 0;
    }
    if (value.isUInt64())
    {
        const auto v = value.asUInt64();
        if (v > static_cast<Json::UInt64>(std::numeric_limits<int64_t>::max()))
        {
            return false;
        }
        out = static_cast<int64_t>(v);
        return out > 0;
    }
    if (value.isInt())
    {
        out = value.asInt();
        return out > 0;
    }
    if (value.isUInt())
    {
        out = static_cast<int64_t>(value.asUInt());
        return out > 0;
    }
    if (value.isDouble())
    {
        const double raw = value.asDouble();
        const auto parsed = static_cast<int64_t>(raw);
        if (static_cast<double>(parsed) != raw || parsed <= 0)
        {
            return false;
        }
        out = parsed;
        return true;
    }
    if (value.isString())
    {
        try
        {
            size_t idx = 0;
            const std::string s = value.asString();
            const long long parsed = std::stoll(s, &idx, 10);
            if (idx != s.size() || parsed <= 0)
            {
                return false;
            }
            out = static_cast<int64_t>(parsed);
            return true;
        }
        catch (...)
        {
            return false;
        }
    }
    return false;
}

bool isActiveDuplicateConstraintError(const std::string &dbError)
{
    return dbError.find("ux_tool_insert_compatibility_catalog_active") != std::string::npos ||
           dbError.find("duplicate key value violates unique constraint") != std::string::npos;
}

std::string effectiveInsertRole(const std::optional<std::string> &insertRole)
{
    if (!insertRole.has_value())
    {
        return "main";
    }
    if (const auto normalized = normalizeInsertRole(*insertRole))
    {
        return *normalized;
    }
    return *insertRole;
}

ValidationError makeBadRequestError(std::string message, Json::Value details)
{
    ValidationError err;
    err.code = "bad_request";
    err.message = std::move(message);
    err.details = std::move(details);
    err.status = drogon::k400BadRequest;
    return err;
}

ValidationError makeConflictError(std::string message, Json::Value details)
{
    ValidationError err;
    err.code = "conflict";
    err.message = std::move(message);
    err.details = std::move(details);
    err.status = drogon::k409Conflict;
    return err;
}

ValidationError makeNotFoundError(std::string message, Json::Value details)
{
    ValidationError err;
    err.code = "not_found";
    err.message = std::move(message);
    err.details = std::move(details);
    err.status = drogon::k404NotFound;
    return err;
}

std::optional<ValidationError> validateTextFields(const Json::Value &fields,
                                                  const Json::Value &columnsMeta,
                                                  const std::string &tableName)
{
    const std::unordered_set<std::string> textColumns = rowadd::collectTextColumns(columnsMeta);
    for (const auto &fieldName : fields.getMemberNames())
    {
        if (textColumns.find(fieldName) == textColumns.end())
        {
            continue;
        }
        const auto issue = rowadd::validateTextValue(fieldName, fields[fieldName]);
        if (!issue)
        {
            continue;
        }
        ValidationError err = makeBadRequestError(issue->message, issue->details);
        err.details["table"] = tableName;
        return err;
    }
    return std::nullopt;
}

drogon::Task<std::optional<ValidationError>> resolveLinkedEntities(const int64_t toolGlobalId,
                                                                   const int64_t insertGlobalId,
                                                                   LinkedEntity &toolEntity,
                                                                   LinkedEntity &insertEntity)
{
    if (toolGlobalId == insertGlobalId)
    {
        Json::Value details(Json::objectValue);
        details["tool_global_id"] = static_cast<Json::Int64>(toolGlobalId);
        details["insert_global_id"] = static_cast<Json::Int64>(insertGlobalId);
        co_return makeBadRequestError("Invalid payload: tool_global_id and insert_global_id must differ",
                                      std::move(details));
    }

    if (auto err = co_await resolveLinkedEntity(toolGlobalId, true, toolEntity))
    {
        co_return err;
    }
    if (auto err = co_await resolveLinkedEntity(insertGlobalId, false, insertEntity))
    {
        co_return err;
    }

    if (!isAllowedDomainPair(toolEntity.objectType, insertEntity.objectType))
    {
        Json::Value details(Json::objectValue);
        details["tool_global_id"] = static_cast<Json::Int64>(toolGlobalId);
        details["insert_global_id"] = static_cast<Json::Int64>(insertGlobalId);
        details["tool_object_type"] = toolEntity.objectType;
        details["insert_object_type"] = insertEntity.objectType;
        co_return makeBadRequestError("Invalid payload: tool and insert object types are incompatible",
                                      std::move(details));
    }

    co_return std::nullopt;
}

drogon::Task<std::optional<ValidationError>> ensureNoActiveDuplicate(
    const int64_t toolGlobalId,
    const int64_t insertGlobalId,
    const std::optional<std::string> &seatCode,
    const std::optional<std::string> &insertRole,
    const std::optional<int64_t> excludeRowId)
{
    auto dbClient = drogon::app().getDbClient("default");
    std::string sql =
        "SELECT id FROM public.tool_insert_compatibility_catalog "
        "WHERE tool_global_id = $1 "
        "AND insert_global_id = $2 "
        "AND coalesce(seat_code, '') = $3 "
        "AND insert_role = $4 "
        "AND is_deleted = false";

    if (excludeRowId.has_value())
    {
        sql += " AND id <> $5";
    }
    sql += " LIMIT 1";

    auto binder = (*dbClient << sql);
    binder << toolGlobalId;
    binder << insertGlobalId;
    binder << normalizedSeatCode(seatCode);
    binder << effectiveInsertRole(insertRole);
    if (excludeRowId.has_value())
    {
        binder << *excludeRowId;
    }

    const auto rows = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
    if (!rows.empty())
    {
        Json::Value details(Json::objectValue);
        details["tool_global_id"] = static_cast<Json::Int64>(toolGlobalId);
        details["insert_global_id"] = static_cast<Json::Int64>(insertGlobalId);
        details["insert_role"] = effectiveInsertRole(insertRole);
        if (seatCode.has_value())
        {
            details["seat_code"] = *seatCode;
        }
        else
        {
            details["seat_code"] = Json::nullValue;
        }
        details["existingRowId"] = static_cast<Json::Int64>(rows.front()["id"].as<int64_t>());
        co_return makeConflictError("Compatibility already exists", std::move(details));
    }

    co_return std::nullopt;
}

drogon::Task<std::optional<ValidationError>> loadExistingRowState(const int64_t rowId,
                                                                  ExistingRowState &outState)
{
    auto dbClient = drogon::app().getDbClient("default");
    const auto rows = co_await dbClient->execSqlCoro(
        "SELECT tool_global_id, insert_global_id, insert_role, seat_code, is_deleted "
        "FROM public.tool_insert_compatibility_catalog WHERE id = $1",
        rowId);

    Json::Value details(Json::objectValue);
    details["rowId"] = static_cast<Json::Int64>(rowId);

    if (rows.empty())
    {
        co_return makeNotFoundError("Compatibility row not found for update", std::move(details));
    }

    const auto &row = rows.front();
    if (!row["is_deleted"].isNull() && row["is_deleted"].as<bool>())
    {
        details["isDeleted"] = true;
        co_return makeNotFoundError("Compatibility row not found for update", std::move(details));
    }

    outState.rowId = rowId;
    outState.toolGlobalId = row["tool_global_id"].as<int64_t>();
    outState.insertGlobalId = row["insert_global_id"].as<int64_t>();
    outState.insertRole = row["insert_role"].as<std::string>();
    if (!row["seat_code"].isNull())
    {
        outState.seatCode = row["seat_code"].as<std::string>();
    }
    else
    {
        outState.seatCode.reset();
    }

    co_return std::nullopt;
}
} // namespace toolinsertcompat
