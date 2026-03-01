#include "Lan/CellUpdate/UpdateTPFiles/ApplyDeltaTechProcessFilesController.h"

#include "Storage/MinioPlugin.h"

#include <drogon/MultiPart.h>
#include <drogon/drogon.h>
#include <drogon/orm/Exception.h>
#include <json/reader.h>

#ifdef LOG_TRACE
#undef LOG_TRACE
#endif
#ifdef LOG_DEBUG
#undef LOG_DEBUG
#endif
#ifdef LOG_INFO
#undef LOG_INFO
#endif
#ifdef LOG_WARNING
#undef LOG_WARNING
#endif
#ifdef LOG_ERROR
#undef LOG_ERROR
#endif
#ifdef LOG_CRITICAL
#undef LOG_CRITICAL
#endif

#include "Loger/Logger.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

/*
 * Endpoint: POST /tech_process_files/change_version/apply_delta
 *
 * Общая схема работы:
 * 1) Аутентификация по token.
 * 2) Разбор multipart/form-data и JSON-part "payload".
 * 3) Валидация payload:
 *    - versionId
 *    - deleteFileIds (с dedupe без ошибки)
 *    - addFiles (partName/relativePath/filenameOriginal/sizeBytes)
 *    - соответствие addFiles[*].partName реально переданным file-parts.
 * 4) Подготовка плана изменений:
 *    - explicit delete из deleteFileIds;
 *    - auto-replace: если relativePath нового файла уже существует, старый fileId добавляется в delete-план.
 * 5) Saga-подход для storage+db:
 *    - сначала upload новых объектов в MinIO;
 *    - затем одна DB-транзакция delete+insert;
 *    - после commit попытка удалить старые объекты из MinIO.
 * 6) Обработка ошибок:
 *    - до commit: rollback транзакции и компенсационное удаление загруженных новых объектов;
 *    - после commit: ошибки удаления старых MinIO-объектов возвращаются как warnings.
 *
 * Важно:
 * - Полной ACID-атомарности между MinIO и PostgreSQL нет, поэтому используется компенсация.
 * - mimeType из payload сознательно игнорируется (сохраняется application/octet-stream).
 * - Ответ всегда JSON: {ok:true,data:{...}} или {ok:false,error:{...}}.
 */
namespace
{
Json::Value makeErrorObj(const std::string &code,
                         const std::string &message,
                         const Json::Value &details = Json::nullValue)
{
    Json::Value root(Json::objectValue);
    root["ok"] = false;
    root["error"]["code"] = code;
    root["error"]["message"] = message;
    if (!details.isNull())
    {
        root["error"]["details"] = details;
    }
    return root;
}

drogon::HttpResponsePtr makeJsonResponse(const Json::Value &body, drogon::HttpStatusCode status)
{
    auto resp = drogon::HttpResponse::newHttpJsonResponse(body);
    resp->setStatusCode(status);
    return resp;
}

std::optional<int64_t> parseInt64Loose(const Json::Value &v)
{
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

std::optional<std::string> extractRequiredNonEmptyString(const Json::Value &item, const char *fieldName)
{
    if (!item.isMember(fieldName) || !item[fieldName].isString())
    {
        return std::nullopt;
    }
    const std::string value = item[fieldName].asString();
    if (value.empty())
    {
        return std::nullopt;
    }
    return value;
}

std::optional<std::string> normalizeRelativePath(const Json::Value &item)
{
    const auto rawPath = extractRequiredNonEmptyString(item, "relativePath");
    if (!rawPath)
    {
        return std::nullopt;
    }

    std::string normalized = *rawPath;
    std::replace(normalized.begin(), normalized.end(), '\\', '/');

    if (normalized.empty() || normalized.front() == '/' || normalized.back() == '/')
    {
        return std::nullopt;
    }

    size_t segmentStart = 0;
    while (segmentStart < normalized.size())
    {
        const size_t slashPos = normalized.find('/', segmentStart);
        const size_t segmentEnd = (slashPos == std::string::npos) ? normalized.size() : slashPos;
        const std::string segment = normalized.substr(segmentStart, segmentEnd - segmentStart);
        if (segment.empty() || segment == "." || segment == "..")
        {
            return std::nullopt;
        }
        for (const char c : segment)
        {
            if (static_cast<unsigned char>(c) < 0x20)
            {
                return std::nullopt;
            }
        }
        if (slashPos == std::string::npos)
        {
            break;
        }
        segmentStart = slashPos + 1;
    }

    return normalized;
}

std::string buildObjectKey(int64_t versionId, const std::string &relativePath)
{
    return "tech_process_versions/" + std::to_string(versionId) + "/" + relativePath;
}

std::string makeDeleteByIdsSql(size_t count)
{
    std::ostringstream sql;
    sql << "DELETE FROM public.tech_process_files WHERE version_id = $1 AND id IN (";
    for (size_t i = 0; i < count; ++i)
    {
        if (i > 0)
        {
            sql << ", ";
        }
        sql << "$" << (i + 2);
    }
    sql << ") RETURNING id";
    return sql.str();
}

bool isStorageNotFoundError(const std::string &errorText)
{
    std::string lower = errorText;
    std::transform(lower.begin(),
                   lower.end(),
                   lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    return lower.find("nosuchkey") != std::string::npos ||
           lower.find("not found") != std::string::npos ||
           lower.find("does not exist") != std::string::npos;
}

struct HttpError : public std::runtime_error
{
    std::string code;
    drogon::HttpStatusCode status;
    Json::Value details;

    HttpError(std::string c,
              std::string message,
              drogon::HttpStatusCode s,
              Json::Value d = Json::Value(Json::objectValue))
        : std::runtime_error(std::move(message)),
          code(std::move(c)),
          status(s),
          details(std::move(d))
    {
    }
};

void throwValidation(const std::string &message, const Json::Value &details = Json::Value(Json::objectValue))
{
    throw HttpError("VALIDATION_ERROR", message, drogon::k400BadRequest, details);
}

struct ManifestFileMeta
{
    std::string partName;
    std::string relativePath;
    std::string filenameOriginal;
    int64_t sizeBytes = 0;
    drogon::HttpFile filePart;
};

struct ExistingFileRow
{
    int64_t id = 0;
    std::string bucket;
    std::string objectKey;
    std::string relativePath;
};

struct UploadedObjectRef
{
    std::string bucket;
    std::string objectKey;
};

struct NewDbFileRow
{
    std::string relativePath;
    std::string filenameOriginal;
    int64_t sizeBytes = 0;
    std::string objectKey;
};

struct ExistingFilesIndex
{
    std::unordered_map<int64_t, ExistingFileRow> byId;
    std::unordered_map<std::string, ExistingFileRow> byRelative;
};

struct DeletePlan
{
    std::vector<int64_t> allDeleteIdsOrdered;
    std::vector<ExistingFileRow> rowsForStorage;
};

// Преобразует результат проверки token в единый JSON-ответ об ошибке авторизации.
std::shared_ptr<drogon::HttpResponse> makeAuthErrorResponse(const TokenValidator::Status tokenStatus)
{
    const auto httpCode = TokenValidator::toHttpCode(tokenStatus);
    const std::string msg = TokenValidator::toError(tokenStatus);
    const std::string code = (httpCode == drogon::k401Unauthorized) ? "AUTH_ERROR" : "INTERNAL_ERROR";
    LOG_WARNING(std::string("ApplyDeltaTPFiles auth failed: ") + msg);
    return makeJsonResponse(makeErrorObj(code, msg), httpCode);
}

// Проверяет существование версии заранее, чтобы все downstream-ошибки были детерминированными.
drogon::Task<void> ensureVersionExists(const std::shared_ptr<drogon::orm::DbClient> &dbClient, int64_t versionId)
{
    auto binder = (*dbClient << "SELECT id FROM public.tech_process_versions WHERE id = $1");
    binder << versionId;
    const auto versionRows = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
    if (versionRows.empty())
    {
        Json::Value details(Json::objectValue);
        details["versionId"] = static_cast<Json::Int64>(versionId);
        throw HttpError("NOT_FOUND", "Version not found", drogon::k404NotFound, details);
    }
}

// Разбирает multipart и извлекает JSON payload из текстовой части "payload".
Json::Value parseMultipartPayload(const drogon::HttpRequestPtr &req, drogon::MultiPartParser &parser)
{
    if (req->contentType() != drogon::CT_MULTIPART_FORM_DATA)
    {
        throwValidation("Invalid payload: multipart/form-data is required");
    }

    if (parser.parse(req) != 0)
    {
        LOG_ERROR("ApplyDeltaTPFiles parse failed: multipart parse error");
        throwValidation("Failed to parse multipart body");
    }

    const auto &params = parser.getParameters();
    auto payloadIt = params.find("payload");
    if (payloadIt == params.end())
    {
        throwValidation("Missing 'payload' field in request");
    }

    Json::Value payload;
    Json::Reader reader;
    if (!reader.parse(payloadIt->second, payload) || !payload.isObject())
    {
        throwValidation("Invalid JSON in payload field");
    }
    return payload;
}

// Выделено в отдельный шаг, чтобы keep fail-fast и единый текст ошибок по versionId.
int64_t extractVersionId(const Json::Value &payload)
{
    const auto versionIdOpt = payload.isMember("versionId") ? parseInt64Loose(payload["versionId"]) : std::nullopt;
    if (!versionIdOpt || *versionIdOpt <= 0)
    {
        throwValidation("Invalid payload: versionId is required");
    }
    return *versionIdOpt;
}

// Валидирует addFiles и связывает manifest-элементы с реальными multipart file-part.
std::vector<ManifestFileMeta> validateAndBuildAddManifest(const Json::Value &payload, const drogon::MultiPartParser &parser)
{
    const Json::Value addFiles = payload["addFiles"];
    if (!addFiles.isArray())
    {
        throwValidation("Invalid payload: addFiles must be array");
    }

    const auto &filesMap = parser.getFilesMap();
    std::unordered_set<std::string> usedPartNames;
    std::unordered_set<std::string> usedRelativePaths;
    std::vector<ManifestFileMeta> orderedAddFiles;
    orderedAddFiles.reserve(addFiles.size());

    for (Json::ArrayIndex i = 0; i < addFiles.size(); ++i)
    {
        const Json::Value &item = addFiles[i];
        if (!item.isObject())
        {
            throwValidation("Invalid payload: addFiles item must be object");
        }

        const auto partNameOpt = extractRequiredNonEmptyString(item, "partName");
        if (!partNameOpt)
        {
            throwValidation("Invalid payload: addFiles.partName is required");
        }
        const std::string &partName = *partNameOpt;
        if (usedPartNames.find(partName) != usedPartNames.end())
        {
            throwValidation("Invalid payload: duplicate addFiles.partName: " + partName);
        }

        auto partIt = filesMap.find(partName);
        if (partIt == filesMap.end())
        {
            throwValidation("Missing file part for addFiles.partName: " + partName);
        }

        const auto relativePathOpt = normalizeRelativePath(item);
        if (!relativePathOpt)
        {
            throwValidation("Invalid payload: addFiles.relativePath is required and must be valid");
        }
        const std::string &relativePath = *relativePathOpt;
        if (usedRelativePaths.find(relativePath) != usedRelativePaths.end())
        {
            throwValidation("Invalid payload: duplicate addFiles.relativePath: " + relativePath);
        }

        const auto filenameOriginalOpt = extractRequiredNonEmptyString(item, "filenameOriginal");
        if (!filenameOriginalOpt)
        {
            throwValidation("Invalid payload: addFiles.filenameOriginal is required");
        }

        const auto sizeBytesOpt = item.isMember("sizeBytes") ? parseInt64Loose(item["sizeBytes"]) : std::nullopt;
        if (!sizeBytesOpt || *sizeBytesOpt < 0)
        {
            throwValidation("Invalid payload: addFiles.sizeBytes must be non-negative integer");
        }

        usedPartNames.insert(partName);
        usedRelativePaths.insert(relativePath);
        orderedAddFiles.push_back(
            ManifestFileMeta{partName, relativePath, *filenameOriginalOpt, *sizeBytesOpt, partIt->second});
    }

    for (const auto &kv : filesMap)
    {
        if (!kv.first.starts_with("file_"))
        {
            continue;
        }
        if (usedPartNames.find(kv.first) == usedPartNames.end())
        {
            throwValidation("Unexpected file part without addFiles manifest: " + kv.first);
        }
    }

    return orderedAddFiles;
}

// Разбирает deleteFileIds и выполняет "мягкий" dedupe без ошибки на дублях.
std::vector<int64_t> parseAndDedupeDeleteIds(const Json::Value &payload)
{
    const Json::Value deleteFileIds = payload["deleteFileIds"];
    if (!deleteFileIds.isArray())
    {
        throwValidation("Invalid payload: deleteFileIds must be array");
    }

    std::vector<int64_t> explicitDeleteIdsOrdered;
    explicitDeleteIdsOrdered.reserve(deleteFileIds.size());
    std::unordered_set<int64_t> explicitDeleteSeen;
    for (Json::ArrayIndex i = 0; i < deleteFileIds.size(); ++i)
    {
        const auto idOpt = parseInt64Loose(deleteFileIds[i]);
        if (!idOpt || *idOpt <= 0)
        {
            Json::Value details(Json::objectValue);
            details["index"] = i;
            details["value"] = deleteFileIds[i];
            throwValidation("Invalid payload: deleteFileIds must contain positive integers", details);
        }
        if (explicitDeleteSeen.insert(*idOpt).second)
        {
            explicitDeleteIdsOrdered.push_back(*idOpt);
        }
    }

    return explicitDeleteIdsOrdered;
}

// Сервер защищается от пустой дельты, даже если клиент обычно фильтрует это сам.
void validateDeltaNotEmpty(const std::vector<int64_t> &deleteIds, const std::vector<ManifestFileMeta> &addFiles)
{
    if (deleteIds.empty() && addFiles.empty())
    {
        throwValidation("Invalid payload: both deleteFileIds and addFiles are empty");
    }
}

// Готовит индексы существующих файлов версии для быстрых проверок и replace-планирования.
drogon::Task<ExistingFilesIndex> loadExistingVersionFiles(const std::shared_ptr<drogon::orm::DbClient> &dbClient,
                                                          int64_t versionId)
{
    auto fetchBinder = (*dbClient << "SELECT id, bucket, object_key, relative_path "
                                     "FROM public.tech_process_files "
                                     "WHERE version_id = $1");
    fetchBinder << versionId;
    const auto existingRows = co_await drogon::orm::internal::SqlAwaiter(std::move(fetchBinder));

    ExistingFilesIndex index;
    index.byId.reserve(existingRows.size());
    index.byRelative.reserve(existingRows.size());
    for (const auto &row : existingRows)
    {
        ExistingFileRow item;
        item.id = row["id"].as<int64_t>();
        item.bucket = row["bucket"].as<std::string>();
        item.objectKey = row["object_key"].as<std::string>();
        item.relativePath = row["relative_path"].as<std::string>();
        index.byId[item.id] = item;
        index.byRelative[item.relativePath] = item;
    }

    co_return index;
}

// Строит финальный план удаления: explicit delete + replace по relativePath.
DeletePlan buildDeletePlanWithReplace(const std::vector<int64_t> &explicitDeleteIdsOrdered,
                                      const std::vector<ManifestFileMeta> &orderedAddFiles,
                                      const ExistingFilesIndex &existingIndex,
                                      int64_t versionId)
{
    // Шаг 1: строгая проверка explicit delete ids (fail whole request на первом несоответствии).
    for (const int64_t deleteId : explicitDeleteIdsOrdered)
    {
        if (existingIndex.byId.find(deleteId) == existingIndex.byId.end())
        {
            Json::Value details(Json::objectValue);
            details["versionId"] = static_cast<Json::Int64>(versionId);
            details["deleteFileId"] = static_cast<Json::Int64>(deleteId);
            throwValidation("Invalid payload: deleteFileIds contains unknown id for this version", details);
        }
    }

    DeletePlan plan;
    plan.allDeleteIdsOrdered = explicitDeleteIdsOrdered;
    std::unordered_set<int64_t> allDeleteIdsSet(explicitDeleteIdsOrdered.begin(), explicitDeleteIdsOrdered.end());

    // Шаг 2: политика replace — старые fileId на тех же relativePath добавляем в delete-план.
    for (const auto &meta : orderedAddFiles)
    {
        auto existingIt = existingIndex.byRelative.find(meta.relativePath);
        if (existingIt == existingIndex.byRelative.end())
        {
            continue;
        }
        const int64_t replacedId = existingIt->second.id;
        if (allDeleteIdsSet.insert(replacedId).second)
        {
            plan.allDeleteIdsOrdered.push_back(replacedId);
        }
    }

    plan.rowsForStorage.reserve(plan.allDeleteIdsOrdered.size());
    for (const int64_t deleteId : plan.allDeleteIdsOrdered)
    {
        plan.rowsForStorage.push_back(existingIndex.byId.at(deleteId));
    }

    return plan;
}

MinioPlugin *requireMinioPlugin()
{
    auto *plugin = drogon::app().getPlugin<MinioPlugin>();
    if (!plugin)
    {
        throw HttpError("INTERNAL_ERROR", "MinioPlugin is not initialized", drogon::k500InternalServerError);
    }
    return plugin;
}

// Загружает новые файлы в MinIO и возвращает строки для последующего INSERT в БД.
std::vector<NewDbFileRow> uploadNewFilesToStorage(const std::vector<ManifestFileMeta> &orderedAddFiles,
                                                  int64_t versionId,
                                                  const std::string &bucket,
                                                  MinioClient &minio,
                                                  std::vector<UploadedObjectRef> &uploadedObjects)
{
    std::vector<NewDbFileRow> newRows;
    newRows.reserve(orderedAddFiles.size());
    for (const auto &meta : orderedAddFiles)
    {
        const std::string content(meta.filePart.fileContent());
        std::vector<uint8_t> data(content.begin(), content.end());
        // Пустой файл считаем ошибкой валидации, чтобы не создавать "битые" записи в storage/db.
        if (data.empty())
        {
            Json::Value details(Json::objectValue);
            details["partName"] = meta.partName;
            throwValidation("Invalid payload: uploaded file is empty", details);
        }

        const std::string objectKey = buildObjectKey(versionId, meta.relativePath);
        if (!minio.putObject(bucket, objectKey, data, "application/octet-stream"))
        {
            const std::string minioErr = minio.lastError();
            LOG_ERROR(std::string("ApplyDeltaTPFiles storage upload failed: versionId=") +
                      std::to_string(versionId) +
                      " objectKey=" + objectKey +
                      " error=" + minioErr);
            Json::Value details(Json::objectValue);
            details["bucket"] = bucket;
            details["objectKey"] = objectKey;
            details["partName"] = meta.partName;
            details["minioError"] = minioErr;
            throw HttpError("INTERNAL_ERROR",
                            "Failed to upload file to storage",
                            drogon::k500InternalServerError,
                            details);
        }

        // uploadedObjects нужен для компенсации, если дальше упадёт DB-транзакция.
        uploadedObjects.push_back({bucket, objectKey});
        NewDbFileRow row;
        row.relativePath = meta.relativePath;
        row.filenameOriginal = meta.filenameOriginal;
        row.sizeBytes = meta.sizeBytes;
        row.objectKey = objectKey;
        newRows.push_back(std::move(row));
    }
    return newRows;
}

// Применяет дельту в одной DB-транзакции: DELETE старых + INSERT новых.
drogon::Task<Json::Value> applyDbDeltaInTransaction(const std::shared_ptr<drogon::orm::DbClient> &dbClient,
                                                    int64_t versionId,
                                                    const std::string &bucket,
                                                    const DeletePlan &deletePlan,
                                                    const std::vector<NewDbFileRow> &newRows,
                                                    std::shared_ptr<drogon::orm::Transaction> &trans)
{
    // Внешний trans передаётся по ссылке, чтобы catch-блоки могли сделать rollback при исключении.
    trans = co_await dbClient->newTransactionCoro();

    if (!deletePlan.allDeleteIdsOrdered.empty())
    {
        auto deleteBinder = (*trans << makeDeleteByIdsSql(deletePlan.allDeleteIdsOrdered.size()));
        deleteBinder << versionId;
        for (const int64_t id : deletePlan.allDeleteIdsOrdered)
        {
            deleteBinder << id;
        }
        const auto deletedDbRows = co_await drogon::orm::internal::SqlAwaiter(std::move(deleteBinder));
        // Защита от гонок: если удалили меньше строк, чем планировали, считаем это конфликтом состояния.
        if (deletedDbRows.size() != deletePlan.allDeleteIdsOrdered.size())
        {
            Json::Value details(Json::objectValue);
            details["expectedDeleteCount"] = static_cast<Json::UInt64>(deletePlan.allDeleteIdsOrdered.size());
            details["actualDeleteCount"] = static_cast<Json::UInt64>(deletedDbRows.size());
            throw HttpError("CONFLICT",
                            "Concurrent modification detected during delete",
                            drogon::k409Conflict,
                            details);
        }
    }

    Json::Value addedFilesJson(Json::arrayValue);
    for (const auto &newRow : newRows)
    {
        auto insertBinder = (*trans << "INSERT INTO public.tech_process_files "
                                       "(version_id, bucket, object_key, filename_original, mime_type, "
                                       "size_bytes, relative_path, is_primary) "
                                       "VALUES ($1,$2,$3,$4,$5,$6,$7,$8) "
                                       "RETURNING id, relative_path, size_bytes");
        insertBinder << versionId
                     << bucket
                     << newRow.objectKey
                     << newRow.filenameOriginal
                     << "application/octet-stream"
                     << newRow.sizeBytes
                     << newRow.relativePath
                     << false;
        const auto inserted = co_await drogon::orm::internal::SqlAwaiter(std::move(insertBinder));
        if (inserted.empty())
        {
            throw HttpError("INTERNAL_ERROR",
                            "Database insert did not return created file id",
                            drogon::k500InternalServerError);
        }

        Json::Value addedItem(Json::objectValue);
        addedItem["fileId"] = static_cast<Json::Int64>(inserted[0]["id"].as<int64_t>());
        addedItem["relativePath"] = inserted[0]["relative_path"].as<std::string>();
        if (inserted[0]["size_bytes"].isNull())
        {
            addedItem["size"] = Json::Value(Json::nullValue);
        }
        else
        {
            addedItem["size"] = static_cast<Json::Int64>(inserted[0]["size_bytes"].as<int64_t>());
        }
        addedFilesJson.append(std::move(addedItem));
    }

    // trans reset = implicit commit при отсутствии исключений.
    trans.reset();
    co_return addedFilesJson;
}

// После commit удаляет старые объекты из MinIO; missing object трактуется как warning.
Json::Value deleteOldStorageObjectsPostCommit(MinioClient &minio, const std::vector<ExistingFileRow> &rowsForStorage)
{
    Json::Value warnings(Json::arrayValue);
    for (const auto &oldRow : rowsForStorage)
    {
        if (minio.deleteObject(oldRow.bucket, oldRow.objectKey))
        {
            continue;
        }

        const std::string minioErr = minio.lastError();
        Json::Value warning(Json::objectValue);
        warning["fileId"] = static_cast<Json::Int64>(oldRow.id);
        warning["objectKey"] = oldRow.objectKey;
        warning["minioError"] = minioErr;

        if (isStorageNotFoundError(minioErr))
        {
            warning["code"] = "storage_object_not_found";
            warning["message"] = "Storage object is already missing and treated as deleted";
            warnings.append(std::move(warning));
            LOG_WARNING(std::string("ApplyDeltaTPFiles storage object already missing: fileId=") +
                        std::to_string(oldRow.id) +
                        " objectKey=" + oldRow.objectKey);
            continue;
        }

        // Это не ломает успешный ответ: DB уже committed, возвращаем предупреждение в data.warnings.
        warning["code"] = "storage_delete_failed";
        warning["message"] = "Database updated but old storage object delete failed";
        warnings.append(std::move(warning));
        LOG_ERROR(std::string("ApplyDeltaTPFiles post-commit storage delete failed: fileId=") +
                  std::to_string(oldRow.id) +
                  " objectKey=" + oldRow.objectKey +
                  " error=" + minioErr);
    }
    return warnings;
}

// Единая точка rollback, чтобы не дублировать обработку ошибок в catch-блоках.
void rollbackTransactionIfNeeded(std::shared_ptr<drogon::orm::Transaction> &trans)
{
    if (!trans)
    {
        return;
    }
    try
    {
        trans->rollback();
    }
    catch (const std::exception &rollbackErr)
    {
        LOG_ERROR(std::string("ApplyDeltaTPFiles rollback failed: ") + rollbackErr.what());
    }
}

// Компенсация для уже загруженных объектов, если пайплайн прервался до успешного завершения.
void compensateUploadedObjects(MinioPlugin *minioPlugin, const std::vector<UploadedObjectRef> &uploadedObjects)
{
    if (minioPlugin)
    {
        for (const auto &obj : uploadedObjects)
        {
            if (!minioPlugin->client().deleteObject(obj.bucket, obj.objectKey))
            {
                LOG_ERROR(std::string("ApplyDeltaTPFiles compensation delete failed: bucket=") +
                          obj.bucket +
                          " objectKey=" + obj.objectKey);
            }
        }
    }
    else if (!uploadedObjects.empty())
    {
        LOG_CRITICAL(std::string("ApplyDeltaTPFiles compensation: MinioPlugin is null, orphaned objects count=") +
                     std::to_string(uploadedObjects.size()));
    }
}

Json::Value buildDeletedIdsJson(const std::vector<int64_t> &deleteIds)
{
    Json::Value deletedIdsJson(Json::arrayValue);
    for (const int64_t id : deleteIds)
    {
        deletedIdsJson.append(static_cast<Json::Int64>(id));
    }
    return deletedIdsJson;
}

// Формирует итоговый успешный ответ API в формате контракта клиента.
Json::Value makeSuccessBody(int64_t versionId,
                            const DeletePlan &deletePlan,
                            Json::Value addedFilesJson,
                            Json::Value warnings)
{
    Json::Value root(Json::objectValue);
    root["ok"] = true;
    root["data"]["versionId"] = static_cast<Json::Int64>(versionId);
    root["data"]["deletedCount"] = static_cast<Json::UInt64>(deletePlan.allDeleteIdsOrdered.size());
    root["data"]["addedCount"] = static_cast<Json::UInt64>(addedFilesJson.size());
    root["data"]["deletedFileIds"] = buildDeletedIdsJson(deletePlan.allDeleteIdsOrdered);
    root["data"]["addedFiles"] = std::move(addedFilesJson);
    if (!warnings.empty())
    {
        root["data"]["warnings"] = std::move(warnings);
    }
    return root;
}
} // namespace

drogon::Task<drogon::HttpResponsePtr>
ApplyDeltaTechProcessFilesController::applyDelta(drogon::HttpRequestPtr req)
{
    using namespace drogon;

    // Оркестратор pipeline: auth -> parse/validate -> plan -> storage/db apply -> response.
    std::shared_ptr<drogon::orm::Transaction> trans;
    std::vector<UploadedObjectRef> uploadedObjects;
    MinioPlugin *minioPlugin = nullptr;
    try
    {
        const std::string token = req->getHeader("token");
        TokenValidator validator;
        const auto tokenStatus = co_await validator.check(token, req->getPeerAddr().toIp());
        if (tokenStatus != TokenValidator::Status::Ok)
        {
            co_return makeAuthErrorResponse(tokenStatus);
        }

        // Этап валидации входа.
        drogon::MultiPartParser parser;
        const Json::Value payload = parseMultipartPayload(req, parser);
        const int64_t versionId = extractVersionId(payload);
        const auto orderedAddFiles = validateAndBuildAddManifest(payload, parser);
        const auto explicitDeleteIds = parseAndDedupeDeleteIds(payload);
        validateDeltaNotEmpty(explicitDeleteIds, orderedAddFiles);

        // Этап планирования дельты на основе текущего состояния БД.
        auto dbClient = drogon::app().getDbClient("default");
        co_await ensureVersionExists(dbClient, versionId);
        const auto existingIndex = co_await loadExistingVersionFiles(dbClient, versionId);
        const auto deletePlan = buildDeletePlanWithReplace(explicitDeleteIds, orderedAddFiles, existingIndex, versionId);

        // Этап применения: storage upload -> DB transaction -> post-commit storage cleanup.
        minioPlugin = requireMinioPlugin();
        MinioClient &minio = minioPlugin->client();
        const std::string bucket = minioPlugin->minioConfig().bucket;
        const auto newRows = uploadNewFilesToStorage(orderedAddFiles, versionId, bucket, minio, uploadedObjects);
        Json::Value addedFilesJson = co_await applyDbDeltaInTransaction(dbClient, versionId, bucket, deletePlan, newRows, trans);
        Json::Value warnings = deleteOldStorageObjectsPostCommit(minio, deletePlan.rowsForStorage);

        Json::Value root = makeSuccessBody(versionId, deletePlan, std::move(addedFilesJson), std::move(warnings));
        LOG_INFO(std::string("ApplyDeltaTPFiles success: versionId=") +
                 std::to_string(versionId) +
                 " deletedCount=" + std::to_string(deletePlan.allDeleteIdsOrdered.size()) +
                 " addedCount=" + std::to_string(newRows.size()));
        co_return makeJsonResponse(root, k200OK);
    }
    catch (const HttpError &e)
    {
        // Ошибка до/во время применения: откатываем DB и пытаемся компенсировать storage.
        rollbackTransactionIfNeeded(trans);
        compensateUploadedObjects(minioPlugin, uploadedObjects);

        if (e.status >= drogon::k500InternalServerError)
        {
            LOG_ERROR(std::string("ApplyDeltaTPFiles failed: code=") + e.code + " message=" + e.what());
        }
        else
        {
            LOG_WARNING(std::string("ApplyDeltaTPFiles rejected: code=") + e.code + " message=" + e.what());
        }
        co_return makeJsonResponse(makeErrorObj(e.code, e.what(), e.details), e.status);
    }
    catch (const drogon::orm::DrogonDbException &e)
    {
        // Отдельная ветка для DB-ошибок с маппингом на CONFLICT/INTERNAL_ERROR.
        rollbackTransactionIfNeeded(trans);
        compensateUploadedObjects(minioPlugin, uploadedObjects);

        const std::string dbError = e.base().what();
        if (dbError.find("ux_tech_process_files_version_relative_path") != std::string::npos)
        {
            Json::Value details(Json::objectValue);
            details["dbError"] = dbError;
            co_return makeJsonResponse(makeErrorObj("CONFLICT", "Relative path conflict", details), k409Conflict);
        }
        if (dbError.find("duplicate key value violates unique constraint") != std::string::npos)
        {
            Json::Value details(Json::objectValue);
            details["dbError"] = dbError;
            co_return makeJsonResponse(makeErrorObj("CONFLICT", "Duplicate file key conflict", details), k409Conflict);
        }

        LOG_ERROR(std::string("ApplyDeltaTPFiles db error: ") + dbError);
        co_return makeJsonResponse(makeErrorObj("INTERNAL_ERROR", "Database error"), k500InternalServerError);
    }
    catch (const std::exception &e)
    {
        // Safety-net для любых неожиданных исключений.
        rollbackTransactionIfNeeded(trans);
        compensateUploadedObjects(minioPlugin, uploadedObjects);

        LOG_ERROR(std::string("ApplyDeltaTPFiles fatal error: ") + e.what());
        co_return makeJsonResponse(makeErrorObj("INTERNAL_ERROR", "Internal error"), k500InternalServerError);
    }
}
