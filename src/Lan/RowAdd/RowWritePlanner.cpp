#include "Lan/RowAdd/RowWritePlanner.h"
#include "Lan/RowAdd/DetailsCatalogPlanner.h"
#include "Lan/RowAdd/ObjectInterfaceBindingPlanner.h"
#include "Lan/RowAdd/RowValidationGuards.h"
#include "Lan/RowAdd/RowWriteService.h"
#include "Lan/RowAdd/SimpleTablePlanner.h"
#include "Lan/RowAdd/TechProcessPlanner.h"
#include "Lan/RowAdd/TechProcessVersionsPlanner.h"
#include "Lan/ObjectInterfaceBindingSupport.h"
#include "Lan/ToolInsertCompatibilitySupport.h"
#include "Lan/allTableList.h"
#include "Loger/Logger.h"
#include "TableInfoCache.h"

#include <drogon/drogon.h>
#include <drogon/orm/Exception.h>
#include <algorithm>
#include <cctype>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

namespace
{
bool hasExplicitChildTypeId(const Json::Value &fields)
{
    if (!fields.isObject() || !fields.isMember(kChildTypeIdColumn))
    {
        return false;
    }
    const Json::Value &v = fields[kChildTypeIdColumn];
    if (v.isInt64())
    {
        return v.asInt64() > 0;
    }
    if (v.isUInt64())
    {
        return v.asUInt64() > 0;
    }
    if (v.isInt())
    {
        return v.asInt() > 0;
    }
    if (v.isUInt())
    {
        return v.asUInt() > 0;
    }
    return false;
}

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
        LOG_ERROR("ImageSlotsPlanner: unsafe schema/table name");
        throw std::runtime_error("Unsafe schema/table name");
    }

    const Json::Value &fields = payload["fields"];
    if (!fields.isObject())
    {
        LOG_ERROR("ImageSlotsPlanner: invalid payload, fields must be object");
        throw std::runtime_error("Invalid payload: fields must be object");
    }

    std::vector<std::string> columns;
    std::vector<std::function<void(drogon::orm::internal::SqlBinder &)>> binders;
    const auto names = fields.getMemberNames();
    for (const auto &name : names)
    {
        if (name == "id")
        {
            continue;
        }
        if (!isSafeIdentifier(name))
        {
            LOG_ERROR(std::string("ImageSlotsPlanner: unsafe column name: ") + name);
            throw std::runtime_error("Unsafe column name: " + name);
        }
        columns.push_back(name);
        Json::Value v = fields[name];
        binders.push_back([v](drogon::orm::internal::SqlBinder &binder) { rowadd::bindJsonValue(binder, v); });
    }

    SqlCommand cmd;
    if (columns.empty())
    {
        cmd.sql = "INSERT INTO " + quoteIdent(schema) + "." + quoteIdent(table) + " DEFAULT VALUES RETURNING id";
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

class ImageSlotsPlanner : public ITableRowWritePlanner
{
public:
    /// Планировщик под таблицы со схемой "images by slot".
    /// Расширение:
    /// - Для другой таблицы с такой же схемой достаточно зарегистрировать ещё один ImageSlotsPlanner
    ///   в createDefaultRowWritePlannerRegistry(), указав свои table/images/fk/schema.
    /// - Для новых типов файлов (не image) создавайте отдельный planner и регистрируйте его рядом.
    ImageSlotsPlanner(std::string tableName,
                      std::string imagesTableName,
                      std::string fkColumn,
                      std::string schema,
                      std::string typeColumn)
        : tableName_(std::move(tableName)),
          baseTable_(resolveBaseTable(tableName_)),
          imagesTableName_(std::move(imagesTableName)),
          fkColumn_(std::move(fkColumn)),
          schema_(std::move(schema)),
          typeColumn_(std::move(typeColumn))
    {
    }

    drogon::Task<std::optional<ValidationError>> validate(const RowController::ParsedRequest &parsed) const override
    {
        // Валидация расширяемости:
        // - Здесь фиксируем допустимые роли для image ("image", "image_small").
        // - Здесь проверяем, что dbName начинается с "image_" и реально существует в таблице.
        // - Здесь проверяем типы ("Image"/"ImageWithLink"), чтобы не принимать чужие файлы.
        // - Здесь проверяем структуру fields/types и разрешённые колонки.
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
            LOG_ERROR("ImageSlotsPlanner: TableInfoCache is not initialized");
            throw std::runtime_error("TableInfoCache is not initialized");
        }
        auto colsPtr = co_await cache->getColumns(payloadTable);
        if (!colsPtr)
        {
            LOG_ERROR("ImageSlotsPlanner: TableInfoCache returned null columns pointer");
            throw std::runtime_error("TableInfoCache returned null columns pointer");
        }
        if (!colsPtr->isArray())
        {
            LOG_ERROR("ImageSlotsPlanner: TableInfoCache returned invalid columns");
            throw std::runtime_error("TableInfoCache returned invalid columns");
        }
        if (colsPtr->empty())
        {
            err.code = "bad_request";
            err.message = "Invalid payload: unknown table or empty schema";
            co_return err;
        }

        std::unordered_map<std::string, bool> allowedColumns;
        std::unordered_set<std::string> textColumns;
        for (const auto &c : *colsPtr)
        {
            if (c.isObject() && c.isMember("name") && c["name"].isString())
            {
                allowedColumns.emplace(c["name"].asString(), true);
            }
        }
        textColumns = rowadd::collectTextColumns(*colsPtr);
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

        if (const auto textErr = validateTextFields(fields, textColumns, payloadTable))
        {
            co_return textErr;
        }

        if (const auto enumErr = rowadd::validateInstrumentEnumFields(fields, payloadTable, baseTable_))
        {
            co_return enumErr;
        }

        const auto fieldKeys = fields.getMemberNames();
        for (const auto &k : fieldKeys)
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

    drogon::Task<int64_t> insertBaseRow(const RowController::ParsedRequest &parsed,
                                        const std::shared_ptr<drogon::orm::Transaction> &trans) const override
    {
        // Универсальная вставка базовой строки:
        // - Берём payload.fields как набор колонок.
        // - Все значения параметризованы.
        // - Возвращаем rowId.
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
                    // Для дочерних таблиц child_type_id должен соответствовать самой таблице.
                    // Если клиент уже прислал корректное значение, не перетираем его.
                    if (!(fields.isMember(kChildTypeIdColumn) &&
                          fields[kChildTypeIdColumn].isIntegral() &&
                          fields[kChildTypeIdColumn].asInt64() == tableId))
                    {
                        fields[kChildTypeIdColumn] = static_cast<Json::Int64>(tableId);
                    }
                }
            }
            else if (payloadTable == baseTable_ && !hasExplicitChildTypeId(fields))
            {
                // Для базовой таблицы автопроставляем child_type_id только по известному
                // значению spec-driven discriminator-поля (например cutter_type/drill_type).
                // Неизвестное/пустое значение оставляет запись базовой family без child_type_id.
                const std::string typeValue =
                    fields.isMember(typeColumn_) && fields[typeColumn_].isString()
                        ? fields[typeColumn_].asString()
                        : std::string();
                std::string childTable;
                if (tryResolveInstrumentChildTableByTypeValue(baseTable_, typeValue, childTable))
                {
                    int tableId = 0;
                    if (tryGetTableIdByName(childTable, tableId))
                    {
                        fields[kChildTypeIdColumn] = static_cast<Json::Int64>(tableId);
                    }
                }
            }
        }

        SqlCommand cmd = buildInsertCommand(payload, schema_, baseTable_);
        auto binder = (*trans << cmd.sql);
        for (const auto &bind : cmd.binders)
        {
            bind(binder);
        }
        const auto result = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
        if (result.empty())
        {
            LOG_ERROR("ImageSlotsPlanner: insert did not return id");
            throw std::runtime_error("Insert did not return id");
        }
        const auto idField = result[0]["id"];
        co_return idField.as<int64_t>();
    }

    RowWritePlan buildWritePlan(int64_t rowId,
                                const RowController::ParsedRequest &parsed,
                                const std::unordered_map<std::string, std::string> &objectKeys,
                                const MinioClient::Config &minioConfig) const override
    {
        // План записи расширяем так:
        // - Для каждой image-колонки в attachments формируем UploadOp.
        // - После upload формируем UPSERT в *images по (tool_id, slot).
        // - Контроллер ничего об этом не знает.
        RowWritePlan plan;
        const Json::Value &payload = parsed.payload;
        const Json::Value &types = payload["types"];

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
            appendImageSlotPlan(plan,
                                rowId,
                                dbName,
                                kv.second,
                                objectKeys,
                                minioConfig.bucket);
        }
        return plan;
    }

private:
    void appendImageSlotPlan(RowWritePlan &plan,
                             int64_t rowId,
                             const std::string &dbName,
                             const std::vector<const AttachmentInput *> &attachments,
                             const std::unordered_map<std::string, std::string> &objectKeys,
                             const std::string &bucket) const
    {
        // Конкретная стратегия image-слота:
        // - поддерживает роли "image"/"image_small"
        // - формирует UploadOp для каждого файла
        // - делает UPSERT, обновляя только переданные big/small поля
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

        if (!isSafeIdentifier(schema_) || !isSafeIdentifier(imagesTableName_) || !isSafeIdentifier(fkColumn_))
        {
            LOG_ERROR("ImageSlotsPlanner: unsafe image table identifier");
            throw std::runtime_error("Unsafe image table identifier");
        }
        const std::string imagesTable = quoteIdent(schema_) + "." + quoteIdent(imagesTableName_);
        const std::string fkCol = quoteIdent(fkColumn_);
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
        op.debugName = "upsert_image_slot";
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

private:
    std::string tableName_;
    std::string baseTable_;
    std::string imagesTableName_;
    std::string fkColumn_;
    std::string schema_;
    std::string typeColumn_;
};

class ToolInsertCompatibilityPlanner : public ITableRowWritePlanner
{
public:
    ToolInsertCompatibilityPlanner(std::string tableName, std::string schema)
        : tableName_(std::move(tableName)),
          baseTable_(resolveBaseTable(tableName_)),
          schema_(std::move(schema))
    {
    }

    drogon::Task<std::optional<ValidationError>> validate(const RowController::ParsedRequest &parsed) const override
    {
        const Json::Value &payload = parsed.payload;
        if (!payload.isObject() || !payload.isMember("table") || !payload["table"].isString())
        {
            co_return toolinsertcompat::makeBadRequestError("Invalid payload: missing table");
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

        if (!payload.isMember("fields") || !payload["fields"].isObject())
        {
            co_return toolinsertcompat::makeBadRequestError("Invalid payload: fields must be object");
        }
        if (!payload.isMember("types") || !payload["types"].isObject())
        {
            co_return toolinsertcompat::makeBadRequestError("Invalid payload: types must be object");
        }

        const Json::Value &fields = payload["fields"];
        const Json::Value &types = payload["types"];

        auto cache = drogon::app().getPlugin<TableInfoCache>();
        if (!cache)
        {
            LOG_ERROR("ToolInsertCompatibilityPlanner: TableInfoCache is not initialized");
            throw std::runtime_error("TableInfoCache is not initialized");
        }
        auto colsPtr = co_await cache->getColumns(payloadTable);
        if (!colsPtr || !colsPtr->isArray())
        {
            LOG_ERROR("ToolInsertCompatibilityPlanner: TableInfoCache returned invalid columns");
            throw std::runtime_error("TableInfoCache returned invalid columns");
        }
        if (auto err = toolinsertcompat::validateTextFields(fields, *colsPtr, payloadTable))
        {
            co_return err;
        }

        for (const auto &key : fields.getMemberNames())
        {
            if (toolinsertcompat::isServerManagedField(key))
            {
                continue;
            }
            if (!toolinsertcompat::isWritableField(key))
            {
                Json::Value details(Json::objectValue);
                details["field"] = key;
                co_return toolinsertcompat::makeBadRequestError(
                    "Invalid payload: unknown or forbidden field: " + key,
                    std::move(details));
            }
            if (!toolinsertcompat::isScalarOrNull(fields[key]))
            {
                Json::Value details(Json::objectValue);
                details["field"] = key;
                co_return toolinsertcompat::makeBadRequestError(
                    "Invalid payload: field value must be scalar or null",
                    std::move(details));
            }
            if (!types.isMember(key) || !types[key].isString())
            {
                Json::Value details(Json::objectValue);
                details["field"] = key;
                co_return toolinsertcompat::makeBadRequestError(
                    "Invalid payload: types missing string key for field: " + key,
                    std::move(details));
            }
        }

        for (const auto &key : types.getMemberNames())
        {
            if (toolinsertcompat::isServerManagedField(key))
            {
                continue;
            }
            if (!toolinsertcompat::isWritableField(key))
            {
                Json::Value details(Json::objectValue);
                details["field"] = key;
                co_return toolinsertcompat::makeBadRequestError(
                    "Invalid payload: unknown or forbidden type key: " + key,
                    std::move(details));
            }
            if (!types[key].isString())
            {
                Json::Value details(Json::objectValue);
                details["field"] = key;
                co_return toolinsertcompat::makeBadRequestError(
                    "Invalid payload: type value must be string",
                    std::move(details));
            }
        }

        if (!fields.isMember("tool_global_id") || fields["tool_global_id"].isNull())
        {
            co_return toolinsertcompat::makeBadRequestError("Invalid payload: tool_global_id is required");
        }
        if (!fields.isMember("insert_global_id") || fields["insert_global_id"].isNull())
        {
            co_return toolinsertcompat::makeBadRequestError("Invalid payload: insert_global_id is required");
        }

        int64_t toolGlobalId = 0;
        if (!toolinsertcompat::parsePositiveInt64(fields["tool_global_id"], toolGlobalId))
        {
            Json::Value details(Json::objectValue);
            details["field"] = "tool_global_id";
            co_return toolinsertcompat::makeBadRequestError(
                "Invalid payload: tool_global_id must be a positive integer",
                std::move(details));
        }

        int64_t insertGlobalId = 0;
        if (!toolinsertcompat::parsePositiveInt64(fields["insert_global_id"], insertGlobalId))
        {
            Json::Value details(Json::objectValue);
            details["field"] = "insert_global_id";
            co_return toolinsertcompat::makeBadRequestError(
                "Invalid payload: insert_global_id must be a positive integer",
                std::move(details));
        }

        std::optional<std::string> insertRole;
        if (fields.isMember("insert_role"))
        {
            const Json::Value &value = fields["insert_role"];
            if (value.isNull() || !value.isString())
            {
                Json::Value details(Json::objectValue);
                details["field"] = "insert_role";
                co_return toolinsertcompat::makeBadRequestError(
                    "Invalid payload: insert_role must be one of supported values",
                    std::move(details));
            }
            const auto normalizedInsertRole = toolinsertcompat::normalizeInsertRole(value.asString());
            if (!normalizedInsertRole)
            {
                Json::Value details(Json::objectValue);
                details["field"] = "insert_role";
                co_return toolinsertcompat::makeBadRequestError(
                    "Invalid payload: insert_role must be one of supported values",
                    std::move(details));
            }
            insertRole = *normalizedInsertRole;
        }

        std::optional<std::string> seatCode;
        if (fields.isMember("seat_code"))
        {
            const Json::Value &value = fields["seat_code"];
            if (!value.isNull() && !value.isString())
            {
                Json::Value details(Json::objectValue);
                details["field"] = "seat_code";
                co_return toolinsertcompat::makeBadRequestError(
                    "Invalid payload: seat_code must be string or null",
                    std::move(details));
            }
            if (value.isString())
            {
                seatCode = value.asString();
            }
        }

        if (fields.isMember("positions_count") && !fields["positions_count"].isNull())
        {
            int64_t positionsCount = 0;
            if (!toolinsertcompat::parsePositiveInt64(fields["positions_count"], positionsCount) ||
                positionsCount > std::numeric_limits<int>::max())
            {
                Json::Value details(Json::objectValue);
                details["field"] = "positions_count";
                co_return toolinsertcompat::makeBadRequestError(
                    "Invalid payload: positions_count must be a positive integer",
                    std::move(details));
            }
        }

        if (fields.isMember("is_preferred") &&
            (fields["is_preferred"].isNull() || !fields["is_preferred"].isBool()))
        {
            Json::Value details(Json::objectValue);
            details["field"] = "is_preferred";
            co_return toolinsertcompat::makeBadRequestError(
                "Invalid payload: is_preferred must be boolean",
                std::move(details));
        }

        for (const auto *fieldName : {"compatibility_source", "notes"})
        {
            if (!fields.isMember(fieldName))
            {
                continue;
            }
            const Json::Value &value = fields[fieldName];
            if (!value.isNull() && !value.isString())
            {
                Json::Value details(Json::objectValue);
                details["field"] = fieldName;
                co_return toolinsertcompat::makeBadRequestError(
                    "Invalid payload: text field must be string or null",
                    std::move(details));
            }
        }

        toolinsertcompat::LinkedEntity toolEntity;
        toolinsertcompat::LinkedEntity insertEntity;
        if (auto err = co_await toolinsertcompat::resolveLinkedEntities(
                toolGlobalId, insertGlobalId, toolEntity, insertEntity))
        {
            co_return err;
        }

        if (auto err = co_await toolinsertcompat::ensureNoActiveDuplicate(
                toolGlobalId, insertGlobalId, seatCode, insertRole))
        {
            co_return err;
        }

        co_return std::nullopt;
    }

    drogon::Task<int64_t> insertBaseRow(const RowController::ParsedRequest &parsed,
                                        const std::shared_ptr<drogon::orm::Transaction> &trans) const override
    {
        if (!isSafeIdentifier(schema_) || !isSafeIdentifier(baseTable_))
        {
            LOG_ERROR("ToolInsertCompatibilityPlanner: unsafe schema/table name");
            throw std::runtime_error("Unsafe schema/table name");
        }

        const Json::Value &fields = parsed.payload["fields"];
        if (!fields.isObject())
        {
            LOG_ERROR("ToolInsertCompatibilityPlanner: invalid payload, fields must be object");
            throw std::runtime_error("Invalid payload: fields must be object");
        }

        std::vector<std::string> columns;
        std::vector<std::function<void(drogon::orm::internal::SqlBinder &)>> binders;
        for (const auto &name : fields.getMemberNames())
        {
            if (!toolinsertcompat::isWritableField(name))
            {
                continue;
            }
            if (!isSafeIdentifier(name))
            {
                LOG_ERROR(std::string("ToolInsertCompatibilityPlanner: unsafe column name: ") + name);
                throw std::runtime_error("Unsafe column name: " + name);
            }
            columns.push_back(name);
            const Json::Value value = fields[name];
            binders.push_back([name, value](drogon::orm::internal::SqlBinder &binder) {
                if (name == "insert_role" && value.isString())
                {
                    if (const auto normalizedInsertRole =
                            toolinsertcompat::normalizeInsertRole(value.asString()))
                    {
                        rowadd::bindJsonValue(binder, Json::Value(*normalizedInsertRole));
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
                LOG_ERROR("ToolInsertCompatibilityPlanner: insert did not return id");
                throw std::runtime_error("Insert did not return id");
            }
            co_return result[0]["id"].as<int64_t>();
        }
        catch (const drogon::orm::DrogonDbException &e)
        {
            const std::string dbError = e.base().what();
            if (toolinsertcompat::isActiveDuplicateConstraintError(dbError))
            {
                Json::Value details(Json::objectValue);
                const Json::Value &insertFields = parsed.payload["fields"];
                if (insertFields.isMember("tool_global_id"))
                {
                    details["tool_global_id"] = insertFields["tool_global_id"];
                }
                if (insertFields.isMember("insert_global_id"))
                {
                    details["insert_global_id"] = insertFields["insert_global_id"];
                }
                details["insert_role"] = insertFields.isMember("insert_role")
                                             ? insertFields["insert_role"]
                                             : Json::Value(toolinsertcompat::effectiveInsertRole(std::nullopt));
                details["seat_code"] = insertFields.isMember("seat_code")
                                           ? insertFields["seat_code"]
                                           : Json::Value();
                details["dbError"] = dbError;
                Logger::instance().error(
                    "ToolInsertCompatibilityPlanner: duplicate compatibility insert rejected: " + dbError);
                throw RowWriteError("conflict",
                                    "Compatibility already exists",
                                    drogon::k409Conflict,
                                    std::move(details));
            }
            throw;
        }
    }

    RowWritePlan buildWritePlan(int64_t,
                                const RowController::ParsedRequest &,
                                const std::unordered_map<std::string, std::string> &,
                                const MinioClient::Config &) const override
    {
        return RowWritePlan{};
    }

private:
    std::string tableName_;
    std::string baseTable_;
    std::string schema_;
};
} // namespace

void RowWritePlannerRegistry::registerPlanner(const std::string &tableName,
                                              std::shared_ptr<ITableRowWritePlanner> planner)
{
    planners_[tableName] = std::move(planner);
}

std::shared_ptr<ITableRowWritePlanner> RowWritePlannerRegistry::getPlanner(const std::string &tableName) const
{
    auto it = planners_.find(tableName);
    if (it == planners_.end())
    {
        const std::string baseTable = resolveBaseTable(tableName);
        if (baseTable != tableName)
        {
            auto itBase = planners_.find(baseTable);
            if (itBase != planners_.end())
            {
                return itBase->second;
            }
        }
        return nullptr;
    }
    return it->second;
}

std::shared_ptr<RowWritePlannerRegistry> createDefaultRowWritePlannerRegistry()
{
    // Для instrument catalog family новый catalog-with-images подключается через
    // InstrumentCatalogSpec в allTableList.h, а не через копирование ещё одного planner.
    auto registry = std::make_shared<RowWritePlannerRegistry>();
    for (const auto &spec : kInstrumentCatalogSpecs)
    {
        registry->registerPlanner(spec.baseTable,
                                  std::make_shared<ImageSlotsPlanner>(
                                      spec.baseTable,
                                      spec.imagesTable,
                                      spec.imageFkColumn,
                                      spec.schema,
                                      getInstrumentTypeColumn(spec)));
    }
    registry->registerPlanner("details_catalog",
                              std::make_shared<DetailsCatalogPlanner>(
                                  "details_catalog",
                                  "public"));
    registry->registerPlanner("tech_process_catalog",
                              std::make_shared<TechProcessPlanner>(
                                  "tech_process_catalog",
                                  "public"));
    registry->registerPlanner("tech_process_versions",
                              std::make_shared<TechProcessVersionsPlanner>(
                                  "tech_process_versions",
                                  "public"));
    registry->registerPlanner("interface_catalog",
                              std::make_shared<SimpleTablePlanner>(
                                  "interface_catalog",
                                  "public",
                                  std::unordered_set<std::string>{"name", "description"},
                                  std::unordered_set<std::string>{
                                      "id", "is_deleted", "deleted_at", "created_at", "updated_at"},
                                  std::unordered_set<std::string>{
                                      "id", "is_deleted", "deleted_at", "created_at", "updated_at"},
                                  std::unordered_set<std::string>{"name"},
                                  std::unordered_set<std::string>{"name"}));
    registry->registerPlanner(objectinterfacebinding::kTableName,
                              std::make_shared<ObjectInterfaceBindingPlanner>(
                                  objectinterfacebinding::kTableName,
                                  "public"));
    registry->registerPlanner(toolinsertcompat::kTableName,
                              std::make_shared<ToolInsertCompatibilityPlanner>(
                                  toolinsertcompat::kTableName,
                                  "public"));
    return registry;
}

