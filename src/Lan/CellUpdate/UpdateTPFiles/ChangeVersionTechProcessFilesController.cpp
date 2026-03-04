#include "Lan/CellUpdate/UpdateTPFiles/ChangeVersionTechProcessFilesController.h"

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

#include <drogon/drogon.h>
#include <drogon/orm/Exception.h>
#include <json/reader.h>

#include <cmath>
#include <optional>
#include <string>

namespace
{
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

drogon::Task<drogon::HttpResponsePtr>
ChangeVersionTechProcessFilesController::changeVersion(drogon::HttpRequestPtr req)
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
            Logger::instance().error("ChangeVersionTechProcessFilesController: token validation failed: " + msg);
            co_return makeJsonResponse(makeErrorObj(code, msg), httpCode);
        }

        const std::string body(req->body());
        if (body.empty())
        {
            Logger::instance().error("ChangeVersionTechProcessFilesController: empty request body");
            co_return makeJsonResponse(makeErrorObj("bad_request", "Empty request body"), k400BadRequest);
        }

        Json::Value payload;
        Json::Reader reader;
        if (!reader.parse(body, payload) || !payload.isObject())
        {
            Logger::instance().error("ChangeVersionTechProcessFilesController: invalid JSON payload");
            co_return makeJsonResponse(makeErrorObj("bad_request", "Invalid JSON payload"), k400BadRequest);
        }

        const auto versionIdOpt = payload.isMember("id") ? parseInt64Loose(payload["id"]) : std::nullopt;
        if (!versionIdOpt || *versionIdOpt <= 0)
        {
            Logger::instance().error("ChangeVersionTechProcessFilesController: invalid id in payload");
            co_return makeJsonResponse(makeErrorObj("bad_request", "Invalid payload: id is required"), k400BadRequest);
        }
        const int64_t versionId = *versionIdOpt;

        std::string intent = "edit";
        if (payload.isMember("intent") && payload["intent"].isString())
        {
            const std::string raw = payload["intent"].asString();
            if (raw == "download")
                intent = "download";
            else if (raw == "edit" || raw.empty())
                intent = "edit";
            else
            {
                Logger::instance().error("ChangeVersionTechProcessFilesController: invalid intent: " + raw);
                co_return makeJsonResponse(makeErrorObj("bad_request", "Invalid intent: must be 'edit' or 'download'"),
                                           k400BadRequest);
            }
        }

        auto dbClient = drogon::app().getDbClient("default");
        {
            auto binder = (*dbClient << "SELECT id FROM public.tech_process_versions WHERE id = $1");
            binder << versionId;
            const auto rows = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
            if (rows.empty())
            {
                Logger::instance().warning("ChangeVersionTechProcessFilesController: version not found id=" +
                                           std::to_string(versionId));
                co_return makeJsonResponse(makeErrorObj("not_found", "Version not found"), k404NotFound);
            }
        }

        auto filesBinder = (*dbClient << "SELECT id, relative_path, filename_original, size_bytes "
                                         "FROM public.tech_process_files "
                                         "WHERE version_id = $1 "
                                         "ORDER BY id ASC");
        filesBinder << versionId;
        const auto fileRows = co_await drogon::orm::internal::SqlAwaiter(std::move(filesBinder));

        Json::Value root(Json::objectValue);
        root["ok"] = true;
        root["data"]["id"] = static_cast<Json::Int64>(versionId);
        Json::Value files(Json::arrayValue);

        for (const auto &row : fileRows)
        {
            Json::Value item(Json::objectValue);
            item["fileId"] = static_cast<Json::Int64>(row["id"].as<int64_t>());
            item["relativePath"] = row["relative_path"].as<std::string>();

            if (row["filename_original"].isNull())
            {
                item["filenameOriginal"] = Json::Value(Json::nullValue);
            }
            else
            {
                item["filenameOriginal"] = row["filename_original"].as<std::string>();
            }

            if (row["size_bytes"].isNull())
            {
                item["size"] = Json::Value(Json::nullValue);
            }
            else
            {
                item["size"] = static_cast<Json::Int64>(row["size_bytes"].as<int64_t>());
            }

            files.append(std::move(item));
        }

        root["data"]["files"] = std::move(files);
        root["data"]["intent"] = intent;
        Logger::instance().info("ChangeVersionTechProcessFilesController: loaded files for version id=" +
                                std::to_string(versionId) + ", count=" + std::to_string(fileRows.size()));
        co_return makeJsonResponse(root, k200OK);
    }
    catch (const drogon::orm::DrogonDbException &e)
    {
        Logger::instance().error(std::string("ChangeVersionTechProcessFilesController db error: ") + e.base().what());
        co_return makeJsonResponse(makeErrorObj("internal", "Database error"), drogon::k500InternalServerError);
    }
    catch (const std::exception &e)
    {
        Logger::instance().error(std::string("ChangeVersionTechProcessFilesController fatal error: ") + e.what());
        co_return makeJsonResponse(makeErrorObj("internal", "Internal error"), drogon::k500InternalServerError);
    }
}
