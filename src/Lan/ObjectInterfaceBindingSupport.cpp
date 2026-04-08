#include "Lan/ObjectInterfaceBindingSupport.h"

#include "Lan/RowAdd/RowValidationGuards.h"

#include <drogon/drogon.h>

#include <cctype>
#include <limits>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace
{
const std::set<std::string> kWritableFields = {
    "owner_global_id",
    "interface_id",
    "role",
    "is_primary",
    "notes"};

const std::set<std::string> kServerManagedFields = {
    "id",
    "owner_object_type",
    "owner_name",
    "interface_name",
    "is_deleted",
    "deleted_at",
    "created_at",
    "updated_at"};

const std::unordered_map<std::string, std::string> kAllowedOwnerObjectTypes = {
    {"milling_tool", "milling_tool_catalog"},
    {"special_milling_tool", "special_milling_tool_catalog"},
    {"drilling_tool", "drilling_tool_catalog"},
    {"thread_milling_tool", "thread_milling_tool_catalog"},
    {"reamer_tool", "reamer_tool_catalog"},
    {"countersink_tool", "countersink_tool_catalog"},
    {"counterbore_tool", "counterbore_tool_catalog"},
    {"tap_tool", "tap_tool_catalog"},
    {"spindle_tool_holder", "spindle_tool_holder_catalog"},
    {"spindle_collet", "spindle_collet_catalog"},
    {"spindle_arbor", "spindle_arbor_catalog"},
    {"spindle_adapter", "spindle_adapter_catalog"}};

const std::unordered_map<std::string, std::string> kRoleAliases = {
    {"in", "in"},
    {"input", "in"},
    {"вход", "in"},
    {"out", "out"},
    {"output", "out"},
    {"выход", "out"}};

constexpr std::string_view kRestoreBlockedByDeletedParentErrorPrefix =
    "Cannot restore object_interface_binding:";

struct OwnerReference
{
    int64_t globalId = 0;
    int64_t objectId = 0;
    std::string objectType;
    std::string tableName;
};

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

std::optional<std::string> ownerTableNameForObjectType(const std::string &objectType)
{
    const auto it = kAllowedOwnerObjectTypes.find(objectType);
    if (it == kAllowedOwnerObjectTypes.end())
    {
        return std::nullopt;
    }
    return it->second;
}
} // namespace

namespace objectinterfacebinding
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
        const auto raw = value.asUInt64();
        if (raw > static_cast<Json::UInt64>(std::numeric_limits<int64_t>::max()))
        {
            return false;
        }
        out = static_cast<int64_t>(raw);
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
            const std::string text = value.asString();
            const long long parsed = std::stoll(text, &idx, 10);
            if (idx != text.size() || parsed <= 0)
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

std::optional<std::string> normalizeRole(const std::string_view value)
{
    std::string normalized;
    normalized.reserve(value.size());
    for (const char ch : value)
    {
        const auto uch = static_cast<unsigned char>(ch);
        if (uch <= 0x7F)
        {
            normalized.push_back(static_cast<char>(std::tolower(uch)));
        }
        else
        {
            normalized.push_back(ch);
        }
    }

    const auto it = kRoleAliases.find(normalized);
    if (it == kRoleAliases.end())
    {
        return std::nullopt;
    }
    return it->second;
}

bool isAllowedRole(const std::string &value)
{
    return normalizeRole(value).has_value();
}

bool isActiveDuplicateConstraintError(const std::string &dbError)
{
    return dbError.find(kActiveUniqueIndexName) != std::string::npos ||
           dbError.find("duplicate key value violates unique constraint") != std::string::npos;
}

bool isInterfaceDeleteRestrictedError(const std::string &dbError)
{
    return dbError.find("object_interface_binding_interface_id_fk") != std::string::npos;
}

bool isRestoreBlockedByDeletedParentError(const std::string &dbError)
{
    return dbError.find(std::string(kRestoreBlockedByDeletedParentErrorPrefix)) != std::string::npos;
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

drogon::Task<std::optional<ValidationError>> resolveOwnerReference(const int64_t ownerGlobalId,
                                                                   OwnerReference &outRef)
{
    auto dbClient = drogon::app().getDbClient("default");

    const auto ownerRows = co_await dbClient->execSqlCoro(
        "SELECT object_type, object_id FROM public.global_object_registry WHERE global_id = $1",
        ownerGlobalId);
    if (ownerRows.empty())
    {
        Json::Value details(Json::objectValue);
        details["field"] = "owner_global_id";
        details["owner_global_id"] = static_cast<Json::Int64>(ownerGlobalId);
        co_return makeBadRequestError(
            "Invalid payload: owner_global_id is not registered in global_object_registry",
            std::move(details));
    }

    const auto &ownerRow = ownerRows.front();
    outRef.globalId = ownerGlobalId;
    outRef.objectType = ownerRow["object_type"].as<std::string>();
    outRef.objectId = ownerRow["object_id"].as<int64_t>();

    const auto ownerTable = ownerTableNameForObjectType(outRef.objectType);
    if (!ownerTable)
    {
        Json::Value details(Json::objectValue);
        details["field"] = "owner_global_id";
        details["owner_global_id"] = static_cast<Json::Int64>(ownerGlobalId);
        details["owner_object_type"] = outRef.objectType;
        details["owner_object_id"] = static_cast<Json::Int64>(outRef.objectId);
        co_return makeBadRequestError(
            "Invalid payload: owner_global_id points to unsupported object type",
            std::move(details));
    }

    outRef.tableName = *ownerTable;
    if (!isSafeIdentifier(outRef.tableName))
    {
        throw std::runtime_error("Unsafe owner table name: " + outRef.tableName);
    }

    const std::string sql =
        "SELECT is_deleted FROM public." + quoteIdent(outRef.tableName) + " WHERE id = $1";
    const auto objectRows = co_await dbClient->execSqlCoro(sql, outRef.objectId);
    if (objectRows.empty())
    {
        Json::Value details(Json::objectValue);
        details["field"] = "owner_global_id";
        details["owner_global_id"] = static_cast<Json::Int64>(ownerGlobalId);
        details["owner_object_type"] = outRef.objectType;
        details["owner_table"] = outRef.tableName;
        details["owner_object_id"] = static_cast<Json::Int64>(outRef.objectId);
        co_return makeBadRequestError(
            "Invalid payload: owner_global_id points to missing owner object",
            std::move(details));
    }

    if (!objectRows.front()["is_deleted"].isNull() && objectRows.front()["is_deleted"].as<bool>())
    {
        Json::Value details(Json::objectValue);
        details["field"] = "owner_global_id";
        details["owner_global_id"] = static_cast<Json::Int64>(ownerGlobalId);
        details["owner_object_type"] = outRef.objectType;
        details["owner_table"] = outRef.tableName;
        details["owner_object_id"] = static_cast<Json::Int64>(outRef.objectId);
        co_return makeBadRequestError(
            "Invalid payload: owner object is soft deleted",
            std::move(details));
    }

    co_return std::nullopt;
}

drogon::Task<std::optional<ValidationError>> resolveCreateReferences(const int64_t ownerGlobalId,
                                                                     const int64_t interfaceId)
{
    OwnerReference ownerRef;
    if (auto err = co_await resolveOwnerReference(ownerGlobalId, ownerRef))
    {
        co_return err;
    }

    auto dbClient = drogon::app().getDbClient("default");
    const auto interfaceRows = co_await dbClient->execSqlCoro(
        "SELECT is_deleted FROM public.interface_catalog WHERE id = $1",
        interfaceId);
    if (interfaceRows.empty())
    {
        Json::Value details(Json::objectValue);
        details["field"] = "interface_id";
        details["interface_id"] = static_cast<Json::Int64>(interfaceId);
        co_return makeBadRequestError("Invalid payload: interface_id does not exist", std::move(details));
    }
    if (!interfaceRows.front()["is_deleted"].isNull() && interfaceRows.front()["is_deleted"].as<bool>())
    {
        Json::Value details(Json::objectValue);
        details["field"] = "interface_id";
        details["interface_id"] = static_cast<Json::Int64>(interfaceId);
        co_return makeBadRequestError("Invalid payload: interface_id is soft deleted", std::move(details));
    }

    co_return std::nullopt;
}

drogon::Task<std::optional<ValidationError>> ensureNoActiveDuplicate(
    const int64_t ownerGlobalId,
    const int64_t interfaceId,
    const std::string &role,
    const std::optional<int64_t> excludeRowId)
{
    auto dbClient = drogon::app().getDbClient("default");
    std::string sql =
        "SELECT id FROM public.object_interface_binding "
        "WHERE owner_global_id = $1 "
        "AND interface_id = $2 "
        "AND role = $3 "
        "AND is_deleted = false";

    if (excludeRowId.has_value())
    {
        sql += " AND id <> $4";
    }
    sql += " LIMIT 1";

    auto binder = (*dbClient << sql);
    binder << ownerGlobalId;
    binder << interfaceId;
    binder << role;
    if (excludeRowId.has_value())
    {
        binder << *excludeRowId;
    }

    const auto rows = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
    if (!rows.empty())
    {
        Json::Value details(Json::objectValue);
        details["owner_global_id"] = static_cast<Json::Int64>(ownerGlobalId);
        details["interface_id"] = static_cast<Json::Int64>(interfaceId);
        details["role"] = role;
        details["existingRowId"] = static_cast<Json::Int64>(rows.front()["id"].as<int64_t>());
        co_return makeConflictError("Object interface binding already exists", std::move(details));
    }

    co_return std::nullopt;
}

drogon::Task<std::optional<ValidationError>> loadExistingRowState(const int64_t rowId,
                                                                  ExistingRowState &outState)
{
    auto dbClient = drogon::app().getDbClient("default");
    const auto rows = co_await dbClient->execSqlCoro(
        "SELECT owner_global_id, interface_id, role, is_deleted "
        "FROM public.object_interface_binding WHERE id = $1",
        rowId);

    Json::Value details(Json::objectValue);
    details["rowId"] = static_cast<Json::Int64>(rowId);

    if (rows.empty())
    {
        co_return makeNotFoundError("Object interface binding row not found", std::move(details));
    }

    const auto &row = rows.front();
    if (!row["is_deleted"].isNull() && row["is_deleted"].as<bool>())
    {
        details["isDeleted"] = true;
        co_return makeNotFoundError("Object interface binding row not found", std::move(details));
    }

    outState.rowId = rowId;
    outState.ownerGlobalId = row["owner_global_id"].as<int64_t>();
    outState.interfaceId = row["interface_id"].as<int64_t>();
    outState.role = row["role"].as<std::string>();

    co_return std::nullopt;
}
} // namespace objectinterfacebinding
