#include "Lan/RowAdd/TechProcessVersionsPlanner.h"
#include "Lan/RowAdd/RowValidationGuards.h"

#include "Lan/allTableList.h"
#include "Loger/Logger.h"
#include "TableInfoCache.h"

#include <drogon/drogon.h>

#include <cctype>
#include <functional>
#include <set>
#include <stdexcept>
#include <unordered_set>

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

bool isPositiveVersionNumber(const Json::Value &value)
{
    if (value.isInt64())
    {
        return value.asInt64() > 0;
    }
    if (value.isUInt64())
    {
        return value.asUInt64() > 0;
    }
    if (value.isInt())
    {
        return value.asInt() > 0;
    }
    if (value.isUInt())
    {
        return value.asUInt() > 0;
    }
    if (value.isString())
    {
        try
        {
            size_t idx = 0;
            const std::string s = value.asString();
            const long long parsed = std::stoll(s, &idx, 10);
            return idx == s.size() && parsed > 0;
        }
        catch (...)
        {
            return false;
        }
    }
    return false;
}
} // namespace

TechProcessVersionsPlanner::TechProcessVersionsPlanner(std::string tableName, std::string schema)
    : tableName_(std::move(tableName)),
      baseTable_(resolveBaseTable(tableName_)),
      schema_(std::move(schema))
{
}

drogon::Task<std::optional<ValidationError>> TechProcessVersionsPlanner::validate(const RowController::ParsedRequest &parsed) const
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

    static const std::set<std::string> kWritableFields = {
        "techc_process_id",
        "versionname_num",
        "revision",
        "status",
        "change_reason",
        "change_summary",
        "effective_from",
        "effective_to",
        "approved_by",
        "approved_at",
        "notes"};
    static const std::set<std::string> kIgnoredFields = {
        "id",
        "file_version_quantity",
        "is_deleted",
        "deleted_at",
        "created_at",
        "updated_at"};

    const Json::Value &fields = payload["fields"];
    const Json::Value &types = payload["types"];

    auto cache = drogon::app().getPlugin<TableInfoCache>();
    if (!cache)
    {
        LOG_ERROR("TechProcessVersionsPlanner: TableInfoCache is not initialized");
        throw std::runtime_error("TableInfoCache is not initialized");
    }
    auto colsPtr = co_await cache->getColumns(payloadTable);
    if (!colsPtr || !colsPtr->isArray())
    {
        LOG_ERROR("TechProcessVersionsPlanner: TableInfoCache returned invalid columns");
        throw std::runtime_error("TableInfoCache returned invalid columns");
    }
    const std::unordered_set<std::string> textColumns = rowadd::collectTextColumns(*colsPtr);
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
        err.code = "bad_request";
        err.message = issue->message;
        err.details = issue->details;
        err.details["table"] = payloadTable;
        co_return err;
    }

    for (const auto &key : fields.getMemberNames())
    {
        if (kWritableFields.find(key) == kWritableFields.end() &&
            kIgnoredFields.find(key) == kIgnoredFields.end())
        {
            err.code = "bad_request";
            err.message = "Invalid payload: unknown or forbidden field: " + key;
            co_return err;
        }
    }
    for (const auto &key : types.getMemberNames())
    {
        if (kWritableFields.find(key) == kWritableFields.end() &&
            kIgnoredFields.find(key) == kIgnoredFields.end())
        {
            err.code = "bad_request";
            err.message = "Invalid payload: unknown or forbidden type key: " + key;
            co_return err;
        }
    }

    if (!fields.isMember("techc_process_id") || fields["techc_process_id"].isNull())
    {
        err.code = "bad_request";
        err.message = "Invalid payload: techc_process_id is required";
        co_return err;
    }
    if (!fields.isMember("versionname_num") || fields["versionname_num"].isNull())
    {
        err.code = "bad_request";
        err.message = "Invalid payload: versionname_num is required";
        co_return err;
    }
    if (!fields.isMember("revision") || fields["revision"].isNull() ||
        (fields["revision"].isString() && fields["revision"].asString().empty()))
    {
        err.code = "bad_request";
        err.message = "Invalid payload: revision is required";
        co_return err;
    }
    if (!isPositiveVersionNumber(fields["versionname_num"]))
    {
        err.code = "bad_request";
        err.message = "Invalid payload: versionname_num must be positive integer";
        co_return err;
    }

    for (const auto &key : fields.getMemberNames())
    {
        if (!types.isMember(key))
        {
            err.code = "bad_request";
            err.message = "Invalid payload: types missing key for field: " + key;
            co_return err;
        }
    }

    if (fields.isMember("effective_from") && !fields["effective_from"].isNull() &&
        fields.isMember("effective_to") && !fields["effective_to"].isNull())
    {
        try
        {
            auto dbClient = drogon::app().getDbClient("default");
            auto binder = (*dbClient << "SELECT ($1::timestamptz < $2::timestamptz) AS is_valid");
            rowadd::bindJsonValue(binder, fields["effective_from"]);
            rowadd::bindJsonValue(binder, fields["effective_to"]);
            const auto rows = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
            if (rows.empty() || !rows[0]["is_valid"].as<bool>())
            {
                err.code = "bad_request";
                err.message = "Invalid payload: effective_to must be greater than effective_from";
                co_return err;
            }
        }
        catch (const std::exception &)
        {
            err.code = "bad_request";
            err.message = "Invalid payload: effective_from/effective_to must be valid timestamptz";
            co_return err;
        }
    }

    co_return std::nullopt;
}

drogon::Task<int64_t> TechProcessVersionsPlanner::insertBaseRow(
    const RowController::ParsedRequest &parsed,
    const std::shared_ptr<drogon::orm::Transaction> &trans) const
{
    if (!isSafeIdentifier(schema_) || !isSafeIdentifier(baseTable_))
    {
        LOG_ERROR("TechProcessVersionsPlanner: unsafe schema/table name");
        throw std::runtime_error("Unsafe schema/table name");
    }

    const Json::Value &payload = parsed.payload;
    const Json::Value &fields = payload["fields"];
    if (!fields.isObject())
    {
        LOG_ERROR("TechProcessVersionsPlanner: invalid payload, fields must be object");
        throw std::runtime_error("Invalid payload: fields must be object");
    }

    std::vector<std::string> columns;
    std::vector<std::function<void(drogon::orm::internal::SqlBinder &)>> binders;
    for (const auto &name : fields.getMemberNames())
    {
        if (name == "id" ||
            name == "file_version_quantity" ||
            name == "is_deleted" ||
            name == "deleted_at" ||
            name == "created_at" ||
            name == "updated_at")
        {
            continue;
        }
        if (!isSafeIdentifier(name))
        {
            LOG_ERROR(std::string("TechProcessVersionsPlanner: unsafe column name: ") + name);
            throw std::runtime_error("Unsafe column name: " + name);
        }
        columns.push_back(name);
        const Json::Value v = fields[name];
        binders.push_back([v](drogon::orm::internal::SqlBinder &binder) { rowadd::bindJsonValue(binder, v); });
    }

    std::string sql;
    if (columns.empty())
    {
        sql = "INSERT INTO " + quoteIdent(schema_) + "." + quoteIdent(baseTable_) + " DEFAULT VALUES RETURNING id";
    }
    else
    {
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
        sql = "INSERT INTO " + quoteIdent(schema_) + "." + quoteIdent(baseTable_) + " (" + colsSql +
              ") VALUES (" + valsSql + ") RETURNING id";
    }

    auto binder = (*trans << sql);
    for (const auto &bind : binders)
    {
        bind(binder);
    }
    const auto result = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
    if (result.empty())
    {
        LOG_ERROR("TechProcessVersionsPlanner: insert did not return id");
        throw std::runtime_error("Insert did not return id");
    }

    co_return result[0]["id"].as<int64_t>();
}

RowWritePlan TechProcessVersionsPlanner::buildWritePlan(
    int64_t,
    const RowController::ParsedRequest &parsed,
    const std::unordered_map<std::string, std::string> &,
    const MinioClient::Config &) const
{
    RowWritePlan plan;
    (void)parsed;
    return plan;
}
