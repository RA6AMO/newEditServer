#include "Lan/CellUpdate/CellUpdateController.h"
#include "Lan/CellUpdate/CellUpdateErrors.h"
#include "Lan/CellUpdate/CellUpdateService.h"
#include "Lan/BlueprintSelector.h"
#include "Helpers/RequestJsonLogger.h"
#include "Loger/Logger.h"
#include "Storage/MinioPlugin.h"

#include <drogon/drogon.h>
#include <drogon/MultiPart.h>
#include <drogon/utils/Utilities.h>
#include <json/reader.h>

#include <cmath>
#include <optional>
#include <sstream>
#include <unordered_set>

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

drogon::Task<drogon::HttpResponsePtr> CellUpdateController::updateCell(drogon::HttpRequestPtr req)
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
            LOG_ERROR(std::string("updateCell token validation failed: ") + msg);
            co_return makeJsonResponse(makeErrorObj(code, msg), httpCode);
        }

        ParsedRequest parsed;
        try
        {
            parsed = parseMultipartRequest(req);
        }
        catch (const std::exception &e)
        {
            LOG_ERROR(std::string("updateCell parse error: ") + e.what());
            co_return makeErrorResponse("bad_request",
                                        "Failed to parse request payload: " + std::string(e.what()),
                                        k400BadRequest);
        }

        if (!parsed.payload.isObject())
        {
            LOG_ERROR("updateCell: invalid payload, expected JSON object");
            co_return makeErrorResponse("bad_request",
                                        "Invalid payload: expected JSON object",
                                        k400BadRequest);
        }

        // Best-effort лог входящего запроса (payload + metadata attachments).
        //(void)RequestJsonLogger{}.log(parsed);

        try
        {
            CellUpdateService service;
            const WriteResult result = co_await service.update(parsed);
            const std::string dbName = parsed.payload.isMember("dbName") && parsed.payload["dbName"].isString()
                                           ? parsed.payload["dbName"].asString()
                                           : std::string();
            co_return makeSuccessResponse(result.rowId, dbName, result.extra);
        }
        catch (const CellUpdateError &e)
        {
            LOG_ERROR(std::string("updateCell CellUpdateError: code=") + e.code() + " message=" + e.what());
            co_return makeJsonResponse(makeErrorObj(e.code(), e.what(), e.details()), e.status());
        }
    }
    catch (const std::exception &e)
    {
        LOG_ERROR(std::string("updateCell fatal error: ") + e.what());
        co_return makeErrorResponse("internal",
                                    "Internal error: " + std::string(e.what()),
                                    k500InternalServerError);
    }
}

drogon::Task<drogon::HttpResponsePtr> CellUpdateController::updateBlueprint(drogon::HttpRequestPtr req)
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
            LOG_ERROR(std::string("updateBlueprint token validation failed: ") + msg);
            co_return makeJsonResponse(makeErrorObj(code, msg), httpCode);
        }

        if (req->contentType() != CT_MULTIPART_FORM_DATA)
        {
            LOG_ERROR("updateBlueprint: invalid content type, multipart/form-data is required");
            co_return makeErrorResponse("bad_request", "Invalid payload: multipart/form-data is required", k400BadRequest);
        }

        MultiPartParser parser;
        if (parser.parse(req) != 0)
        {
            LOG_ERROR("updateBlueprint parse error: failed to parse multipart body");
            co_return makeErrorResponse("bad_request", "Failed to parse multipart body", k400BadRequest);
        }
        const auto &params = parser.getParameters();
        auto payloadIt = params.find("payload");
        if (payloadIt == params.end())
        {
            LOG_ERROR("updateBlueprint: missing 'payload' field in request");
            co_return makeErrorResponse("bad_request", "Missing 'payload' field in request", k400BadRequest);
        }
        Json::Value payload;
        Json::Reader reader;
        if (!reader.parse(payloadIt->second, payload) || !payload.isObject())
        {
            LOG_ERROR("updateBlueprint: invalid JSON in payload field");
            co_return makeErrorResponse("bad_request", "Invalid JSON in payload field", k400BadRequest);
        }
        const auto &filesMap = parser.getFilesMap();
        auto fileIt = filesMap.find("file");
        if (fileIt == filesMap.end())
        {
            LOG_ERROR("updateBlueprint: missing 'file' part in multipart request");
            co_return makeErrorResponse("bad_request", "Missing 'file' part in multipart request", k400BadRequest);
        }

        const auto globalIdOpt = payload.isMember("global_id") ? parseInt64Loose(payload["global_id"]) : std::nullopt;
        if (!globalIdOpt || *globalIdOpt <= 0)
        {
            LOG_ERROR("updateBlueprint: invalid or missing global_id (required, must be positive)");
            co_return makeErrorResponse("bad_request", "Invalid payload: global_id is required and must be positive", k400BadRequest);
        }
        const int64_t detailGlobalId = *globalIdOpt;

        const Json::Value draft = payload.isMember("draft") && payload["draft"].isObject()
                                      ? payload["draft"]
                                      : Json::Value(Json::objectValue);

        auto dbClient = app().getDbClient("default");
        int64_t detailId = 0;
        {
            auto binder = (*dbClient << "SELECT id FROM public.details_catalog WHERE global_id = $1 AND is_deleted = false");
            binder << detailGlobalId;
            const auto detailResult = co_await orm::internal::SqlAwaiter(std::move(binder));
            if (detailResult.empty())
            {
                LOG_ERROR(std::string("updateBlueprint: detail not found for global_id=") + std::to_string(detailGlobalId));
                Json::Value details(Json::objectValue);
                details["globalId"] = static_cast<Json::Int64>(detailGlobalId);
                co_return makeJsonResponse(makeErrorObj("not_found", "Detail not found for global_id", details), k404NotFound);
            }
            detailId = detailResult[0]["id"].as<int64_t>();
        }

        const auto metaOpt = co_await selectMainBlueprintByDetailIdIncludingBootstrap(dbClient, detailId);
        if (!metaOpt)
        {
            LOG_ERROR(std::string("updateBlueprint: no blueprint found for detail global_id=") + std::to_string(detailGlobalId));
            Json::Value details(Json::objectValue);
            details["globalId"] = static_cast<Json::Int64>(detailGlobalId);
            co_return makeJsonResponse(makeErrorObj("not_found", "No blueprint found for detail", details), k404NotFound);
        }
        const BlueprintFileMeta &meta = *metaOpt;
        const int64_t blueprintId = meta.id;
        const std::string oldBucket = meta.bucket;
        const std::string oldObjectKey = meta.objectKey;

        const auto content = fileIt->second.fileContent();
        std::vector<uint8_t> fileData(content.begin(), content.end());
        if (fileData.empty())
        {
            LOG_ERROR("updateBlueprint: uploaded file is empty");
            co_return makeErrorResponse("bad_request", "Uploaded file is empty", k400BadRequest);
        }
        const std::string filename = fileIt->second.getFileName();
        std::string mimeType = "application/octet-stream";

        auto minioPlugin = app().getPlugin<MinioPlugin>();
        if (!minioPlugin)
        {
            LOG_ERROR("updateBlueprint: MinioPlugin is not initialized");
            co_return makeErrorResponse("internal", "MinioPlugin is not initialized", k500InternalServerError);
        }
        MinioClient &minio = minioPlugin->client();
        const std::string bucket = minioPlugin->minioConfig().bucket;
        const std::string uuid = utils::getUuid(true);
        std::string objectKey = "details_catalog/" + std::to_string(detailId) + "/blueprint_" + std::to_string(blueprintId) + "_" + uuid;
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
            LOG_ERROR(std::string("updateBlueprint upload failed: bucket=") + bucket + " objectKey=" + objectKey + " error=" + minio.lastError());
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

        auto updateBinder = (*dbClient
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
                     << blueprintId
                     << detailId;
        const auto updateRes = co_await orm::internal::SqlAwaiter(std::move(updateBinder));
        if (updateRes.affectedRows() == 0)
        {
            LOG_ERROR("updateBlueprint: blueprint row vanished during update (affectedRows=0)");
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
        root["data"]["global_id"] = static_cast<Json::Int64>(meta.globalId);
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
        LOG_ERROR(std::string("updateBlueprint fatal error: ") + e.what());
        co_return makeErrorResponse("internal", "Internal error: " + std::string(e.what()), k500InternalServerError);
    }
}

CellUpdateController::ParsedRequest CellUpdateController::parseMultipartRequest(drogon::HttpRequestPtr req) const
{
    ParsedRequest result;

    if (req->contentType() == drogon::CT_MULTIPART_FORM_DATA)
    {
        drogon::MultiPartParser parser;
        if (parser.parse(req) != 0)
        {
            throw std::runtime_error("Failed to parse request body");
        }

        const auto &params = parser.getParameters();
        auto payloadIt = params.find("payload");
        if (payloadIt == params.end())
        {
            throw std::runtime_error("Missing 'payload' field in request");
        }

        Json::Reader reader;
        if (!reader.parse(payloadIt->second, result.payload))
        {
            throw std::runtime_error("Invalid JSON in payload field");
        }

        const auto filesMap = parser.getFilesMap();
        if (result.payload.isObject() && result.payload.isMember("attachments"))
        {
            const Json::Value &attachments = result.payload["attachments"];
            if (!attachments.isArray())
            {
                throw std::runtime_error("Invalid payload: attachments must be array");
            }
            if (attachments.empty())
            {
                return result;
            }
            if (filesMap.empty())
            {
                throw std::runtime_error("Invalid payload: attachments without file parts");
            }

            std::unordered_set<std::string> seen;
            for (const auto &att : attachments)
            {
                if (!att.isObject())
                {
                    throw std::runtime_error("Invalid payload: attachment item must be object");
                }
                if (!att.isMember("id") || !att["id"].isString())
                {
                    throw std::runtime_error("Invalid payload: attachment.id is required");
                }
                if (!att.isMember("dbName") || !att["dbName"].isString())
                {
                    throw std::runtime_error("Invalid payload: attachment.dbName is required");
                }
                if (!att.isMember("role") || !att["role"].isString())
                {
                    throw std::runtime_error("Invalid payload: attachment.role is required");
                }

                const std::string id = att["id"].asString();
                auto fileIt = filesMap.find(id);
                if (fileIt == filesMap.end())
                {
                    throw std::runtime_error("Missing file part for attachment id: " + id);
                }

                AttachmentInput input;
                input.id = id;
                input.dbName = att["dbName"].asString();
                input.role = att["role"].asString();
                if (att.isMember("filename") && att["filename"].isString())
                {
                    input.filename = att["filename"].asString();
                }
                if (input.filename.empty())
                {
                    input.filename = fileIt->second.getFileName();
                }
                if (att.isMember("mimeType") && att["mimeType"].isString())
                {
                    input.mimeType = att["mimeType"].asString();
                }

                const auto content = fileIt->second.fileContent();
                input.data.assign(content.begin(), content.end());
                result.attachments.push_back(std::move(input));
                seen.insert(id);
            }

            for (const auto &kv : filesMap)
            {
                if (seen.find(kv.first) == seen.end())
                {
                    throw std::runtime_error("Unexpected file part without payload attachment: " + kv.first);
                }
            }
        }
        return result;
    }

    const std::string body(req->body());
    if (body.empty())
    {
        throw std::runtime_error("Empty request body");
    }
    Json::Reader reader;
    if (!reader.parse(body, result.payload))
    {
        throw std::runtime_error("Invalid JSON in request body");
    }
    if (result.payload.isObject() && result.payload.isMember("attachments"))
    {
        throw std::runtime_error("Invalid payload: attachments require file parts");
    }

    return result;
}

drogon::HttpResponsePtr CellUpdateController::makeSuccessResponse(int64_t rowId,
                                                                  const std::string &dbName,
                                                                  const Json::Value &dataExtra)
{
    Json::Value root;
    root["ok"] = true;
    root["data"]["rowId"] = static_cast<Json::Int64>(rowId);
    if (!dbName.empty())
    {
        root["data"]["dbName"] = dbName;
    }
    if (!dataExtra.isNull() && dataExtra.isObject())
    {
        for (const auto &name : dataExtra.getMemberNames())
        {
            root["data"][name] = dataExtra[name];
        }
    }
    return makeJsonResponse(root, drogon::k200OK);
}

drogon::HttpResponsePtr CellUpdateController::makeErrorResponse(const std::string &code,
                                                                const std::string &message,
                                                                drogon::HttpStatusCode status)
{
    return makeJsonResponse(makeErrorObj(code, message), status);
}
