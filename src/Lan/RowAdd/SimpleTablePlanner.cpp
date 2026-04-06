#include "Lan/RowAdd/SimpleTablePlanner.h"

#include "Lan/RowAdd/RowValidationGuards.h"
#include "Lan/allTableList.h"
#include "Loger/Logger.h"
#include "TableInfoCache.h"

#include <algorithm>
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

struct SqlCommand
{
    std::string sql;
    std::vector<std::function<void(drogon::orm::internal::SqlBinder &)>> binders;
};

std::optional<ValidationError> validateTextFields(const Json::Value &fields,
                                                  const std::unordered_set<std::string> &textColumns,
                                                  const std::string &tableName)
{
    for (const auto &name : fields.getMemberNames())
    {
        if (textColumns.find(name) == textColumns.end())
        {
            continue;
        }
        const auto issue = rowadd::validateTextValue(name, fields[name]);
        if (!issue)
        {
            continue;
        }

        ValidationError err;
        err.code = "bad_request";
        err.message = issue->message;
        err.details = issue->details;
        err.details["table"] = tableName;
        return err;
    }
    return std::nullopt;
}

SqlCommand buildInsertCommand(const Json::Value &payload,
                              const std::string &schema,
                              const std::string &table)
{
    if (!isSafeIdentifier(schema) || !isSafeIdentifier(table))
    {
        LOG_ERROR("SimpleTablePlanner: unsafe schema/table name");
        throw std::runtime_error("Unsafe schema/table name");
    }

    const Json::Value &fields = payload["fields"];
    if (!fields.isObject())
    {
        throw std::runtime_error("Invalid payload: fields must be object");
    }

    std::vector<std::string> columns;
    std::vector<std::function<void(drogon::orm::internal::SqlBinder &)>> binders;
    for (const auto &name : fields.getMemberNames())
    {
        if (name == "id")
        {
            continue;
        }
        if (!isSafeIdentifier(name))
        {
            throw std::runtime_error("Unsafe column name: " + name);
        }
        columns.push_back(name);
        Json::Value value = fields[name];
        binders.push_back([value](drogon::orm::internal::SqlBinder &binder) {
            rowadd::bindJsonValue(binder, value);
        });
    }

    SqlCommand cmd;
    if (columns.empty())
    {
        cmd.sql = "INSERT INTO " + quoteIdent(schema) + "." + quoteIdent(table) +
                  " DEFAULT VALUES RETURNING id";
        return cmd;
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
    cmd.sql = "INSERT INTO " + quoteIdent(schema) + "." + quoteIdent(table) + " (" + colsSql +
              ") VALUES (" + valsSql + ") RETURNING id";
    cmd.binders = std::move(binders);
    return cmd;
}
} // namespace

SimpleTablePlanner::SimpleTablePlanner(std::string tableName,
                                       std::string schema,
                                       std::unordered_set<std::string> writableFields,
                                       std::unordered_set<std::string> serverManagedFields,
                                       std::unordered_set<std::string> ignoredInputFields,
                                       std::unordered_set<std::string> requiredNonNullFields,
                                       std::unordered_set<std::string> nonBlankTextFields)
    : tableName_(std::move(tableName)),
      baseTable_(resolveBaseTable(tableName_)),
      schema_(std::move(schema)),
      writableFields_(std::move(writableFields)),
      serverManagedFields_(std::move(serverManagedFields)),
      ignoredInputFields_(std::move(ignoredInputFields)),
      requiredNonNullFields_(std::move(requiredNonNullFields)),
      nonBlankTextFields_(std::move(nonBlankTextFields))
{
}

drogon::Task<std::optional<ValidationError>>
SimpleTablePlanner::validate(const RowController::ParsedRequest &parsed) const
{
    ValidationError err;
    const Json::Value &payload = parsed.payload;
    if (!payload.isObject() || !payload.isMember("table") || !payload["table"].isString())
    {
        err.code = "bad_request";
        err.message = "Invalid payload: missing table";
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

    if (!parsed.attachments.empty())
    {
        err.code = "bad_request";
        err.message = "Invalid payload: attachments are not supported for this table";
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
    if (colsPtr->empty())
    {
        err.code = "bad_request";
        err.message = "Invalid payload: unknown table or empty schema";
        co_return err;
    }

    const Json::Value &fields = payload["fields"];
    const Json::Value &types = payload["types"];
    if (const auto textErr = validateTextFields(fields, rowadd::collectTextColumns(*colsPtr), payloadTable))
    {
        co_return textErr;
    }

    // Required fields are checked before the rest of the whitelist so callers get a stable error.
    for (const auto &name : requiredNonNullFields_)
    {
        if (!fields.isMember(name) || fields[name].isNull())
        {
            err.code = "bad_request";
            err.message = "Invalid payload: required field is missing";
            err.details["field"] = name;
            co_return err;
        }
    }

    for (const auto &name : fields.getMemberNames())
    {
        if (ignoredInputFields_.find(name) != ignoredInputFields_.end())
        {
            continue;
        }
        if (serverManagedFields_.find(name) != serverManagedFields_.end())
        {
            err.code = "bad_request";
            err.message = "Invalid payload: field is managed by server";
            err.details["field"] = name;
            co_return err;
        }
        if (writableFields_.find(name) == writableFields_.end())
        {
            err.code = "bad_request";
            err.message = "Invalid payload: unknown or forbidden field";
            err.details["field"] = name;
            co_return err;
        }
        if (!types.isMember(name) || !types[name].isString())
        {
            err.code = "bad_request";
            err.message = "Invalid payload: types missing string key for field";
            err.details["field"] = name;
            co_return err;
        }
        if (!fields[name].isNull() && !fields[name].isString() && !fields[name].isBool() &&
            !fields[name].isInt() && !fields[name].isInt64() && !fields[name].isUInt() &&
            !fields[name].isUInt64() && !fields[name].isDouble())
        {
            err.code = "bad_request";
            err.message = "Invalid payload: field value must be scalar or null";
            err.details["field"] = name;
            co_return err;
        }
        if (nonBlankTextFields_.find(name) != nonBlankTextFields_.end() && fields[name].isString() &&
            isBlankAscii(fields[name].asString()))
        {
            err.code = "bad_request";
            err.message = "Invalid payload: text field must not be blank";
            err.details["field"] = name;
            co_return err;
        }
    }

    for (const auto &name : types.getMemberNames())
    {
        if (ignoredInputFields_.find(name) != ignoredInputFields_.end())
        {
            continue;
        }
        if (serverManagedFields_.find(name) != serverManagedFields_.end())
        {
            err.code = "bad_request";
            err.message = "Invalid payload: type key is managed by server";
            err.details["field"] = name;
            co_return err;
        }
        if (writableFields_.find(name) == writableFields_.end())
        {
            err.code = "bad_request";
            err.message = "Invalid payload: unknown or forbidden type key";
            err.details["field"] = name;
            co_return err;
        }
        if (!types[name].isString())
        {
            err.code = "bad_request";
            err.message = "Invalid payload: type value must be string";
            err.details["field"] = name;
            co_return err;
        }
    }

    co_return std::nullopt;
}

drogon::Task<int64_t> SimpleTablePlanner::insertBaseRow(
    const RowController::ParsedRequest &parsed,
    const std::shared_ptr<drogon::orm::Transaction> &trans) const
{
    Json::Value sanitizedPayload = parsed.payload;
    Json::Value sanitizedFields(Json::objectValue);
    const Json::Value &fields = parsed.payload["fields"];

    // Only explicitly allowed fields are forwarded into INSERT.
    for (const auto &name : fields.getMemberNames())
    {
        if (writableFields_.find(name) != writableFields_.end())
        {
            sanitizedFields[name] = fields[name];
        }
    }
    sanitizedPayload["fields"] = std::move(sanitizedFields);

    SqlCommand cmd = buildInsertCommand(sanitizedPayload, schema_, baseTable_);
    auto binder = (*trans << cmd.sql);
    for (const auto &bind : cmd.binders)
    {
        bind(binder);
    }
    const auto result = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
    if (result.empty())
    {
        throw std::runtime_error("Insert did not return id");
    }
    co_return result[0]["id"].as<int64_t>();
}

RowWritePlan SimpleTablePlanner::buildWritePlan(
    int64_t,
    const RowController::ParsedRequest &,
    const std::unordered_map<std::string, std::string> &,
    const MinioClient::Config &) const
{
    // This planner only writes the base row and does not schedule uploads or extra DB steps.
    return RowWritePlan{};
}
