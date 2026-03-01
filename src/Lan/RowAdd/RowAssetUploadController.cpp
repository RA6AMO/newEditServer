#include "Lan/RowAdd/RowController.h"

#include "Loger/Logger.h"
#include "Storage/MinioPlugin.h"

#include <drogon/MultiPart.h>
#include <drogon/drogon.h>
#include <drogon/utils/Utilities.h>
#include <json/reader.h>

#include <cmath>
#include <optional>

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
} // namespace

drogon::Task<drogon::HttpResponsePtr> RowController::addBlueprint(drogon::HttpRequestPtr req)
{
    using namespace drogon;

    std::string uploadedBucket;
    std::string uploadedObjectKey;
    bool uploaded = false;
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
            LOG_ERROR(std::string("addBlueprint token validation failed: ") + msg);
            co_return makeJsonResponse(makeErrorObj(code, msg), httpCode);
        }

        if (req->contentType() != drogon::CT_MULTIPART_FORM_DATA)
        {
            co_return makeErrorResponse("bad_request", "Invalid payload: multipart/form-data is required", k400BadRequest);
        }

        drogon::MultiPartParser parser;
        if (parser.parse(req) != 0)
        {
            LOG_ERROR("addBlueprint parse error: failed to parse multipart body");
            co_return makeErrorResponse("bad_request", "Failed to parse multipart body", k400BadRequest);
        }
        const auto &params = parser.getParameters();
        auto payloadIt = params.find("payload");
        if (payloadIt == params.end())
        {
            co_return makeErrorResponse("bad_request", "Missing 'payload' field in request", k400BadRequest);
        }
        Json::Value payload;
        Json::Reader reader;
        if (!reader.parse(payloadIt->second, payload) || !payload.isObject())
        {
            co_return makeErrorResponse("bad_request", "Invalid JSON in payload field", k400BadRequest);
        }
        const auto &filesMap = parser.getFilesMap();
        auto fileIt = filesMap.find("file");
        if (fileIt == filesMap.end())
        {
            co_return makeErrorResponse("bad_request", "Missing 'file' part in multipart request", k400BadRequest);
        }

        const auto detailIdOpt = payload.isMember("detailId")
                                     ? parseInt64Loose(payload["detailId"])
                                     : (payload.isMember("rowId") ? parseInt64Loose(payload["rowId"]) : std::nullopt);
        if (!detailIdOpt || *detailIdOpt <= 0)
        {
            co_return makeErrorResponse("bad_request", "Invalid payload: detailId (or rowId) is required", k400BadRequest);
        }
        const auto blueprintIdOpt = payload.isMember("blueprintId") ? parseInt64Loose(payload["blueprintId"]) : std::nullopt;
        if (!blueprintIdOpt || *blueprintIdOpt <= 0)
        {
            co_return makeErrorResponse("bad_request", "Invalid payload: blueprintId is required", k400BadRequest);
        }

        const std::string correlationId = payload.isMember("correlationId") && payload["correlationId"].isString()
                                              ? payload["correlationId"].asString()
                                              : std::string();
        const std::string dbName = payload.isMember("dbName") && payload["dbName"].isString()
                                       ? payload["dbName"].asString()
                                       : std::string();
        const Json::Value draft = payload.isMember("draft") && payload["draft"].isObject()
                                      ? payload["draft"]
                                      : Json::Value(Json::objectValue);

        const auto content = fileIt->second.fileContent();
        std::vector<uint8_t> fileData(content.begin(), content.end());
        if (fileData.empty())
        {
            co_return makeErrorResponse("bad_request", "Uploaded file is empty", k400BadRequest);
        }
        const std::string filename = fileIt->second.getFileName();
        std::string mimeType = "application/octet-stream";
        if (payload.isMember("mimeType") && payload["mimeType"].isString() && !payload["mimeType"].asString().empty())
        {
            mimeType = payload["mimeType"].asString();
        }

        auto dbClient = drogon::app().getDbClient("default");
        auto trans = co_await dbClient->newTransactionCoro();

        std::string oldBucket;
        std::string oldObjectKey;
        {
            auto binder = (*trans << "SELECT id, bucket, object_key FROM public.blueprint_details WHERE id = $1 AND detail_id = $2 AND is_deleted = false");
            binder << *blueprintIdOpt << *detailIdOpt;
            const auto result = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
            if (result.empty())
            {
                Json::Value details(Json::objectValue);
                details["detailId"] = static_cast<Json::Int64>(*detailIdOpt);
                details["blueprintId"] = static_cast<Json::Int64>(*blueprintIdOpt);
                co_return makeJsonResponse(makeErrorObj("not_found", "Blueprint not found for detailId", details), k404NotFound);
            }
            if (!result[0]["bucket"].isNull())
            {
                oldBucket = result[0]["bucket"].as<std::string>();
            }
            if (!result[0]["object_key"].isNull())
            {
                oldObjectKey = result[0]["object_key"].as<std::string>();
            }
        }

        auto minioPlugin = drogon::app().getPlugin<MinioPlugin>();
        if (!minioPlugin)
        {
            co_return makeErrorResponse("internal", "MinioPlugin is not initialized", k500InternalServerError);
        }
        MinioClient &minio = minioPlugin->client();
        const std::string bucket = minioPlugin->minioConfig().bucket;
        const std::string uuid = drogon::utils::getUuid(true);
        std::string objectKey = "details_catalog/" + std::to_string(*detailIdOpt) + "/blueprint_" + std::to_string(*blueprintIdOpt) + "_" + uuid;
        const auto dotPos = filename.find_last_of('.');
        if (dotPos != std::string::npos && dotPos + 1 < filename.size())
        {
            objectKey += "." + filename.substr(dotPos + 1);
        }

        if (!minio.putObject(bucket, objectKey, fileData, mimeType))
        {
            Json::Value details(Json::objectValue);
            details["bucket"] = bucket;
            details["objectKey"] = objectKey;
            details["minioError"] = minio.lastError();
            LOG_ERROR(std::string("addBlueprint upload failed: bucket=") + bucket + " objectKey=" + objectKey + " error=" + minio.lastError());
            co_return makeJsonResponse(makeErrorObj("storage_error", "Failed to upload blueprint file", details), k500InternalServerError);
        }
        uploaded = true;
        uploadedBucket = bucket;
        uploadedObjectKey = objectKey;

        std::string blueprintName;
        if (draft.isMember("name") && draft["name"].isString())
        {
            blueprintName = draft["name"].asString();
        }
        std::string revision = "bootstrap";
        if (draft.isMember("revision") && draft["revision"].isString())
        {
            revision = draft["revision"].asString();
            if (revision.empty())
            {
                revision = "bootstrap";
            }
        }
        std::string status = "черновик";
        if (draft.isMember("status") && draft["status"].isString() && !draft["status"].asString().empty())
        {
            status = draft["status"].asString();
        }
        const bool hasComment = draft.isMember("comment") && draft["comment"].isString();
        std::string notes;
        if (hasComment)
        {
            notes = draft["comment"].asString();
        }

        auto updateBinder = (*trans
                             << "UPDATE public.blueprint_details "
                                "SET bucket = $1, object_key = $2, filename_original = $3, mime_type = $4, "
                                "size_bytes = $5, blue_name = COALESCE(NULLIF($6, ''), blue_name), "
                                "revision = $7, status = $8, notes = CASE WHEN $9 THEN $10 ELSE notes END, updated_at = now() "
                                "WHERE id = $11 AND detail_id = $12");
        updateBinder << bucket
                     << objectKey
                     << filename
                     << mimeType
                     << static_cast<int64_t>(fileData.size())
                     << blueprintName
                     << revision
                     << status
                     << hasComment
                     << notes
                     << *blueprintIdOpt
                     << *detailIdOpt;
        const auto updateRes = co_await drogon::orm::internal::SqlAwaiter(std::move(updateBinder));
        if (updateRes.affectedRows() == 0)
        {
            throw std::runtime_error("Blueprint row vanished during update");
        }

        // Удаляем из MinIO старый файл чертежа, если он был и отличается от нового.
        if (!oldObjectKey.empty() && (oldBucket != bucket || oldObjectKey != objectKey))
        {
            std::string ob = oldBucket.empty() ? minioPlugin->minioConfig().bucket : oldBucket;
            (void)minio.deleteObject(ob, oldObjectKey);
        }

        Json::Value root(Json::objectValue);
        root["ok"] = true;
        root["data"]["detailId"] = static_cast<Json::Int64>(*detailIdOpt);
        root["data"]["blueprintId"] = static_cast<Json::Int64>(*blueprintIdOpt);
        if (!correlationId.empty())
        {
            root["data"]["correlationId"] = correlationId;
        }
        if (!dbName.empty())
        {
            root["data"]["dbName"] = dbName;
        }
        co_return makeJsonResponse(root, k200OK);
    }
    catch (const std::exception &e)
    {
        if (uploaded)
        {
            if (auto minioPlugin = drogon::app().getPlugin<MinioPlugin>())
            {
                (void)minioPlugin->client().deleteObject(uploadedBucket, uploadedObjectKey);
            }
        }
        LOG_ERROR(std::string("addBlueprint fatal error: ") + e.what());
        co_return makeErrorResponse("internal", "Internal error: " + std::string(e.what()), k500InternalServerError);
    }
}

drogon::Task<drogon::HttpResponsePtr> RowController::createBlueprintWithFile(drogon::HttpRequestPtr req)
{
    using namespace drogon;

    std::string uploadedBucket;
    std::string uploadedObjectKey;
    bool uploaded = false;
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
            LOG_ERROR(std::string("createBlueprintWithFile token validation failed: ") + msg);
            co_return makeJsonResponse(makeErrorObj(code, msg), httpCode);
        }

        if (req->contentType() != drogon::CT_MULTIPART_FORM_DATA)
        {
            co_return makeErrorResponse("bad_request", "Invalid payload: multipart/form-data is required", k400BadRequest);
        }

        drogon::MultiPartParser parser;
        if (parser.parse(req) != 0)
        {
            LOG_ERROR("createBlueprintWithFile parse error: failed to parse multipart body");
            co_return makeErrorResponse("bad_request", "Failed to parse multipart body", k400BadRequest);
        }

        const auto &params = parser.getParameters();
        auto payloadIt = params.find("payload");
        if (payloadIt == params.end())
        {
            co_return makeErrorResponse("bad_request", "Missing 'payload' field in request", k400BadRequest);
        }
        Json::Value payload;
        Json::Reader reader;
        if (!reader.parse(payloadIt->second, payload) || !payload.isObject())
        {
            co_return makeErrorResponse("bad_request", "Invalid JSON in payload field", k400BadRequest);
        }

        const auto &filesMap = parser.getFilesMap();
        auto fileIt = filesMap.find("file");
        if (fileIt == filesMap.end())
        {
            co_return makeErrorResponse("bad_request", "Missing 'file' part in multipart request", k400BadRequest);
        }

        const auto detailGlobalIdOpt =
            payload.isMember("detail_global_id") ? parseInt64Loose(payload["detail_global_id"]) : std::nullopt;
        if (!detailGlobalIdOpt || *detailGlobalIdOpt <= 0)
        {
            co_return makeErrorResponse("bad_request", "Invalid payload: detail_global_id is required", k400BadRequest);
        }

        const Json::Value draft = payload.isMember("draft") && payload["draft"].isObject()
                                      ? payload["draft"]
                                      : Json::Value(Json::objectValue);

        const auto content = fileIt->second.fileContent();
        std::vector<uint8_t> fileData(content.begin(), content.end());
        if (fileData.empty())
        {
            co_return makeErrorResponse("bad_request", "Uploaded file is empty", k400BadRequest);
        }

        const std::string filename = fileIt->second.getFileName();
        std::string mimeType = "application/octet-stream";
        if (payload.isMember("mimeType") && payload["mimeType"].isString() && !payload["mimeType"].asString().empty())
        {
            mimeType = payload["mimeType"].asString();
        }

        auto dbClient = drogon::app().getDbClient("default");
        auto trans = co_await dbClient->newTransactionCoro();

        int64_t detailId = 0;
        std::string partNumber;
        {
            auto binder = (*trans
                           << "SELECT id, part_number FROM public.details_catalog "
                              "WHERE global_id = $1 AND is_deleted = false");
            binder << *detailGlobalIdOpt;
            const auto result = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
            if (result.empty())
            {
                Json::Value details(Json::objectValue);
                details["detail_global_id"] = static_cast<Json::Int64>(*detailGlobalIdOpt);
                co_return makeJsonResponse(makeErrorObj("not_found", "Detail not found for detail_global_id", details), k404NotFound);
            }
            detailId = result[0]["id"].as<int64_t>();
            partNumber = result[0]["part_number"].as<std::string>();
        }

        auto minioPlugin = drogon::app().getPlugin<MinioPlugin>();
        if (!minioPlugin)
        {
            co_return makeErrorResponse("internal", "MinioPlugin is not initialized", k500InternalServerError);
        }
        MinioClient &minio = minioPlugin->client();
        const std::string bucket = minioPlugin->minioConfig().bucket;
        const std::string uuid = drogon::utils::getUuid(true);
        std::string objectKey = "details_catalog/" + std::to_string(detailId) + "/blueprint_" + uuid;
        const auto dotPos = filename.find_last_of('.');
        if (dotPos != std::string::npos && dotPos + 1 < filename.size())
        {
            objectKey += "." + filename.substr(dotPos + 1);
        }

        if (!minio.putObject(bucket, objectKey, fileData, mimeType))
        {
            Json::Value details(Json::objectValue);
            details["bucket"] = bucket;
            details["objectKey"] = objectKey;
            details["minioError"] = minio.lastError();
            LOG_ERROR(std::string("createBlueprintWithFile upload failed: bucket=") + bucket + " objectKey=" + objectKey +
                      " error=" + minio.lastError());
            co_return makeJsonResponse(makeErrorObj("storage_error", "Failed to upload blueprint file", details), k500InternalServerError);
        }
        uploaded = true;
        uploadedBucket = bucket;
        uploadedObjectKey = objectKey;

        std::string blueprintName;
        if (draft.isMember("name") && draft["name"].isString())
        {
            blueprintName = draft["name"].asString();
        }
        std::string revision = "bootstrap";
        if (draft.isMember("revision") && draft["revision"].isString())
        {
            revision = draft["revision"].asString();
            if (revision.empty())
            {
                revision = "bootstrap";
            }
        }
        std::string status = "черновик";
        if (draft.isMember("status") && draft["status"].isString() && !draft["status"].asString().empty())
        {
            status = draft["status"].asString();
        }
        const bool hasComment = draft.isMember("comment") && draft["comment"].isString();
        std::string notes;
        if (hasComment)
        {
            notes = draft["comment"].asString();
        }

        auto insertBinder = (*trans
                             << "INSERT INTO public.blueprint_details "
                                "(detail_id, detail_global_id, blue_code, blue_name, revision, status, notes, "
                                "bucket, object_key, filename_original, mime_type, size_bytes) "
                                "VALUES ($1, $2, $3, COALESCE(NULLIF($4, ''), NULL), $5, $6, "
                                "CASE WHEN $7 THEN $8 ELSE NULL END, $9, $10, $11, $12, $13) "
                                "RETURNING global_id");
        insertBinder << detailId
                     << *detailGlobalIdOpt
                     << partNumber
                     << blueprintName
                     << revision
                     << status
                     << hasComment
                     << notes
                     << bucket
                     << objectKey
                     << filename
                     << mimeType
                     << static_cast<int64_t>(fileData.size());
        const auto insertRes = co_await drogon::orm::internal::SqlAwaiter(std::move(insertBinder));
        if (insertRes.empty())
        {
            throw std::runtime_error("blueprint insert returned no global_id");
        }
        const auto blueprintGlobalId = insertRes[0]["global_id"].as<int64_t>();

        Json::Value root(Json::objectValue);
        root["ok"] = true;
        root["data"]["global_id"] = static_cast<Json::Int64>(blueprintGlobalId);
        co_return makeJsonResponse(root, k200OK);
    }
    
    catch (const std::exception &e)
    {
        if (uploaded)
        {
            if (auto minioPlugin = drogon::app().getPlugin<MinioPlugin>())
            {
                (void)minioPlugin->client().deleteObject(uploadedBucket, uploadedObjectKey);
            }
        }
        LOG_ERROR(std::string("createBlueprintWithFile fatal error: ") + e.what());
        co_return makeErrorResponse("internal", "Internal error: " + std::string(e.what()), k500InternalServerError);
    }
}

drogon::Task<drogon::HttpResponsePtr> RowController::addTechProcess(drogon::HttpRequestPtr req)
{
    using namespace drogon;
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
            LOG_ERROR(std::string("addTechProcess token validation failed: ") + msg);
            co_return makeJsonResponse(makeErrorObj(code, msg), httpCode);
        }

        Json::Value payload;
        if (req->contentType() == drogon::CT_MULTIPART_FORM_DATA)
        {
            drogon::MultiPartParser parser;
            if (parser.parse(req) != 0)
            {
                LOG_ERROR("addTechProcess parse error: failed to parse request body");
                co_return makeErrorResponse("bad_request", "Failed to parse request body", k400BadRequest);
            }
            const auto &params = parser.getParameters();
            auto payloadIt = params.find("payload");
            if (payloadIt == params.end())
            {
                co_return makeErrorResponse("bad_request", "Missing 'payload' field in request", k400BadRequest);
            }
            Json::Reader reader;
            if (!reader.parse(payloadIt->second, payload))
            {
                co_return makeErrorResponse("bad_request", "Invalid JSON in payload field", k400BadRequest);
            }
        }
        else
        {
            const std::string body(req->body());
            if (body.empty())
            {
                co_return makeErrorResponse("bad_request", "Empty request body", k400BadRequest);
            }
            Json::Reader reader;
            if (!reader.parse(body, payload))
            {
                co_return makeErrorResponse("bad_request", "Invalid JSON in request body", k400BadRequest);
            }
        }

        Json::Value root(Json::objectValue);
        root["ok"] = true;
        root["data"]["implemented"] = false;
        root["data"]["message"] = "tech process upload endpoint stub";
        if (payload.isObject())
        {
            if (payload.isMember("detailId"))
            {
                root["data"]["detailId"] = payload["detailId"];
            }
            if (payload.isMember("techProcessId"))
            {
                root["data"]["techProcessId"] = payload["techProcessId"];
            }
            if (payload.isMember("dbName"))
            {
                root["data"]["dbName"] = payload["dbName"];
            }
        }
        co_return makeJsonResponse(root, k200OK);
    }
    catch (const std::exception &e)
    {
        LOG_ERROR(std::string("addTechProcess fatal error: ") + e.what());
        co_return makeErrorResponse("internal", "Internal error: " + std::string(e.what()), k500InternalServerError);
    }
}

