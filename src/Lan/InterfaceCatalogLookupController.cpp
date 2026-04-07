#include "Lan/InterfaceCatalogLookupController.h"

#include "Helpers/RequestJsonLogger.h"
#include "Lan/InterfaceCatalogLookupService.h"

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

#include <limits>
#include <stdexcept>

namespace
{
// Быстрое отключение request-логирования для lookup:
// достаточно поменять на false или закомментировать вызов logLookupRequestBestEffort(req).
constexpr bool kEnableLookupRequestLogging = false;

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

bool parseIntStrict(const std::string &value, int &out)
{
    try
    {
        size_t pos = 0;
        const long long parsed = std::stoll(value, &pos, 10);
        if (pos != value.size())
        {
            return false;
        }
        if (parsed < static_cast<long long>(std::numeric_limits<int>::min()) ||
            parsed > static_cast<long long>(std::numeric_limits<int>::max()))
        {
            return false;
        }
        out = static_cast<int>(parsed);
        return true;
    }
    catch (...)
    {
        return false;
    }
}

void logLookupRequestBestEffort(const drogon::HttpRequestPtr &req)
{
    if (!kEnableLookupRequestLogging)
    {
        return;
    }

    RequestJsonLogger::Options opt;
    opt.baseDir = "./logs/requests/interface_lookup";
    opt.writeHeaders = false; // Не логируем token header.
    opt.writeQuery = true;
    opt.writeBody = false; // Для GET lookup body не нужен.

    RequestJsonLogger requestLogger(opt);
    if (!requestLogger.log(req))
    {
        Logger::instance().warning(
            "InterfaceCatalogLookupController: request logging skipped/failed");
    }
}
} // namespace

drogon::Task<drogon::HttpResponsePtr> InterfaceCatalogLookupController::lookup(drogon::HttpRequestPtr req)
{
    using namespace drogon;

    try
    {
        logLookupRequestBestEffort(req);

        const std::string token = req->getHeader("token");
        if (token.empty())
        {
            Logger::instance().warning("InterfaceCatalogLookupController: missing token header");
            co_return makeErrorResponse("unauthorized", "missing token header", k401Unauthorized);
        }

        TokenValidator validator;
        const auto tokenStatus = co_await validator.check(token, req->getPeerAddr().toIp());
        if (tokenStatus != TokenValidator::Status::Ok)
        {
            const auto httpCode = TokenValidator::toHttpCode(tokenStatus);
            const std::string message = TokenValidator::toError(tokenStatus);
            const std::string code = (httpCode == k401Unauthorized) ? "unauthorized" : "internal";
            Logger::instance().warning("InterfaceCatalogLookupController: token validation failed: " + message);
            co_return makeErrorResponse(code, message, httpCode);
        }

        int offset = 0;
        const std::string offsetStr = req->getParameter("offset");
        if (!offsetStr.empty() && !parseIntStrict(offsetStr, offset))
        {
            Logger::instance().error("InterfaceCatalogLookupController: invalid offset query parameter: " + offsetStr);
            co_return makeErrorResponse("bad_request",
                                        "invalid offset query parameter",
                                        k400BadRequest);
        }

        int limit = 0;
        const std::string limitStr = req->getParameter("limit");
        if (!limitStr.empty() && !parseIntStrict(limitStr, limit))
        {
            Logger::instance().error("InterfaceCatalogLookupController: invalid limit query parameter: " + limitStr);
            co_return makeErrorResponse("bad_request",
                                        "invalid limit query parameter",
                                        k400BadRequest);
        }

        InterfaceCatalogLookupService service;
        const auto page = co_await service.lookup(req->getParameter("query"), offset, limit);

        Json::Value items(Json::arrayValue);
        for (const auto &item : page.items)
        {
            Json::Value entry(Json::objectValue);
            entry["id"] = static_cast<Json::Int64>(item.id);
            entry["name"] = item.name;
            entry["description"] = item.description.has_value()
                ? Json::Value(*item.description)
                : Json::Value(Json::nullValue);
            items.append(std::move(entry));
        }

        co_return makeSuccessResponse(items, page.total, page.offset, page.limit);
    }
    catch (const std::exception &e)
    {
        Logger::instance().error(
            "InterfaceCatalogLookupController: fatal error: " + std::string(e.what()));
        co_return makeErrorResponse("internal",
                                    "Failed to lookup interface catalog",
                                    drogon::k500InternalServerError);
    }
}

drogon::HttpResponsePtr InterfaceCatalogLookupController::makeSuccessResponse(const Json::Value &items,
                                                                              const int64_t total,
                                                                              const int offset,
                                                                              const int limit)
{
    Json::Value root;
    root["ok"] = true;
    root["data"]["items"] = items;
    root["data"]["total"] = static_cast<Json::Int64>(total);
    root["data"]["offset"] = offset;
    root["data"]["limit"] = limit;
    return makeJsonResponse(root, drogon::k200OK);
}

drogon::HttpResponsePtr InterfaceCatalogLookupController::makeErrorResponse(const std::string &code,
                                                                            const std::string &message,
                                                                            const drogon::HttpStatusCode status,
                                                                            const Json::Value &details)
{
    return makeJsonResponse(makeErrorObj(code, message, details), status);
}
