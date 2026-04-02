#include "Lan/CellUpdate/ToolInsertCompatibilityUpdatePlanner.h"

#include "Lan/CellUpdate/CellUpdateErrors.h"
#include "Lan/ToolInsertCompatibilitySupport.h"
#include "Lan/allTableList.h"
#include "Loger/Logger.h"
#include "TableInfoCache.h"

#include <drogon/drogon.h>
#include <drogon/orm/Exception.h>

#include <cctype>
#include <cmath>
#include <limits>
#include <stdexcept>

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

void bindJsonValue(drogon::orm::internal::SqlBinder &binder, const Json::Value &value)
{
    if (value.isNull())
    {
        binder << nullptr;
    }
    else if (value.isBool())
    {
        binder << value.asBool();
    }
    else if (value.isInt() || value.isInt64() || value.isUInt() || value.isUInt64() || value.isDouble())
    {
        binder << value.asString();
    }
    else if (value.isString())
    {
        binder << value.asString();
    }
    else
    {
        throw std::runtime_error("Invalid field value type: expected scalar");
    }
}

std::optional<int64_t> parseRowId(const Json::Value &payload)
{
    if (!payload.isObject() || !payload.isMember("rowId"))
    {
        return std::nullopt;
    }
    const Json::Value &v = payload["rowId"];
    if (v.isInt64())
    {
        return v.asInt64();
    }
    if (v.isUInt64())
    {
        return static_cast<int64_t>(v.asUInt64());
    }
    if (v.isInt())
    {
        return v.asInt();
    }
    if (v.isUInt())
    {
        return static_cast<int64_t>(v.asUInt());
    }
    if (v.isDouble())
    {
        const double d = v.asDouble();
        if (std::floor(d) == d)
        {
            return static_cast<int64_t>(d);
        }
        return std::nullopt;
    }
    if (v.isString())
    {
        try
        {
            size_t idx = 0;
            const std::string s = v.asString();
            const long long n = std::stoll(s, &idx, 10);
            if (idx == s.size())
            {
                return static_cast<int64_t>(n);
            }
        }
        catch (...)
        {
        }
    }
    return std::nullopt;
}
} // namespace

ToolInsertCompatibilityUpdatePlanner::ToolInsertCompatibilityUpdatePlanner(std::string tableName,
                                                                           std::string schema)
    : tableName_(std::move(tableName)),
      baseTable_(resolveBaseTable(tableName_)),
      schema_(std::move(schema))
{
}

drogon::Task<std::optional<ValidationError>>
ToolInsertCompatibilityUpdatePlanner::validate(const CellUpdateController::ParsedRequest &parsed) const
{
    const Json::Value &payload = parsed.payload;
    if (!payload.isObject())
    {
        co_return toolinsertcompat::makeBadRequestError("Invalid payload: expected object");
    }
    if (!payload.isMember("table") || !payload["table"].isString())
    {
        co_return toolinsertcompat::makeBadRequestError("Invalid payload: missing table");
    }
    if (!payload.isMember("dbName") || !payload["dbName"].isString())
    {
        co_return toolinsertcompat::makeBadRequestError("Invalid payload: missing dbName");
    }

    const std::string payloadTable = payload["table"].asString();
    const std::string payloadBaseTable = resolveBaseTable(payloadTable);
    if (payloadBaseTable != baseTable_)
    {
        co_return toolinsertcompat::makeBadRequestError("Invalid payload: unexpected table");
    }

    if (!parsed.attachments.empty())
    {
        co_return toolinsertcompat::makeBadRequestError(
            "Invalid payload: attachments are not supported for this table");
    }

    const auto rowIdOpt = parseRowId(payload);
    if (!rowIdOpt || *rowIdOpt <= 0)
    {
        co_return toolinsertcompat::makeBadRequestError("Invalid payload: missing or invalid rowId");
    }

    if (!payload.isMember("fields") || !payload["fields"].isObject())
    {
        co_return toolinsertcompat::makeBadRequestError("Invalid payload: fields must be object");
    }
    if (!payload.isMember("types") || !payload["types"].isObject())
    {
        co_return toolinsertcompat::makeBadRequestError("Invalid payload: types must be object");
    }

    const std::string dbName = payload["dbName"].asString();
    if (toolinsertcompat::isServerManagedField(dbName))
    {
        Json::Value details(Json::objectValue);
        details["dbName"] = dbName;
        co_return toolinsertcompat::makeBadRequestError(
            "Invalid payload: dbName is managed by server: " + dbName,
            std::move(details));
    }
    if (!toolinsertcompat::isWritableField(dbName))
    {
        Json::Value details(Json::objectValue);
        details["dbName"] = dbName;
        co_return toolinsertcompat::makeBadRequestError(
            "Invalid payload: unsupported dbName",
            std::move(details));
    }

    const Json::Value &fields = payload["fields"];
    const Json::Value &types = payload["types"];
    const auto fieldKeys = fields.getMemberNames();
    if (fieldKeys.size() != 1 || fieldKeys.front() != dbName)
    {
        Json::Value details(Json::objectValue);
        details["dbName"] = dbName;
        co_return toolinsertcompat::makeBadRequestError(
            "Invalid payload: fields must contain only dbName",
            std::move(details));
    }
    const auto typeKeys = types.getMemberNames();
    if (typeKeys.size() != 1 || typeKeys.front() != dbName || !types[dbName].isString())
    {
        Json::Value details(Json::objectValue);
        details["dbName"] = dbName;
        co_return toolinsertcompat::makeBadRequestError(
            "Invalid payload: types must contain only string dbName",
            std::move(details));
    }
    if (!toolinsertcompat::isScalarOrNull(fields[dbName]))
    {
        Json::Value details(Json::objectValue);
        details["dbName"] = dbName;
        co_return toolinsertcompat::makeBadRequestError(
            "Invalid payload: field value must be scalar or null",
            std::move(details));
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
    if (auto err = toolinsertcompat::validateTextFields(fields, *colsPtr, payloadTable))
    {
        co_return err;
    }

    toolinsertcompat::ExistingRowState currentRow;
    if (auto err = co_await toolinsertcompat::loadExistingRowState(*rowIdOpt, currentRow))
    {
        co_return err;
    }

    int64_t futureToolGlobalId = currentRow.toolGlobalId;
    int64_t futureInsertGlobalId = currentRow.insertGlobalId;
    std::optional<std::string> futureInsertRole = currentRow.insertRole;
    std::optional<std::string> futureSeatCode = currentRow.seatCode;

    const Json::Value &value = fields[dbName];
    if (dbName == "tool_global_id")
    {
        if (value.isNull() || !toolinsertcompat::parsePositiveInt64(value, futureToolGlobalId))
        {
            Json::Value details(Json::objectValue);
            details["dbName"] = dbName;
            co_return toolinsertcompat::makeBadRequestError(
                "Invalid payload: tool_global_id must be a positive integer",
                std::move(details));
        }
    }
    else if (dbName == "insert_global_id")
    {
        if (value.isNull() || !toolinsertcompat::parsePositiveInt64(value, futureInsertGlobalId))
        {
            Json::Value details(Json::objectValue);
            details["dbName"] = dbName;
            co_return toolinsertcompat::makeBadRequestError(
                "Invalid payload: insert_global_id must be a positive integer",
                std::move(details));
        }
    }
    else if (dbName == "insert_role")
    {
        if (value.isNull() || !value.isString())
        {
            Json::Value details(Json::objectValue);
            details["dbName"] = dbName;
            co_return toolinsertcompat::makeBadRequestError(
                "Invalid payload: insert_role must be one of supported values",
                std::move(details));
        }
        const auto normalizedInsertRole = toolinsertcompat::normalizeInsertRole(value.asString());
        if (!normalizedInsertRole)
        {
            Json::Value details(Json::objectValue);
            details["dbName"] = dbName;
            co_return toolinsertcompat::makeBadRequestError(
                "Invalid payload: insert_role must be one of supported values",
                std::move(details));
        }
        futureInsertRole = *normalizedInsertRole;
    }
    else if (dbName == "seat_code")
    {
        if (!value.isNull() && !value.isString())
        {
            Json::Value details(Json::objectValue);
            details["dbName"] = dbName;
            co_return toolinsertcompat::makeBadRequestError(
                "Invalid payload: seat_code must be string or null",
                std::move(details));
        }
        if (value.isString())
        {
            futureSeatCode = value.asString();
        }
        else
        {
            futureSeatCode.reset();
        }
    }
    else if (dbName == "positions_count")
    {
        if (!value.isNull())
        {
            int64_t positionsCount = 0;
            if (!toolinsertcompat::parsePositiveInt64(value, positionsCount) ||
                positionsCount > std::numeric_limits<int>::max())
            {
                Json::Value details(Json::objectValue);
                details["dbName"] = dbName;
                co_return toolinsertcompat::makeBadRequestError(
                    "Invalid payload: positions_count must be a positive integer",
                    std::move(details));
            }
        }
    }
    else if (dbName == "is_preferred")
    {
        if (value.isNull() || !value.isBool())
        {
            Json::Value details(Json::objectValue);
            details["dbName"] = dbName;
            co_return toolinsertcompat::makeBadRequestError(
                "Invalid payload: is_preferred must be boolean",
                std::move(details));
        }
    }
    else if (dbName == "compatibility_source" || dbName == "notes")
    {
        if (!value.isNull() && !value.isString())
        {
            Json::Value details(Json::objectValue);
            details["dbName"] = dbName;
            co_return toolinsertcompat::makeBadRequestError(
                "Invalid payload: text field must be string or null",
                std::move(details));
        }
    }

    toolinsertcompat::LinkedEntity toolEntity;
    toolinsertcompat::LinkedEntity insertEntity;
    if (auto err = co_await toolinsertcompat::resolveLinkedEntities(
            futureToolGlobalId, futureInsertGlobalId, toolEntity, insertEntity))
    {
        co_return err;
    }

    if (dbName == "tool_global_id" || dbName == "insert_global_id" ||
        dbName == "insert_role" || dbName == "seat_code")
    {
        if (auto err = co_await toolinsertcompat::ensureNoActiveDuplicate(
                futureToolGlobalId,
                futureInsertGlobalId,
                futureSeatCode,
                futureInsertRole,
                currentRow.rowId))
        {
            co_return err;
        }
    }

    co_return std::nullopt;
}

RowWritePlan ToolInsertCompatibilityUpdatePlanner::buildUpdatePlan(
    int64_t rowId,
    const CellUpdateController::ParsedRequest &parsed,
    const std::unordered_map<std::string, std::string> &,
    const MinioClient::Config &) const
{
    RowWritePlan plan;
    const Json::Value &payload = parsed.payload;
    const std::string dbName = payload["dbName"].asString();
    Json::Value fieldValue = payload["fields"][dbName];
    if (dbName == "insert_role" && fieldValue.isString())
    {
        if (const auto normalizedInsertRole = toolinsertcompat::normalizeInsertRole(fieldValue.asString()))
        {
            fieldValue = *normalizedInsertRole;
        }
    }

    DbOp op;
    op.debugName = "update_tool_insert_compatibility_cell";
    op.exec = [schema = schema_, table = baseTable_, dbName, rowId, fieldValue](
                  const std::shared_ptr<drogon::orm::Transaction> &trans, Json::Value &) -> drogon::Task<void> {
        if (!isSafeIdentifier(schema) || !isSafeIdentifier(table) || !isSafeIdentifier(dbName))
        {
            Json::Value details(Json::objectValue);
            details["table"] = table;
            details["dbName"] = dbName;
            throw CellUpdateError("bad_request",
                                  "Unsafe schema/table/column name",
                                  drogon::k400BadRequest,
                                  std::move(details));
        }

        const std::string sql = "UPDATE " + quoteIdent(schema) + "." + quoteIdent(table) +
                                " SET " + quoteIdent(dbName) + " = $1 "
                                "WHERE id = $2 AND is_deleted = false";

        auto binder = (*trans << sql);
        bindJsonValue(binder, fieldValue);
        binder << rowId;

        try
        {
            const auto result = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
            if (result.affectedRows() == 0)
            {
                Json::Value details(Json::objectValue);
                details["rowId"] = static_cast<Json::Int64>(rowId);
                details["dbName"] = dbName;
                throw CellUpdateError("not_found",
                                      "Compatibility row not found for update",
                                      drogon::k404NotFound,
                                      std::move(details));
            }
        }
        catch (const drogon::orm::DrogonDbException &e)
        {
            const std::string dbError = e.base().what();
            if (toolinsertcompat::isActiveDuplicateConstraintError(dbError))
            {
                Json::Value details(Json::objectValue);
                details["rowId"] = static_cast<Json::Int64>(rowId);
                details["dbName"] = dbName;
                details["value"] = fieldValue;
                details["dbError"] = dbError;
                Logger::instance().error(
                    "ToolInsertCompatibilityUpdatePlanner: duplicate compatibility update rejected: " + dbError);
                throw CellUpdateError("conflict",
                                      "Compatibility already exists",
                                      drogon::k409Conflict,
                                      std::move(details));
            }
            throw;
        }

        co_return;
    };
    plan.preUploadDbOps.push_back(std::move(op));
    return plan;
}
