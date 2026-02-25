#include "Lan/RowAdd/TechProcessPlanner.h"

#include "Lan/allTableList.h"
#include "Loger/Logger.h"

#include <drogon/drogon.h>

#include <cctype>
#include <functional>
#include <set>
#include <stdexcept>
#include <unordered_map>
#include <vector>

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
} // namespace

TechProcessPlanner::TechProcessPlanner(std::string tableName, std::string schema)
    : tableName_(std::move(tableName)),
      baseTable_(resolveBaseTable(tableName_)),
      schema_(std::move(schema))
{
}

drogon::Task<std::optional<ValidationError>> TechProcessPlanner::validate(const RowController::ParsedRequest &parsed) const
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
        "detail_global_id",
        "process_code",
        "name",
        "process_kind",
        "status",
        "notes",
        "created_at",
        "updated_at"};
    // Поля допустимы во входном payload, но игнорируются при INSERT.
    static const std::set<std::string> kIgnoredFields = {
        "id",
        "detail_id",
        "global_id",
        "version_of_process",
        "is_deleted",
        "deleted_at"};

    const Json::Value &fields = payload["fields"];
    const Json::Value &types = payload["types"];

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

    if (!fields.isMember("detail_global_id"))
    {
        err.code = "bad_request";
        err.message = "Invalid payload: detail_global_id is required";
        co_return err;
    }
    if (fields["detail_global_id"].isNull())
    {
        err.code = "bad_request";
        err.message = "Invalid payload: detail_global_id cannot be null";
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

    co_return std::nullopt;
}

drogon::Task<int64_t> TechProcessPlanner::insertBaseRow(const RowController::ParsedRequest &parsed,
                                                         const std::shared_ptr<drogon::orm::Transaction> &trans) const
{
    if (!isSafeIdentifier(schema_) || !isSafeIdentifier(baseTable_))
    {
        LOG_ERROR("TechProcessPlanner: unsafe schema/table name");
        throw std::runtime_error("Unsafe schema/table name");
    }

    const Json::Value &payload = parsed.payload;
    const Json::Value &fields = payload["fields"];
    if (!fields.isObject())
    {
        LOG_ERROR("TechProcessPlanner: invalid payload, fields must be object");
        throw std::runtime_error("Invalid payload: fields must be object");
    }

    std::vector<std::string> columns;
    std::vector<std::function<void(drogon::orm::internal::SqlBinder &)>> binders;
    for (const auto &name : fields.getMemberNames())
    {
        if (name == "id" ||
            name == "detail_id" ||
            name == "global_id" ||
            name == "version_of_process" ||
            name == "is_deleted" ||
            name == "deleted_at")
        {
            continue;
        }
        if (!isSafeIdentifier(name))
        {
            LOG_ERROR(std::string("TechProcessPlanner: unsafe column name: ") + name);
            throw std::runtime_error("Unsafe column name: " + name);
        }

        columns.push_back(name);
        const Json::Value v = fields[name];
        binders.push_back([v](drogon::orm::internal::SqlBinder &binder) { bindJsonValue(binder, v); });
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
        LOG_ERROR("TechProcessPlanner: insert did not return id");
        throw std::runtime_error("Insert did not return id");
    }

    co_return result[0]["id"].as<int64_t>();
}

RowWritePlan TechProcessPlanner::buildWritePlan(int64_t,
                                                const RowController::ParsedRequest &,
                                                const std::unordered_map<std::string, std::string> &,
                                                const MinioClient::Config &) const
{
    return RowWritePlan{};
}
