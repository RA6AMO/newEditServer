#include "Lan/RowAdd/ObjectInterfaceBindingPlanner.h"

#include "Lan/ObjectInterfaceBindingSupport.h"
#include "Lan/RowAdd/RowValidationGuards.h"
#include "Lan/RowAdd/RowWriteService.h"
#include "Lan/allTableList.h"
#include "TableInfoCache.h"

#include <drogon/orm/Exception.h>

#include <cctype>
#include <stdexcept>
#include <utility>

namespace
{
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
} // namespace

ObjectInterfaceBindingPlanner::ObjectInterfaceBindingPlanner(std::string tableName, std::string schema)
    : tableName_(std::move(tableName)),
      baseTable_(resolveBaseTable(tableName_)),
      schema_(std::move(schema))
{
}

drogon::Task<std::optional<ValidationError>>
ObjectInterfaceBindingPlanner::validate(const RowController::ParsedRequest &parsed) const
{
    const Json::Value &payload = parsed.payload;
    if (!payload.isObject() || !payload.isMember("table") || !payload["table"].isString())
    {
        co_return objectinterfacebinding::makeBadRequestError("Invalid payload: missing table");
    }

    const std::string payloadTable = payload["table"].asString();
    const std::string payloadBaseTable = resolveBaseTable(payloadTable);
    if (payloadBaseTable != baseTable_)
    {
        co_return objectinterfacebinding::makeBadRequestError("Invalid payload: unexpected table");
    }

    if (!parsed.attachments.empty())
    {
        co_return objectinterfacebinding::makeBadRequestError(
            "Invalid payload: attachments are not supported for this table");
    }

    if (!payload.isMember("fields") || !payload["fields"].isObject())
    {
        co_return objectinterfacebinding::makeBadRequestError("Invalid payload: fields must be object");
    }
    if (!payload.isMember("types") || !payload["types"].isObject())
    {
        co_return objectinterfacebinding::makeBadRequestError("Invalid payload: types must be object");
    }

    auto cache = drogon::app().getPlugin<TableInfoCache>();
    if (!cache)
    {
        throw std::runtime_error("TableInfoCache is not initialized");
    }
    auto colsPtr = co_await cache->getColumns(payloadTable);
    if (!colsPtr || !colsPtr->isArray())
    {
        throw std::runtime_error("TableInfoCache returned invalid columns");
    }

    const Json::Value &fields = payload["fields"];
    const Json::Value &types = payload["types"];
    if (auto err = objectinterfacebinding::validateTextFields(fields, *colsPtr, payloadTable))
    {
        co_return err;
    }

    for (const auto &fieldName : fields.getMemberNames())
    {
        if (objectinterfacebinding::isServerManagedField(fieldName))
        {
            Json::Value details(Json::objectValue);
            details["field"] = fieldName;
            co_return objectinterfacebinding::makeBadRequestError(
                "Invalid payload: field is managed by server",
                std::move(details));
        }
        if (!objectinterfacebinding::isWritableField(fieldName))
        {
            Json::Value details(Json::objectValue);
            details["field"] = fieldName;
            co_return objectinterfacebinding::makeBadRequestError(
                "Invalid payload: unknown or forbidden field",
                std::move(details));
        }
        if (!objectinterfacebinding::isScalarOrNull(fields[fieldName]))
        {
            Json::Value details(Json::objectValue);
            details["field"] = fieldName;
            co_return objectinterfacebinding::makeBadRequestError(
                "Invalid payload: field value must be scalar or null",
                std::move(details));
        }
        if (!types.isMember(fieldName) || !types[fieldName].isString())
        {
            Json::Value details(Json::objectValue);
            details["field"] = fieldName;
            co_return objectinterfacebinding::makeBadRequestError(
                "Invalid payload: types missing string key for field",
                std::move(details));
        }
    }

    for (const auto &typeName : types.getMemberNames())
    {
        if (objectinterfacebinding::isServerManagedField(typeName))
        {
            Json::Value details(Json::objectValue);
            details["field"] = typeName;
            co_return objectinterfacebinding::makeBadRequestError(
                "Invalid payload: type key is managed by server",
                std::move(details));
        }
        if (!objectinterfacebinding::isWritableField(typeName))
        {
            Json::Value details(Json::objectValue);
            details["field"] = typeName;
            co_return objectinterfacebinding::makeBadRequestError(
                "Invalid payload: unknown or forbidden type key",
                std::move(details));
        }
        if (!types[typeName].isString())
        {
            Json::Value details(Json::objectValue);
            details["field"] = typeName;
            co_return objectinterfacebinding::makeBadRequestError(
                "Invalid payload: type value must be string",
                std::move(details));
        }
    }

    if (!fields.isMember("owner_global_id") || fields["owner_global_id"].isNull())
    {
        co_return objectinterfacebinding::makeBadRequestError(
            "Invalid payload: owner_global_id is required");
    }
    if (!fields.isMember("interface_id") || fields["interface_id"].isNull())
    {
        co_return objectinterfacebinding::makeBadRequestError(
            "Invalid payload: interface_id is required");
    }
    if (!fields.isMember("role") || fields["role"].isNull())
    {
        co_return objectinterfacebinding::makeBadRequestError("Invalid payload: role is required");
    }

    int64_t ownerGlobalId = 0;
    if (!objectinterfacebinding::parsePositiveInt64(fields["owner_global_id"], ownerGlobalId))
    {
        Json::Value details(Json::objectValue);
        details["field"] = "owner_global_id";
        co_return objectinterfacebinding::makeBadRequestError(
            "Invalid payload: owner_global_id must be a positive integer",
            std::move(details));
    }

    int64_t interfaceId = 0;
    if (!objectinterfacebinding::parsePositiveInt64(fields["interface_id"], interfaceId))
    {
        Json::Value details(Json::objectValue);
        details["field"] = "interface_id";
        co_return objectinterfacebinding::makeBadRequestError(
            "Invalid payload: interface_id must be a positive integer",
            std::move(details));
    }

    if (!fields["role"].isString())
    {
        Json::Value details(Json::objectValue);
        details["field"] = "role";
        co_return objectinterfacebinding::makeBadRequestError(
            "Invalid payload: role must be one of supported values",
            std::move(details));
    }
    const auto normalizedRole = objectinterfacebinding::normalizeRole(fields["role"].asString());
    if (!normalizedRole)
    {
        Json::Value details(Json::objectValue);
        details["field"] = "role";
        co_return objectinterfacebinding::makeBadRequestError(
            "Invalid payload: role must be one of supported values",
            std::move(details));
    }

    if (fields.isMember("is_primary") &&
        (fields["is_primary"].isNull() || !fields["is_primary"].isBool()))
    {
        Json::Value details(Json::objectValue);
        details["field"] = "is_primary";
        co_return objectinterfacebinding::makeBadRequestError(
            "Invalid payload: is_primary must be boolean",
            std::move(details));
    }

    if (fields.isMember("notes") && !fields["notes"].isNull() && !fields["notes"].isString())
    {
        Json::Value details(Json::objectValue);
        details["field"] = "notes";
        co_return objectinterfacebinding::makeBadRequestError(
            "Invalid payload: notes must be string or null",
            std::move(details));
    }

    // The binding is valid only if both referenced entities exist and the role does not duplicate
    // another active binding for the same object/interface pair.
    if (auto err = co_await objectinterfacebinding::resolveCreateReferences(ownerGlobalId, interfaceId))
    {
        co_return err;
    }
    if (auto err = co_await objectinterfacebinding::ensureNoActiveDuplicate(
            ownerGlobalId, interfaceId, *normalizedRole))
    {
        co_return err;
    }

    co_return std::nullopt;
}

drogon::Task<int64_t> ObjectInterfaceBindingPlanner::insertBaseRow(
    const RowController::ParsedRequest &parsed,
    const std::shared_ptr<drogon::orm::Transaction> &trans) const
{
    if (!isSafeIdentifier(schema_) || !isSafeIdentifier(baseTable_))
    {
        throw std::runtime_error("Unsafe schema/table name");
    }

    const Json::Value &fields = parsed.payload["fields"];
    std::vector<std::string> columns;
    std::vector<std::function<void(drogon::orm::internal::SqlBinder &)>> binders;
    for (const auto &name : fields.getMemberNames())
    {
        if (!objectinterfacebinding::isWritableField(name))
        {
            continue;
        }
        if (!isSafeIdentifier(name))
        {
            throw std::runtime_error("Unsafe column name: " + name);
        }
        columns.push_back(name);
        const Json::Value value = fields[name];
        binders.push_back([name, value](drogon::orm::internal::SqlBinder &binder) {
            // Role aliases are normalized once so the DB always stores canonical `in` / `out`.
            if (name == "role" && value.isString())
            {
                if (const auto normalizedRole = objectinterfacebinding::normalizeRole(value.asString()))
                {
                    rowadd::bindJsonValue(binder, Json::Value(*normalizedRole));
                    return;
                }
            }
            rowadd::bindJsonValue(binder, value);
        });
    }

    std::string colsSql;
    std::string valsSql;
    for (size_t i = 0; i < columns.size(); ++i)
    {
        if (i > 0)
        {
            colsSql += ", ";
            valsSql += ", ";
        }
        colsSql += quoteIdent(columns[i]);
        valsSql += "$" + std::to_string(i + 1);
    }

    const std::string sql = "INSERT INTO " + quoteIdent(schema_) + "." + quoteIdent(baseTable_) +
                            " (" + colsSql + ") VALUES (" + valsSql + ") RETURNING id";

    auto binder = (*trans << sql);
    for (const auto &bind : binders)
    {
        bind(binder);
    }

    try
    {
        const auto result = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
        if (result.empty())
        {
            throw std::runtime_error("Insert did not return id");
        }
        co_return result[0]["id"].as<int64_t>();
    }
    catch (const drogon::orm::DrogonDbException &e)
    {
        const std::string dbError = e.base().what();
        if (objectinterfacebinding::isActiveDuplicateConstraintError(dbError))
        {
            Json::Value details(Json::objectValue);
            details["dbError"] = dbError;
            if (fields.isMember("owner_global_id"))
            {
                details["owner_global_id"] = fields["owner_global_id"];
            }
            if (fields.isMember("interface_id"))
            {
                details["interface_id"] = fields["interface_id"];
            }
            if (fields.isMember("role"))
            {
                details["role"] = fields["role"];
            }
            throw RowWriteError("conflict",
                                "Object interface binding already exists",
                                drogon::k409Conflict,
                                std::move(details));
        }
        throw;
    }
}

RowWritePlan ObjectInterfaceBindingPlanner::buildWritePlan(
    int64_t,
    const RowController::ParsedRequest &,
    const std::unordered_map<std::string, std::string> &,
    const MinioClient::Config &) const
{
    // Binding creation does not require any extra writes after the base INSERT.
    return RowWritePlan{};
}
