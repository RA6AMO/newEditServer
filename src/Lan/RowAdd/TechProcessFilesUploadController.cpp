#include "Lan/RowAdd/TechProcessFilesUploadController.h"

#include "Loger/Logger.h"
#include "Storage/MinioPlugin.h"

#include <drogon/MultiPart.h>
#include <drogon/drogon.h>
#include <drogon/orm/Exception.h>
#include <drogon/utils/Utilities.h>
#include <json/reader.h>

#include <algorithm>
#include <cmath>
#include <cctype>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace
{
Json::Value makeErrorObj(const std::string &code,
                         const std::string &message,
                         const Json::Value &details = Json::nullValue)
{
    Json::Value root;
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

std::string buildObjectKey(int64_t versionId,
                           const std::string &dbName,
                           const std::string &relativePath)
{
    return "tech_process_versions/" + std::to_string(versionId) + "/" + dbName + "/" + relativePath;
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

struct HttpError
{
    std::string code;
    std::string message;
    drogon::HttpStatusCode status = drogon::k400BadRequest;
    Json::Value details;
};

void throwBadRequest(const std::string &message)
{
    throw HttpError{"bad_request", message, drogon::k400BadRequest, Json::Value(Json::objectValue)};
}

struct ManifestFileMeta
{
    std::string partName;
    std::string relativePath;
    std::string filenameOriginal;
    int64_t sizeBytes = 0;
    const drogon::HttpFile *filePart = nullptr;
};
} // namespace

drogon::Task<drogon::HttpResponsePtr> TechProcessFilesUploadController::uploadBatch(drogon::HttpRequestPtr req)
{
    using namespace drogon;

    std::shared_ptr<drogon::orm::Transaction> trans;
    std::vector<std::pair<std::string, std::string>> uploadedObjects;
    MinioPlugin *minioPlugin = nullptr;
    try
    {
        const std::string token = req->getHeader("token");
        TokenValidator validator;
        auto tokenStatus = co_await validator.check(token, req->getPeerAddr().toIp());
        if (tokenStatus != TokenValidator::Status::Ok)
        {
            const auto httpCode = TokenValidator::toHttpCode(tokenStatus);
            const std::string msg = TokenValidator::toError(tokenStatus);
            const std::string code = (httpCode == k401Unauthorized) ? "unauthorized" : "internal";
            co_return makeJsonResponse(makeErrorObj(code, msg), httpCode);
        }

        if (req->contentType() != drogon::CT_MULTIPART_FORM_DATA)
        {
            co_return makeJsonResponse(makeErrorObj("bad_request", "Invalid payload: multipart/form-data is required"),
                                       k400BadRequest);
        }

        drogon::MultiPartParser parser;
        if (parser.parse(req) != 0)
        {
            LOG_ERROR("TechProcessFilesUploadController parse error: failed to parse multipart body");
            co_return makeJsonResponse(makeErrorObj("bad_request", "Failed to parse multipart body"), k400BadRequest);
        }

        const auto &params = parser.getParameters();
        auto payloadIt = params.find("payload");
        if (payloadIt == params.end())
        {
            throwBadRequest("Missing 'payload' field in request");
        }

        Json::Value payload;
        Json::Reader reader;
        if (!reader.parse(payloadIt->second, payload) || !payload.isObject())
        {
            throwBadRequest("Invalid JSON in payload field");
        }

        const auto versionIdOpt = payload.isMember("versionId") ? parseInt64Loose(payload["versionId"]) : std::nullopt;
        if (!versionIdOpt || *versionIdOpt <= 0)
        {
            throwBadRequest("Invalid payload: versionId is required");
        }
        const int64_t versionId = *versionIdOpt;

        const std::string dbName = payload.isMember("dbName") && payload["dbName"].isString()
                                       ? payload["dbName"].asString()
                                       : std::string();
        if (!isSafeIdentifier(dbName))
        {
            throwBadRequest("Invalid payload: dbName is required and must be safe identifier");
        }

        const Json::Value filesManifest = payload["files"];
        if (!filesManifest.isArray() || filesManifest.empty())
        {
            throwBadRequest("Invalid payload: files must be non-empty array");
        }

        auto dbClient = drogon::app().getDbClient("default");
        {
            auto binder = (*dbClient << "SELECT id FROM public.tech_process_versions WHERE id = $1");
            binder << versionId;
            const auto rows = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
            if (rows.empty())
            {
                Json::Value details(Json::objectValue);
                details["versionId"] = static_cast<Json::Int64>(versionId);
                co_return makeJsonResponse(makeErrorObj("not_found", "Version not found", details), k404NotFound);
            }
        }

        const auto &filesMap = parser.getFilesMap();
        std::unordered_set<std::string> usedPartNames;
        std::unordered_set<std::string> usedRelativePaths;
        std::vector<ManifestFileMeta> orderedFiles;
        orderedFiles.reserve(filesManifest.size());

        for (Json::ArrayIndex i = 0; i < filesManifest.size(); ++i)
        {
            const Json::Value &item = filesManifest[i];
            if (!item.isObject())
            {
                throwBadRequest("Invalid payload: files item must be object");
            }

            const auto partNameOpt = extractRequiredNonEmptyString(item, "partName");
            if (!partNameOpt)
            {
                throwBadRequest("Invalid payload: files.partName is required");
            }
            const std::string &partName = *partNameOpt;
            if (usedPartNames.find(partName) != usedPartNames.end())
            {
                throwBadRequest("Invalid payload: duplicate files.partName: " + partName);
            }

            auto it = filesMap.find(partName);
            if (it == filesMap.end())
            {
                throwBadRequest("Missing file part for payload file item: " + partName);
            }

            const auto relativePathOpt = normalizeRelativePath(item);
            if (!relativePathOpt)
            {
                throwBadRequest("Invalid payload: files.relativePath is required and must be valid");
            }
            const std::string &relativePath = *relativePathOpt;
            if (usedRelativePaths.find(relativePath) != usedRelativePaths.end())
            {
                throwBadRequest("Invalid payload: duplicate files.relativePath: " + relativePath);
            }

            const auto filenameOriginalOpt = extractRequiredNonEmptyString(item, "filenameOriginal");
            if (!filenameOriginalOpt)
            {
                throwBadRequest("Invalid payload: files.filenameOriginal is required");
            }

            const auto sizeBytesOpt = item.isMember("sizeBytes") ? parseInt64Loose(item["sizeBytes"]) : std::nullopt;
            if (!sizeBytesOpt || *sizeBytesOpt < 0)
            {
                throwBadRequest("Invalid payload: files.sizeBytes must be non-negative integer");
            }

            usedPartNames.insert(partName);
            usedRelativePaths.insert(relativePath);
            orderedFiles.push_back(
                ManifestFileMeta{partName, relativePath, *filenameOriginalOpt, *sizeBytesOpt, &it->second});
        }

        for (const auto &kv : filesMap)
        {
            if (!kv.first.starts_with("file_"))
            {
                continue;
            }
            if (usedPartNames.find(kv.first) == usedPartNames.end())
            {
                throwBadRequest("Unexpected file part without payload manifest: " + kv.first);
            }
        }

        minioPlugin = drogon::app().getPlugin<MinioPlugin>();
        if (!minioPlugin)
        {
            co_return makeJsonResponse(makeErrorObj("internal", "MinioPlugin is not initialized"),
                                       k500InternalServerError);
        }
        MinioClient &minio = minioPlugin->client();
        const std::string bucket = minioPlugin->minioConfig().bucket;

        trans = co_await dbClient->newTransactionCoro();

        for (size_t i = 0; i < orderedFiles.size(); ++i)
        {
            const auto &manifestFile = orderedFiles[i];
            const auto &filePart = *manifestFile.filePart;
            const std::string objectKey = buildObjectKey(versionId, dbName, manifestFile.relativePath);
            const std::string mimeType = "application/octet-stream";
            const auto content = filePart.fileContent();
            std::vector<uint8_t> data(content.begin(), content.end());
            if (data.empty())
            {
                throwBadRequest("Invalid payload: uploaded file is empty");
            }

            if (!minio.putObject(bucket, objectKey, data, mimeType))
            {
                const std::string minioErr = minio.lastError();
                LOG_ERROR(std::string("TechProcessFilesUploadController storage_error: versionId=") +
                          std::to_string(versionId) +
                          " objectKey=" + objectKey + " minioError=" + minioErr);
                Json::Value details(Json::objectValue);
                details["bucket"] = bucket;
                details["objectKey"] = objectKey;
                details["minioError"] = minioErr;
                throw HttpError{"storage_error",
                                "Failed to upload file to storage",
                                k500InternalServerError,
                                details};
            }
            uploadedObjects.push_back({bucket, objectKey});

            auto binder = (*trans << "INSERT INTO public.tech_process_files "
                                     "(version_id, bucket, object_key, filename_original, mime_type, "
                                     "size_bytes, relative_path, is_primary) "
                                     "VALUES ($1,$2,$3,$4,$5,$6,$7,$8)");
            binder << versionId
                   << bucket
                   << objectKey
                   << manifestFile.filenameOriginal
                   << mimeType
                   << manifestFile.sizeBytes
                   << manifestFile.relativePath
                   << (i == 0);
            (void)co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
        }

        Json::Value root(Json::objectValue);
        root["ok"] = true;
        root["data"]["versionId"] = static_cast<Json::Int64>(versionId);
        root["data"]["dbName"] = dbName;
        co_return makeJsonResponse(root, k200OK);
    }
    catch (const HttpError &e)
    {
        if (trans)
        {
            try
            {
                trans->rollback();
            }
            catch (const std::exception &rollbackErr)
            {
                LOG_ERROR(std::string("TechProcessFilesUploadController rollback failed: ") + rollbackErr.what());
            }
        }
        if (minioPlugin)
        {
            for (const auto &obj : uploadedObjects)
            {
                if (!minioPlugin->client().deleteObject(obj.first, obj.second))
                {
                    LOG_ERROR(std::string("TechProcessFilesUploadController rollback MinIO delete failed: bucket=") +
                              obj.first + " objectKey=" + obj.second);
                }
            }
        }
        else if (!uploadedObjects.empty())
        {
            LOG_CRITICAL(std::string("TechProcessFilesUploadController rollback: MinioPlugin is null, orphaned ") +
                         std::to_string(uploadedObjects.size()) + " objects in MinIO");
        }
        co_return makeJsonResponse(makeErrorObj(e.code, e.message, e.details), e.status);
    }
    catch (const drogon::orm::DrogonDbException &e)
    {
        if (trans)
        {
            try
            {
                trans->rollback();
            }
            catch (const std::exception &rollbackErr)
            {
                LOG_ERROR(std::string("TechProcessFilesUploadController rollback failed: ") + rollbackErr.what());
            }
        }
        if (minioPlugin)
        {
            for (const auto &obj : uploadedObjects)
            {
                if (!minioPlugin->client().deleteObject(obj.first, obj.second))
                {
                    LOG_ERROR(std::string("TechProcessFilesUploadController rollback MinIO delete failed: bucket=") +
                              obj.first + " objectKey=" + obj.second);
                }
            }
        }
        else if (!uploadedObjects.empty())
        {
            LOG_CRITICAL(std::string("TechProcessFilesUploadController rollback: MinioPlugin is null, orphaned ") +
                         std::to_string(uploadedObjects.size()) + " objects in MinIO");
        }

        const std::string dbError = e.base().what();
        if (dbError.find("ux_tech_process_files_version_relative_path") != std::string::npos)
        {
            co_return makeJsonResponse(makeErrorObj("conflict", "Relative path already exists in this version"),
                                       k409Conflict);
        }
        if (dbError.find("duplicate key value violates unique constraint") != std::string::npos)
        {
            co_return makeJsonResponse(makeErrorObj("conflict", "Duplicate file object for this version"),
                                       k409Conflict);
        }

        LOG_ERROR(std::string("TechProcessFilesUploadController db error: ") + dbError);
        co_return makeJsonResponse(makeErrorObj("internal", "Database error"), k500InternalServerError);
    }
    catch (const std::exception &e)
    {
        if (trans)
        {
            try
            {
                trans->rollback();
            }
            catch (const std::exception &rollbackErr)
            {
                LOG_ERROR(std::string("TechProcessFilesUploadController rollback failed: ") + rollbackErr.what());
            }
        }
        if (minioPlugin)
        {
            for (const auto &obj : uploadedObjects)
            {
                if (!minioPlugin->client().deleteObject(obj.first, obj.second))
                {
                    LOG_ERROR(std::string("TechProcessFilesUploadController rollback MinIO delete failed: bucket=") +
                              obj.first + " objectKey=" + obj.second);
                }
            }
        }
        else if (!uploadedObjects.empty())
        {
            LOG_CRITICAL(std::string("TechProcessFilesUploadController rollback: MinioPlugin is null, orphaned ") +
                         std::to_string(uploadedObjects.size()) + " objects in MinIO");
        }

        LOG_ERROR(std::string("TechProcessFilesUploadController fatal error: ") + e.what());
        co_return makeJsonResponse(makeErrorObj("internal", "Internal error: " + std::string(e.what())),
                                   k500InternalServerError);
    }
}
