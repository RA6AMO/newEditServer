#include "Lan/CellUpdate/SimpleTableUpdatePlanner.h"

#include "Lan/CellUpdate/CellUpdateErrors.h"
#include "Lan/RowAdd/RowValidationGuards.h"
#include "Lan/allTableList.h"
#include "TableInfoCache.h"

#include <algorithm>
#include <cctype>
#include <cmath>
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

bool isBlankAscii(const std::string &value)
{
    return std::all_of(value.begin(),
                       value.end(),
                       [](unsigned char ch) { return std::isspace(ch) != 0; });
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

SimpleTableUpdatePlanner::SimpleTableUpdatePlanner(std::string tableName,
                                                   std::string schema,
                                                   std::unordered_set<std::string> writableFields,
                                                   std::unordered_set<std::string> serverManagedFields,
                                                   std::unordered_set<std::string> requiredNonNullFields,
                                                   std::unordered_set<std::string> nonBlankTextFields)
    : tableName_(std::move(tableName)),
      baseTable_(resolveBaseTable(tableName_)),
      schema_(std::move(schema)),
      writableFields_(std::move(writableFields)),
      serverManagedFields_(std::move(serverManagedFields)),
      requiredNonNullFields_(std::move(requiredNonNullFields)),
      nonBlankTextFields_(std::move(nonBlankTextFields))
{
}

drogon::Task<std::optional<ValidationError>>
SimpleTableUpdatePlanner::validate(const CellUpdateController::ParsedRequest &parsed) const
{
    ValidationError err;
    const Json::Value &payload = parsed.payload;
    if (!payload.isObject())
    {
        err.code = "bad_request";
        err.message = "Invalid payload: expected object";
        co_return err;
    }
    if (!payload.isMember("table") || !payload["table"].isString())
    {
        err.code = "bad_request";
        err.message = "Invalid payload: missing table";
        co_return err;
    }
    if (!payload.isMember("dbName") || !payload["dbName"].isString())
    {
        err.code = "bad_request";
        err.message = "Invalid payload: missing dbName";
        co_return err;
    }

    const auto rowIdOpt = parseRowId(payload);
    if (!rowIdOpt || *rowIdOpt <= 0)
    {
        err.code = "bad_request";
        err.message = "Invalid payload: missing or invalid rowId";
        co_return err;
    }

    if (!payload.isMember("fields") || !payload["fields"].isObject())
    {
        err.code = "bad_request";
        err.message = "Invalid payload: fields must be object";
        co_return err;
    }
    if (!payload.isMember("types") || !payload["types"].isObject())
    {
        err.code = "bad_request";
        err.message = "Invalid payload: types must be object";
        co_return err;
    }

    if (!parsed.attachments.empty())
    {
        err.code = "bad_request";
        err.message = "Invalid payload: attachments are not supported for this table";
        co_return err;
    }

    const std::string payloadTable = payload["table"].asString();
    const std::string payloadBaseTable = resolveBaseTable(payloadTable);
    if (payloadBaseTable != baseTable_)
    {
        err.code = "bad_request";
        err.message = "Invalid payload: unexpected table";
        co_return err;
    }

    const std::string dbName = payload["dbName"].asString();
    if (serverManagedFields_.find(dbName) != serverManagedFields_.end())
    {
        err.code = "bad_request";
        err.message = "Invalid payload: dbName is managed by server";
        err.details["dbName"] = dbName;
        co_return err;
    }
    if (writableFields_.find(dbName) == writableFields_.end())
    {
        err.code = "bad_request";
        err.message = "Invalid payload: unsupported dbName";
        err.details["dbName"] = dbName;
        co_return err;
    }

    const Json::Value &fields = payload["fields"];
    const Json::Value &types = payload["types"];
    const auto fieldKeys = fields.getMemberNames();
    if (fieldKeys.size() != 1 || fieldKeys.front() != dbName)
    {
        err.code = "bad_request";
        err.message = "Invalid payload: fields must contain only dbName";
        err.details["dbName"] = dbName;
        co_return err;
    }
    const auto typeKeys = types.getMemberNames();
    if (typeKeys.size() != 1 || typeKeys.front() != dbName || !types[dbName].isString())
    {
        err.code = "bad_request";
        err.message = "Invalid payload: types must contain only string dbName";
        err.details["dbName"] = dbName;
        co_return err;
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

    const std::unordered_set<std::string> textColumns = rowadd::collectTextColumns(*colsPtr);
    for (const auto &fieldName : fields.getMemberNames())
    {
        if (textColumns.find(fieldName) != textColumns.end())
        {
            const auto issue = rowadd::validateTextValue(fieldName, fields[fieldName]);
            if (issue)
            {
                err.code = "bad_request";
                err.message = issue->message;
                err.details = issue->details;
                err.details["table"] = payloadTable;
                co_return err;
            }
        }
    }

    const Json::Value &value = fields[dbName];
    if (requiredNonNullFields_.find(dbName) != requiredNonNullFields_.end() && value.isNull())
    {
        err.code = "bad_request";
        err.message = "Invalid payload: field must not be null";
        err.details["dbName"] = dbName;
        co_return err;
    }
    if (!value.isNull() && !value.isString() && !value.isBool() &&
        !value.isInt() && !value.isInt64() && !value.isUInt() &&
        !value.isUInt64() && !value.isDouble())
    {
        err.code = "bad_request";
        err.message = "Invalid payload: field value must be scalar or null";
        err.details["dbName"] = dbName;
        co_return err;
    }
    if (nonBlankTextFields_.find(dbName) != nonBlankTextFields_.end() && value.isString() &&
        isBlankAscii(value.asString()))
    {
        err.code = "bad_request";
        err.message = "Invalid payload: text field must not be blank";
        err.details["dbName"] = dbName;
        co_return err;
    }

    co_return std::nullopt;
}

RowWritePlan SimpleTableUpdatePlanner::buildUpdatePlan(
    int64_t rowId,
    const CellUpdateController::ParsedRequest &parsed,
    const std::unordered_map<std::string, std::string> &,
    const MinioClient::Config &) const
{
    RowWritePlan plan;
    const Json::Value &payload = parsed.payload;
    const std::string dbName = payload["dbName"].asString();
    const Json::Value fieldValue = payload["fields"][dbName];

    DbOp op;
    op.debugName = "update_simple_table_cell";
    op.exec = [schema = schema_, table = baseTable_, dbName, rowId, fieldValue](
                  const std::shared_ptr<drogon::orm::Transaction> &trans, Json::Value &) -> drogon::Task<void> {
        if (!isSafeIdentifier(schema) || !isSafeIdentifier(table) || !isSafeIdentifier(dbName))
        {
            Json::Value details;
            details["table"] = table;
            details["dbName"] = dbName;
            throw CellUpdateError("bad_request",
                                  "Unsafe schema/table/column name",
                                  drogon::k400BadRequest,
                                  details);
        }

        // Simple tables update one column at a time and ignore already soft-deleted rows.
        const std::string sql = "UPDATE " + quoteIdent(schema) + "." + quoteIdent(table) +
                                " SET " + quoteIdent(dbName) + " = $1 "
                                "WHERE id = $2 AND is_deleted = false";

        auto binder = (*trans << sql);
        bindJsonValue(binder, fieldValue);
        binder << rowId;
        const auto result = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
        if (result.affectedRows() == 0)
        {
            Json::Value details;
            details["rowId"] = static_cast<Json::Int64>(rowId);
            details["dbName"] = dbName;
            throw CellUpdateError("not_found",
                                  "Row not found for update",
                                  drogon::k404NotFound,
                                  details);
        }
        co_return;
    };
    plan.preUploadDbOps.push_back(std::move(op));
    return plan;
}
