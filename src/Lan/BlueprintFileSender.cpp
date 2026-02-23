#include "Lan/BlueprintFileSender.h"
#include "Lan/BlueprintSelector.h"

#include <drogon/drogon.h>
#include <drogon/orm/DbClient.h>
#include <drogon/orm/Exception.h>
#include <json/reader.h>
#include <json/writer.h>

#include "Storage/MinioPlugin.h"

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
#include <cctype>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace
{
Json::Value makeErrorMessage(const std::string &message)
{
    Json::Value root;
    root["ok"] = false;
    root["error"]["message"] = message;
    return root;
}

drogon::HttpResponsePtr makeJsonResponse(const Json::Value &body, drogon::HttpStatusCode status)
{
    auto resp = drogon::HttpResponse::newHttpJsonResponse(body);
    resp->setStatusCode(status);
    return resp;
}

std::optional<int64_t> parsePositiveInt64(const Json::Value &v)
{
    if (v.isInt64())
    {
        const auto n = v.asInt64();
        if (n > 0)
        {
            return n;
        }
        return std::nullopt;
    }
    if (v.isUInt64())
    {
        const auto n = v.asUInt64();
        if (n > 0 && n <= static_cast<uint64_t>(std::numeric_limits<int64_t>::max()))
        {
            return static_cast<int64_t>(n);
        }
        return std::nullopt;
    }
    if (v.isInt())
    {
        const auto n = v.asInt();
        if (n > 0)
        {
            return static_cast<int64_t>(n);
        }
        return std::nullopt;
    }
    if (v.isUInt())
    {
        const auto n = v.asUInt();
        if (n > 0)
        {
            return static_cast<int64_t>(n);
        }
        return std::nullopt;
    }
    if (v.isString())
    {
        const std::string s = v.asString();
        if (s.empty())
        {
            return std::nullopt;
        }
        for (const unsigned char c : s)
        {
            if (c < '0' || c > '9')
            {
                return std::nullopt;
            }
        }
        try
        {
            const long long n = std::stoll(s);
            if (n > 0)
            {
                return static_cast<int64_t>(n);
            }
        }
        catch (const std::exception &)
        {
            return std::nullopt;
        }
    }
    return std::nullopt;
}

std::string sanitizeHeaderValue(std::string value)
{
    value.erase(std::remove(value.begin(), value.end(), '\r'), value.end());
    value.erase(std::remove(value.begin(), value.end(), '\n'), value.end());
    for (auto &ch : value)
    {
        if (ch == '"')
        {
            ch = '_';
        }
    }
    return value;
}

std::string basenameFromKey(const std::string &objectKey)
{
    const auto pos = objectKey.find_last_of('/');
    std::string name = (pos == std::string::npos) ? objectKey : objectKey.substr(pos + 1);
    name = sanitizeHeaderValue(name);
    if (name.empty())
    {
        name = "blueprint.bin";
    }
    return name;
}

std::string extensionFromFilename(const std::string &filename)
{
    const auto pos = filename.find_last_of('.');
    if (pos == std::string::npos || pos + 1 >= filename.size())
    {
        return std::string();
    }
    return filename.substr(pos + 1);
}

std::string normalizeMime(const std::string &dbMime, const std::string &storageMime)
{
    if (!dbMime.empty())
    {
        return dbMime;
    }
    if (!storageMime.empty())
    {
        return storageMime;
    }
    return "application/octet-stream";
}
} // namespace

drogon::Task<drogon::HttpResponsePtr> BlueprintFileSender::getBlueprintFile(drogon::HttpRequestPtr req)
{
    using namespace drogon;
    using namespace drogon::orm;

    const std::string peerIp = req ? req->getPeerAddr().toIp() : std::string();

    const std::string token = req->getHeader("token");
    TokenValidator validator;
    const auto status = co_await validator.check(token, req->getPeerAddr().toIp());
    if (status != TokenValidator::Status::Ok)
    {
        const auto httpCode = TokenValidator::toHttpCode(status);
        const std::string msg = TokenValidator::toError(status);
        const std::string code = (httpCode == k401Unauthorized) ? "unauthorized" : "internal";
        LOG_ERROR(std::string("BlueprintFileSender: auth failed from ") + peerIp + " code=" + code + " message=" + msg);
        co_return makeJsonResponse(makeErrorMessage(msg), httpCode);
    }

    Json::Value rootReq;
    {
        const std::string body(req->body());
        if (body.empty())
        {
            LOG_ERROR(std::string("BlueprintFileSender: empty body from ") + peerIp);
            co_return makeJsonResponse(makeErrorMessage("Empty request body"), k400BadRequest);
        }
        Json::Reader reader;
        if (!reader.parse(body, rootReq) || !rootReq.isObject())
        {
            LOG_ERROR(std::string("BlueprintFileSender: invalid JSON body from ") + peerIp);
            co_return makeJsonResponse(makeErrorMessage("Invalid JSON body"), k400BadRequest);
        }
    }

    if (rootReq.isMember("is_specific_drawing") && !rootReq["is_specific_drawing"].isBool())
    {
        LOG_ERROR(std::string("BlueprintFileSender: invalid is_specific_drawing from ") + peerIp);
        co_return makeJsonResponse(makeErrorMessage("Invalid is_specific_drawing"), k400BadRequest);
    }
    const bool isSpecificDrawing =
        rootReq.isMember("is_specific_drawing") && rootReq["is_specific_drawing"].isBool() &&
        rootReq["is_specific_drawing"].asBool();
    const bool isCopy = rootReq.isMember("copy") && rootReq["copy"].isBool() && rootReq["copy"].asBool();

    std::optional<int64_t> globalIdOpt;
    if (rootReq.isMember("global_id"))
    {
        globalIdOpt = parsePositiveInt64(rootReq["global_id"]);
        if (!globalIdOpt.has_value())
        {
            LOG_ERROR(std::string("BlueprintFileSender: invalid global_id from ") + peerIp);
            co_return makeJsonResponse(makeErrorMessage("Invalid global_id"), k400BadRequest);
        }
    }

    std::optional<int64_t> specificBlueprintGlobalIdOpt;
    if (isSpecificDrawing)
    {
        if (!rootReq.isMember("blueprint_global_id"))
        {
            LOG_ERROR(std::string("BlueprintFileSender: missing blueprint_global_id from ") + peerIp);
            co_return makeJsonResponse(makeErrorMessage("Missing blueprint_global_id"), k400BadRequest);
        }
        specificBlueprintGlobalIdOpt = parsePositiveInt64(rootReq["blueprint_global_id"]);
        if (!specificBlueprintGlobalIdOpt.has_value())
        {
            LOG_ERROR(std::string("BlueprintFileSender: invalid blueprint_global_id from ") + peerIp);
            co_return makeJsonResponse(makeErrorMessage("Invalid blueprint_global_id"), k400BadRequest);
        }
    }
    else
    {
        if (!globalIdOpt.has_value())
        {
            LOG_ERROR(std::string("BlueprintFileSender: missing global_id from ") + peerIp);
            co_return makeJsonResponse(makeErrorMessage("Missing global_id"), k400BadRequest);
        }
        if (!rootReq.isMember("detail") || !rootReq["detail"].isBool())
        {
            LOG_ERROR(std::string("BlueprintFileSender: missing/invalid detail flag from ") + peerIp);
            co_return makeJsonResponse(makeErrorMessage("Missing or invalid detail flag"), k400BadRequest);
        }
    }
    const int64_t globalId = globalIdOpt.value_or(0);
    const bool detail = !isSpecificDrawing && rootReq["detail"].asBool();

    std::optional<BlueprintFileMeta> chosenMeta;
    try
    {
        auto dbClient = app().getDbClient("default");
        if (isSpecificDrawing)
        {
            chosenMeta = co_await selectBlueprintByGlobalIdIncludingSoftDeleted(dbClient, *specificBlueprintGlobalIdOpt);
            if (!chosenMeta.has_value())
            {
                LOG_ERROR(std::string("BlueprintFileSender: blueprint not found by blueprint_global_id=") +
                          std::to_string(*specificBlueprintGlobalIdOpt));
                co_return makeJsonResponse(makeErrorMessage("Blueprint file not found"), k404NotFound);
            }

            if (globalIdOpt.has_value())
            {
                int64_t detailId = 0;
                auto binder = (*dbClient << "SELECT id FROM public.details_catalog WHERE global_id = $1 AND is_deleted = false");
                binder << *globalIdOpt;
                const auto detailResult = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
                if (detailResult.empty())
                {
                    LOG_ERROR(std::string("BlueprintFileSender: detail not found by global_id=") + std::to_string(*globalIdOpt));
                    co_return makeJsonResponse(makeErrorMessage("Detail not found"), k404NotFound);
                }
                detailId = detailResult[0]["id"].as<int64_t>();
                if (chosenMeta->detailId != detailId)
                {
                    LOG_ERROR(std::string("BlueprintFileSender: detail mismatch global_id=") + std::to_string(*globalIdOpt) +
                              " blueprint_global_id=" + std::to_string(*specificBlueprintGlobalIdOpt));
                    co_return makeJsonResponse(makeErrorMessage("Blueprint file not found"), k404NotFound);
                }
            }
        }
        else if (detail)
        {
            int64_t detailId = 0;
            {
                auto binder = (*dbClient << "SELECT id FROM public.details_catalog WHERE global_id = $1 AND is_deleted = false");
                binder << globalId;
                const auto detailResult = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
                if (detailResult.empty())
                {
                    LOG_ERROR(std::string("BlueprintFileSender: detail not found by global_id=") + std::to_string(globalId));
                    co_return makeJsonResponse(makeErrorMessage("Detail not found"), k404NotFound);
                }
                detailId = detailResult[0]["id"].as<int64_t>();
            }

            chosenMeta = co_await selectMainBlueprintByDetailId(dbClient, detailId);
            if (!chosenMeta.has_value())
            {
                LOG_ERROR(std::string("BlueprintFileSender: blueprint not found for detail global_id=") + std::to_string(globalId));
                co_return makeJsonResponse(makeErrorMessage("Blueprint file not found"), k404NotFound);
            }
        }
        else
        {
            chosenMeta = co_await selectBlueprintByGlobalId(dbClient, globalId);
            if (!chosenMeta.has_value())
            {
                LOG_ERROR(std::string("BlueprintFileSender: blueprint not found by global_id=") + std::to_string(globalId));
                co_return makeJsonResponse(makeErrorMessage("Blueprint file not found"), k404NotFound);
            }
        }
    }
    catch (const DrogonDbException &)
    {
        LOG_ERROR(std::string("BlueprintFileSender: db error global_id=") + std::to_string(globalId) +
                  " blueprint_global_id=" + std::to_string(specificBlueprintGlobalIdOpt.value_or(0)));
        co_return makeJsonResponse(makeErrorMessage("db error"), k500InternalServerError);
    }

    if (!chosenMeta.has_value())
    {
        LOG_ERROR(std::string("BlueprintFileSender: internal selection failed global_id=") + std::to_string(globalId));
        co_return makeJsonResponse(makeErrorMessage("Blueprint file not found"), k404NotFound);
    }

    auto minioPlugin = app().getPlugin<MinioPlugin>();
    if (!minioPlugin)
    {
        LOG_ERROR("BlueprintFileSender: MinioPlugin is not initialized");
        co_return makeJsonResponse(makeErrorMessage("MinioPlugin is not initialized"), k500InternalServerError);
    }

    MinioClient &minio = minioPlugin->client();
    std::string bucket = chosenMeta->bucket;
    if (bucket.empty())
    {
        bucket = minioPlugin->minioConfig().bucket;
    }

    std::vector<uint8_t> bytes;
    std::string mimeFromMinio;
    const bool ok = minio.getObject(bucket, chosenMeta->objectKey, bytes, &mimeFromMinio);
    if (!ok)
    {
        LOG_ERROR(std::string("BlueprintFileSender: MinIO getObject failed bucket=") + bucket +
                  " key=" + chosenMeta->objectKey + " err=" + minio.lastError());
        co_return makeJsonResponse(makeErrorMessage("Blueprint file not found"), k404NotFound);
    }

    const std::string mime = normalizeMime(chosenMeta->mimeType, mimeFromMinio);
    std::string filename = chosenMeta->filenameOriginal;
    if (filename.empty())
    {
        filename = basenameFromKey(chosenMeta->objectKey);
    }
    filename = sanitizeHeaderValue(filename);
    if (filename.empty())
    {
        filename = "blueprint.bin";
    }

    auto resp = HttpResponse::newHttpResponse();
    resp->setStatusCode(k200OK);
    resp->setContentTypeString(mime);
    resp->addHeader("Content-Disposition", "attachment; filename=\"" + filename + "\"");
    resp->addHeader("Global-Id-For-Blueprint", std::to_string(chosenMeta->globalId));
    const std::string ext = extensionFromFilename(filename);
    if (!ext.empty())
    {
        resp->addHeader("X-File-Extension", ext);
    }
    if (isCopy)
    {
        resp->addHeader("X-Blueprint-Copy", "true");
    }
    if (!bytes.empty())
    {
        resp->setBody(std::string(reinterpret_cast<const char *>(bytes.data()), bytes.size()));
    }
    else
    {
        resp->setBody(std::string());
    }
    co_return resp;
}
