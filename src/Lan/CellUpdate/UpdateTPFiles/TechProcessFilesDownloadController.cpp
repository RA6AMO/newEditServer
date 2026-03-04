#include "Lan/CellUpdate/UpdateTPFiles/TechProcessFilesDownloadController.h"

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
#include "Storage/MinioPlugin.h"

#include <drogon/drogon.h>
#include <drogon/orm/Exception.h>
#include <json/reader.h>

#include <algorithm>
#include <cctype>
#include <limits>
#include <string>
#include <vector>

namespace
{
constexpr int64_t kMaxFileSizeBytes = 1073741824; // 1 GB

Json::Value makeErrorObj(const std::string &code, const std::string &message)
{
    Json::Value root(Json::objectValue);
    root["ok"] = false;
    root["error"]["code"] = code;
    root["error"]["message"] = message;
    return root;
}

drogon::HttpResponsePtr makeJsonResponse(const Json::Value &body, drogon::HttpStatusCode status)
{
    auto resp = drogon::HttpResponse::newHttpJsonResponse(body);
    resp->setStatusCode(status);
    return resp;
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

std::string trimWhitespace(std::string s)
{
    const auto start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos)
    {
        return {};
    }
    const auto end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

std::optional<int64_t> parseFileIdFromString(const std::string &s)
{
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
        if (n > 0 && n <= static_cast<long long>(std::numeric_limits<int64_t>::max()))
        {
            return static_cast<int64_t>(n);
        }
    }
    catch (...)
    {
    }
    return std::nullopt;
}

MinioPlugin *requireMinioPlugin()
{
    auto *plugin = drogon::app().getPlugin<MinioPlugin>();
    if (!plugin)
    {
        return nullptr;
    }
    return plugin;
}
} // namespace

drogon::Task<drogon::HttpResponsePtr>
TechProcessFilesDownloadController::download(drogon::HttpRequestPtr req)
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
            Logger::instance().error("TechProcessFilesDownloadController: token validation failed: " + msg);
            co_return makeJsonResponse(makeErrorObj(code, msg), httpCode);
        }

        const std::string body(req->body());
        if (body.empty())
        {
            Logger::instance().error("TechProcessFilesDownloadController: empty request body");
            co_return makeJsonResponse(makeErrorObj("bad_request", "Empty request body"), k400BadRequest);
        }

        Json::Value payload;
        Json::Reader reader;
        if (!reader.parse(body, payload) || !payload.isObject())
        {
            Logger::instance().error("TechProcessFilesDownloadController: invalid JSON payload");
            co_return makeJsonResponse(makeErrorObj("bad_request", "Invalid JSON payload"), k400BadRequest);
        }

        std::string rawId;
        if (payload.isMember("file_id") && payload["file_id"].isString())
        {
            rawId = payload["file_id"].asString();
        }
        rawId = trimWhitespace(rawId);
        if (rawId.empty())
        {
            Logger::instance().error("TechProcessFilesDownloadController: file_id is empty or missing");
            co_return makeJsonResponse(
                makeErrorObj("bad_request", "Поле file_id обязательно и не должно быть пустым"),
                k400BadRequest);
        }

        const auto fileIdOpt = parseFileIdFromString(rawId);
        if (!fileIdOpt)
        {
            Logger::instance().error("TechProcessFilesDownloadController: invalid file_id: " + rawId);
            co_return makeJsonResponse(
                makeErrorObj("bad_request", "Поле file_id должно быть положительным числом"),
                k400BadRequest);
        }
        const int64_t fileId = *fileIdOpt;

        MinioPlugin *minioPlugin = requireMinioPlugin();
        if (!minioPlugin)
        {
            Logger::instance().error("TechProcessFilesDownloadController: MinioPlugin is not initialized");
            co_return makeJsonResponse(makeErrorObj("internal", "Storage is not available"),
                                      k500InternalServerError);
        }

        auto dbClient = drogon::app().getDbClient("default");
        auto binder = (*dbClient << "SELECT id, object_key, mime_type, size_bytes "
                                   "FROM public.tech_process_files "
                                   "WHERE id = $1");
        binder << fileId;
        const auto rows = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));

        if (rows.empty())
        {
            Logger::instance().error("TechProcessFilesDownloadController: file not found file_id=" +
                                    std::to_string(fileId));
            co_return makeJsonResponse(
                makeErrorObj("not_found", "Файл с указанным file_id не найден"),
                k404NotFound);
        }

        const auto &row = rows.front();
        const std::string objectKey = row["object_key"].as<std::string>();
        std::string mimeType;
        if (!row["mime_type"].isNull())
        {
            mimeType = row["mime_type"].as<std::string>();
        }

        if (!row["size_bytes"].isNull())
        {
            const int64_t sizeBytes = row["size_bytes"].as<int64_t>();
            if (sizeBytes > kMaxFileSizeBytes)
            {
                Logger::instance().error("TechProcessFilesDownloadController: file too large file_id=" +
                                        std::to_string(fileId) + " size=" + std::to_string(sizeBytes));
                co_return makeJsonResponse(
                    makeErrorObj("payload_too_large", "Файл превышает максимальный размер"),
                    static_cast<HttpStatusCode>(413));
            }
        }

        const std::string bucket = minioPlugin->minioConfig().bucket;
        MinioClient &minio = minioPlugin->client();

        std::vector<uint8_t> bytes;
        std::string mimeFromMinio;
        const bool ok = minio.getObject(bucket, objectKey, bytes, &mimeFromMinio);

        if (!ok)
        {
            const std::string minioError = minio.lastError();
            Logger::instance().error(
                "TechProcessFilesDownloadController: file in DB but MinIO getObject failed, possible desync: "
                "file_id=" +
                std::to_string(fileId) + " object_key=" + objectKey + " minioError=" + minioError);
            co_return makeJsonResponse(
                makeErrorObj("not_found", "Файл с указанным file_id не найден"),
                k404NotFound);
        }

        if (static_cast<int64_t>(bytes.size()) > kMaxFileSizeBytes)
        {
            Logger::instance().error("TechProcessFilesDownloadController: actual file size exceeds limit file_id=" +
                                    std::to_string(fileId) + " size=" + std::to_string(bytes.size()));
            co_return makeJsonResponse(
                makeErrorObj("payload_too_large", "Файл превышает максимальный размер"),
                static_cast<HttpStatusCode>(413));
        }

        const std::string mime = normalizeMime(mimeType, mimeFromMinio);

        auto resp = HttpResponse::newHttpResponse();
        resp->setStatusCode(k200OK);
        resp->setContentTypeString(mime);
        resp->setBody(std::string(reinterpret_cast<const char *>(bytes.data()), bytes.size()));
        co_return resp;
    }
    catch (const drogon::orm::DrogonDbException &e)
    {
        Logger::instance().error(std::string("TechProcessFilesDownloadController db error: ") + e.base().what());
        co_return makeJsonResponse(makeErrorObj("internal", "Database error"), k500InternalServerError);
    }
    catch (const std::exception &e)
    {
        Logger::instance().error(std::string("TechProcessFilesDownloadController fatal error: ") + e.what());
        co_return makeJsonResponse(makeErrorObj("internal", "Internal error"), k500InternalServerError);
    }
}
