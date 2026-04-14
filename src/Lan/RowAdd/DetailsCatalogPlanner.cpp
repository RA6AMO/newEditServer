#include "Lan/RowAdd/DetailsCatalogPlanner.h"
#include "Lan/RowAdd/RowValidationGuards.h"

#include "Lan/allTableList.h"
#include "Loger/Logger.h"
#include "TableInfoCache.h"

#include <drogon/drogon.h>

#include <cctype>
#include <functional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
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

bool looksLikeUuid(const std::string &value)
{
    if (value.size() != 36)
    {
        return false;
    }
    for (size_t i = 0; i < value.size(); ++i)
    {
        const char c = value[i];
        if (i == 8 || i == 13 || i == 18 || i == 23)
        {
            if (c != '-')
            {
                return false;
            }
            continue;
        }
        if (!std::isxdigit(static_cast<unsigned char>(c)))
        {
            return false;
        }
    }
    return true;
}

void appendWarning(Json::Value &warnings, const std::string &code, const std::string &message, const Json::Value &details = Json::nullValue)
{
    Json::Value item(Json::objectValue);
    item["code"] = code;
    item["message"] = message;
    if (!details.isNull())
    {
        item["details"] = details;
    }
    warnings.append(item);
}

void appendDetailImageSlotPlan(RowWritePlan &plan,
                               int64_t rowId,
                               const std::string &schema,
                               const std::string &imagesTableName,
                               const std::string &fkColumn,
                               const std::string &dbName,
                               const std::vector<const AttachmentInput *> &attachments,
                               const std::unordered_map<std::string, std::string> &objectKeys,
                               const std::string &bucket)
{
    const AttachmentInput *big = nullptr;
    const AttachmentInput *small = nullptr;
    for (const auto *att : attachments)
    {
        if (att->role == "image")
        {
            big = att;
        }
        else if (att->role == "image_small")
        {
            small = att;
        }
    }

    if (big)
    {
        auto it = objectKeys.find(big->id);
        if (it != objectKeys.end())
        {
            plan.uploads.push_back(UploadOp{big->id, bucket, it->second, big->mimeType});
        }
    }
    if (small)
    {
        auto it = objectKeys.find(small->id);
        if (it != objectKeys.end())
        {
            plan.uploads.push_back(UploadOp{small->id, bucket, it->second, small->mimeType});
        }
    }

    if (!isSafeIdentifier(schema) || !isSafeIdentifier(imagesTableName) || !isSafeIdentifier(fkColumn))
    {
        LOG_ERROR("DetailsCatalogPlanner: unsafe image table identifier");
        throw std::runtime_error("Unsafe image table identifier");
    }
    const std::string imagesTable = quoteIdent(schema) + "." + quoteIdent(imagesTableName);
    const std::string fkCol = quoteIdent(fkColumn);
    const std::string sql =
        "INSERT INTO " + imagesTable +
        " (" + fkCol + ", slot, big_bucket, big_object_key, big_mime_type, big_size_bytes, "
        "small_bucket, small_object_key, small_mime_type, small_size_bytes, is_deleted, deleted_at) "
        "VALUES ($1,$2,$3,$4,$5,$6,$7,$8,$9,$10,false,NULL) "
        "ON CONFLICT (" + fkCol + ", slot) WHERE is_deleted = false DO UPDATE SET "
        "big_bucket = COALESCE(EXCLUDED.big_bucket, " + imagesTable + ".big_bucket), "
        "big_object_key = COALESCE(EXCLUDED.big_object_key, " + imagesTable + ".big_object_key), "
        "big_mime_type = COALESCE(EXCLUDED.big_mime_type, " + imagesTable + ".big_mime_type), "
        "big_size_bytes = COALESCE(EXCLUDED.big_size_bytes, " + imagesTable + ".big_size_bytes), "
        "small_bucket = COALESCE(EXCLUDED.small_bucket, " + imagesTable + ".small_bucket), "
        "small_object_key = COALESCE(EXCLUDED.small_object_key, " + imagesTable + ".small_object_key), "
        "small_mime_type = COALESCE(EXCLUDED.small_mime_type, " + imagesTable + ".small_mime_type), "
        "small_size_bytes = COALESCE(EXCLUDED.small_size_bytes, " + imagesTable + ".small_size_bytes), "
        "is_deleted = false, "
        "deleted_at = NULL, "
        "updated_at = now() "
        "RETURNING id";

    DbOp op;
    op.debugName = "upsert_detail_image_slot";
    op.exec = [rowId, dbName, bucket, big, small, objectKeys, sql](const std::shared_ptr<drogon::orm::Transaction> &trans, Json::Value &) -> drogon::Task<void> {
        std::string bigObjectKey;
        std::string bigMime;
        int64_t bigSize = 0;
        const bool hasBig = (big != nullptr);
        if (hasBig)
        {
            auto it = objectKeys.find(big->id);
            if (it != objectKeys.end())
            {
                bigObjectKey = it->second;
            }
            bigMime = big->mimeType;
            bigSize = static_cast<int64_t>(big->data.size());
        }

        std::string smallObjectKey;
        std::string smallMime;
        int64_t smallSize = 0;
        const bool hasSmall = (small != nullptr);
        if (hasSmall)
        {
            auto it = objectKeys.find(small->id);
            if (it != objectKeys.end())
            {
                smallObjectKey = it->second;
            }
            smallMime = small->mimeType;
            smallSize = static_cast<int64_t>(small->data.size());
        }

        auto binder = (*trans << sql);
        binder << rowId;
        binder << dbName;
        if (hasBig)
            binder << bucket;
        else
            binder << nullptr;
        if (!bigObjectKey.empty())
            binder << bigObjectKey;
        else
            binder << nullptr;
        if (!bigMime.empty())
            binder << bigMime;
        else
            binder << nullptr;
        if (hasBig)
            binder << bigSize;
        else
            binder << nullptr;
        if (hasSmall)
            binder << bucket;
        else
            binder << nullptr;
        if (!smallObjectKey.empty())
            binder << smallObjectKey;
        else
            binder << nullptr;
        if (!smallMime.empty())
            binder << smallMime;
        else
            binder << nullptr;
        if (hasSmall)
            binder << smallSize;
        else
            binder << nullptr;

        (void)co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
        co_return;
    };
    plan.postUploadDbOps.push_back(std::move(op));
}
} // namespace

DetailsCatalogPlanner::DetailsCatalogPlanner(std::string tableName, std::string schema)
    : tableName_(std::move(tableName)),
      baseTable_(resolveBaseTable(tableName_)),
      schema_(std::move(schema))
{
}

drogon::Task<std::optional<ValidationError>> DetailsCatalogPlanner::validate(const RowController::ParsedRequest &parsed) const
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
        LOG_ERROR("DetailsCatalogPlanner: TableInfoCache is not initialized");
        throw std::runtime_error("TableInfoCache is not initialized");
    }
    auto colsPtr = co_await cache->getColumns(payloadTable);
    if (!colsPtr || !colsPtr->isArray())
    {
        LOG_ERROR("DetailsCatalogPlanner: TableInfoCache returned invalid columns");
        throw std::runtime_error("TableInfoCache returned invalid columns");
    }
    if (colsPtr->empty())
    {
        err.code = "bad_request";
        err.message = "Invalid payload: unknown table or empty schema";
        co_return err;
    }

    std::unordered_map<std::string, bool> allowedColumns;
    const std::unordered_set<std::string> textColumns = rowadd::collectTextColumns(*colsPtr);
    for (const auto &c : *colsPtr)
    {
        if (c.isObject() && c.isMember("name") && c["name"].isString())
        {
            allowedColumns.emplace(c["name"].asString(), true);
        }
    }
    allowedColumns.emplace("id", true);

    auto validateObjectKeys = [&](const char *fieldName)
    {
        const Json::Value &obj = payload[fieldName];
        const auto names = obj.getMemberNames();
        for (const auto &k : names)
        {
            if (allowedColumns.find(k) == allowedColumns.end())
            {
                err.code = "bad_request";
                err.message = std::string("Invalid payload: unknown column in '") + fieldName + "': " + k;
                return false;
            }
        }
        return true;
    };
    if (!validateObjectKeys("fields"))
    {
        co_return err;
    }
    if (!validateObjectKeys("types"))
    {
        co_return err;
    }

    const Json::Value &fields = payload["fields"];
    const Json::Value &types = payload["types"];
    for (const auto &k : fields.getMemberNames())
    {
        if (textColumns.find(k) == textColumns.end())
        {
            continue;
        }
        const auto issue = rowadd::validateTextValue(k, fields[k]);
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
    for (const auto &k : fields.getMemberNames())
    {
        if (k == "id")
        {
            continue;
        }
        if (!types.isMember(k))
        {
            err.code = "bad_request";
            err.message = std::string("Invalid payload: types missing key for field: ") + k;
            co_return err;
        }
    }
    std::unordered_map<std::string, std::unordered_map<std::string, bool>> roleSeen;
    for (const auto &att : parsed.attachments)
    {
        if (!isSafeIdentifier(att.dbName))
        {
            err.code = "bad_request";
            err.message = "Invalid attachment dbName";
            err.details["dbName"] = att.dbName;
            co_return err;
        }
        if (att.dbName.rfind("image_", 0) != 0)
        {
            err.code = "bad_request";
            err.message = "Invalid attachment dbName: expected image_*";
            err.details["dbName"] = att.dbName;
            co_return err;
        }
        if (allowedColumns.find(att.dbName) == allowedColumns.end())
        {
            err.code = "bad_request";
            err.message = "Invalid attachment dbName: column not found";
            err.details["dbName"] = att.dbName;
            co_return err;
        }

        if (!types.isMember(att.dbName) || !types[att.dbName].isString())
        {
            err.code = "bad_request";
            err.message = "Invalid payload: types missing dbName for attachment";
            err.details["dbName"] = att.dbName;
            co_return err;
        }
        const std::string typeStr = types[att.dbName].asString();
        if (typeStr != "Image" && typeStr != "ImageWithLink")
        {
            err.code = "bad_request";
            err.message = "Invalid attachment type for dbName";
            err.details["dbName"] = att.dbName;
            err.details["type"] = typeStr;
            co_return err;
        }
        if (att.role != "image" && att.role != "image_small")
        {
            err.code = "bad_request";
            err.message = "Invalid attachment role";
            err.details["role"] = att.role;
            co_return err;
        }
        if (roleSeen[att.dbName][att.role])
        {
            err.code = "bad_request";
            err.message = "Duplicate attachment role for dbName";
            err.details["dbName"] = att.dbName;
            err.details["role"] = att.role;
            co_return err;
        }
        roleSeen[att.dbName][att.role] = true;
    }
    co_return std::nullopt;
}

drogon::Task<int64_t> DetailsCatalogPlanner::insertBaseRow(const RowController::ParsedRequest &parsed,
                                                            const std::shared_ptr<drogon::orm::Transaction> &trans) const
{
    Json::Value payload = parsed.payload;
    if (payload.isMember("fields") && payload["fields"].isObject())
    {
        Json::Value &fields = payload["fields"];
        const std::string payloadTable = payload.isMember("table") && payload["table"].isString()
                                             ? payload["table"].asString()
                                             : tableName_;
        const std::string payloadBase = resolveBaseTable(payloadTable);
        if (payloadBase == baseTable_ && payloadTable != payloadBase)
        {
            int tableId = 0;
            if (tryGetTableIdByName(payloadTable, tableId))
            {
                fields[kChildTypeIdColumn] = static_cast<Json::Int64>(tableId);
            }
        }
    }

    if (!isSafeIdentifier(schema_) || !isSafeIdentifier(baseTable_))
    {
        LOG_ERROR("DetailsCatalogPlanner: unsafe schema/table name");
        throw std::runtime_error("Unsafe schema/table name");
    }
    const Json::Value &fields = payload["fields"];
    if (!fields.isObject())
    {
        LOG_ERROR("DetailsCatalogPlanner: invalid payload, fields must be object");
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
            LOG_ERROR(std::string("DetailsCatalogPlanner: unsafe column name: ") + name);
            throw std::runtime_error("Unsafe column name: " + name);
        }
        columns.push_back(name);
        Json::Value v = fields[name];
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
        LOG_ERROR("DetailsCatalogPlanner: insert did not return id");
        throw std::runtime_error("Insert did not return id");
    }
    co_return result[0]["id"].as<int64_t>();
}

RowWritePlan DetailsCatalogPlanner::buildWritePlan(int64_t rowId,
                                                   const RowController::ParsedRequest &parsed,
                                                   const std::unordered_map<std::string, std::string> &objectKeys,
                                                   const MinioClient::Config &minioConfig) const
{
    RowWritePlan plan;
    const Json::Value &payload = parsed.payload;
    const Json::Value &types = payload.isMember("types") ? payload["types"] : Json::Value(Json::objectValue);
    const Json::Value &meta = payload.isMember("meta") ? payload["meta"] : Json::Value(Json::objectValue);
    const Json::Value &blueprintMeta =
        meta.isObject() && meta.isMember("blueprintCorrelations") ? meta["blueprintCorrelations"] : Json::Value(Json::objectValue);

    Json::Value staticWarnings(Json::arrayValue);
    const bool hasPartNumber = payload.isMember("fields") &&
                               payload["fields"].isObject() &&
                               payload["fields"].isMember("part_number") &&
                               payload["fields"]["part_number"].isString();
    const std::string partNumber = hasPartNumber ? payload["fields"]["part_number"].asString() : std::string();
    Json::Value blueprintBootstrap(Json::objectValue);
    std::set<std::string> blueprintDbNames;
    if (blueprintMeta.isObject())
    {
        for (const auto &dbName : blueprintMeta.getMemberNames())
        {
            if (!types.isMember(dbName) || !types[dbName].isString() || types[dbName].asString() != "Blueprint")
            {
                Json::Value d(Json::objectValue);
                d["dbName"] = dbName;
                appendWarning(staticWarnings, "blueprint_meta_type_mismatch", "blueprint correlation ignored: dbName is not Blueprint type", d);
                continue;
            }

            const Json::Value &corrValue = blueprintMeta[dbName];
            if (!corrValue.isString())
            {
                Json::Value d(Json::objectValue);
                d["dbName"] = dbName;
                appendWarning(staticWarnings, "blueprint_meta_invalid", "blueprint correlation ignored: correlationId must be string", d);
                continue;
            }
            const std::string correlationId = corrValue.asString();
            if (correlationId.empty() || !looksLikeUuid(correlationId))
            {
                Json::Value d(Json::objectValue);
                d["dbName"] = dbName;
                d["correlationId"] = correlationId;
                appendWarning(staticWarnings, "blueprint_meta_invalid", "blueprint correlation ignored: invalid UUID format", d);
                continue;
            }
            Json::Value item(Json::objectValue);
            item["correlationId"] = correlationId;
            blueprintBootstrap[dbName] = item;
            blueprintDbNames.insert(dbName);
        }
    }

    std::set<std::string> techProcessDbNames;
    if (types.isObject())
    {
        for (const auto &dbName : types.getMemberNames())
        {
            const Json::Value &v = types[dbName];
            if (v.isString() && v.asString() == "TechProcess")
            {
                techProcessDbNames.insert(dbName);
            }
        }
    }

    std::unordered_map<std::string, std::vector<const AttachmentInput *>> byDbName;
    for (const auto &att : parsed.attachments)
    {
        byDbName[att.dbName].push_back(&att);
    }
    for (const auto &kv : byDbName)
    {
        const std::string &dbName = kv.first;
        if (!types.isMember(dbName) || !types[dbName].isString())
        {
            continue;
        }
        const std::string typeStr = types[dbName].asString();
        if (typeStr != "Image" && typeStr != "ImageWithLink")
        {
            continue;
        }
        appendDetailImageSlotPlan(plan,
                                  rowId,
                                  schema_,
                                  "detail_images",
                                  "detail_id",
                                  dbName,
                                  kv.second,
                                  objectKeys,
                                  minioConfig.bucket);
    }

    DbOp bootstrapOp;
    bootstrapOp.debugName = "bootstrap_blueprint_and_tech_process";
    bootstrapOp.exec = [rowId, partNumber, blueprintBootstrap, blueprintDbNames, techProcessDbNames](const std::shared_ptr<drogon::orm::Transaction> &trans, Json::Value &runtimeExtra) -> drogon::Task<void> {
        if (!runtimeExtra.isObject())
        {
            runtimeExtra = Json::Value(Json::objectValue);
        }

        for (const auto &dbName : blueprintDbNames)
        {
            const std::string correlationId = blueprintBootstrap[dbName].isObject() && blueprintBootstrap[dbName].isMember("correlationId")
                                                  ? blueprintBootstrap[dbName]["correlationId"].asString()
                                                  : std::string();
            try
            {
                const std::string sql =
                    "INSERT INTO public.blueprint_details "
                    "(detail_id, blue_code, blue_name, revision, status) "
                    "VALUES ($1, $2, $3, $4, $5) RETURNING id";
                auto binder = (*trans << sql);
                binder << rowId;
                binder << dbName;
                binder << dbName;
                binder << "bootstrap";
                binder << "черновик";
                const auto r = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
                if (r.empty())
                {
                    throw std::runtime_error("blueprint bootstrap insert returned no id");
                }
                const int64_t blueprintId = r[0]["id"].as<int64_t>();
                runtimeExtra["blueprintByDbName"][dbName]["correlationId"] = correlationId;
                runtimeExtra["blueprintByDbName"][dbName]["blueprintId"] = static_cast<Json::Int64>(blueprintId);
            }
            catch (const std::exception &e)
            {
                std::ostringstream oss;
                oss << "DetailsCatalogPlanner: blueprint bootstrap failed"
                    << " dbName=" << dbName
                    << " correlationId=" << correlationId
                    << " error=" << e.what();
                LOG_ERROR(oss.str());
                Json::Value d(Json::objectValue);
                d["dbName"] = dbName;
                d["correlationId"] = correlationId;
                d["error"] = e.what();
                appendWarning(runtimeExtra["warnings"], "blueprint_bootstrap_failed", "Failed to create blueprint bootstrap row", d);
            }
        }

        for (const auto &dbName : techProcessDbNames)
        {
            try
            {
                const std::string sql =
                    "INSERT INTO public.tech_process_catalog "
                    "(detail_id, process_code, name, process_kind, status) "
                    "VALUES ($1, $2, $3, $4, $5) RETURNING id";
                auto binder = (*trans << sql);
                binder << rowId;
                binder << partNumber;
                binder << ("TP " + dbName);
                binder << "main";
                binder << "черновик";
                const auto r = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
                if (r.empty())
                {
                    throw std::runtime_error("tech process bootstrap insert returned no id");
                }
                const int64_t techProcessId = r[0]["id"].as<int64_t>();
                runtimeExtra["techProcessByDbName"][dbName]["techProcessId"] = static_cast<Json::Int64>(techProcessId);
            }
            catch (const std::exception &e)
            {
                std::ostringstream oss;
                oss << "DetailsCatalogPlanner: tech process bootstrap failed"
                    << " dbName=" << dbName
                    << " error=" << e.what();
                LOG_ERROR(oss.str());
                Json::Value d(Json::objectValue);
                d["dbName"] = dbName;
                d["error"] = e.what();
                appendWarning(runtimeExtra["warnings"], "tech_process_bootstrap_failed", "Failed to create tech process bootstrap row", d);
            }
        }

        co_return;
    };
    plan.postUploadDbOps.push_back(std::move(bootstrapOp));

    if (!staticWarnings.empty())
    {
        plan.successExtra["warnings"] = staticWarnings;
    }
    return plan;
}

