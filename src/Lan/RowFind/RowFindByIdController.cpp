#include "Lan/RowFind/RowFindByIdController.h"

#include "Lan/GlobalIdService.h"
#include "Lan/allTableList.h"
#include "Loger/Logger.h"

#include <json/reader.h>

#include <limits>
#include <stdexcept>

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

bool parseInt64Strict(const std::string &s, int64_t &out)
{
    try
    {
        size_t pos = 0;
        long long v = std::stoll(s, &pos, 10);
        if (pos != s.size())
            return false;
        out = static_cast<int64_t>(v);
        return true;
    }
    catch (...)
    {
        return false;
    }
}
} // namespace

drogon::Task<drogon::HttpResponsePtr> RowFindByIdController::findById(drogon::HttpRequestPtr req)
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
            co_return makeJsonResponse(makeErrorObj(code, msg), httpCode);
        }

        const std::string idStr = req->getParameter("id");
        if (idStr.empty())
        {
            co_return makeErrorResponse("bad_request", "missing id query parameter", k400BadRequest);
        }

        int64_t globalId = 0;
        if (!parseInt64Strict(idStr, globalId) || globalId <= 0)
        {
            co_return makeErrorResponse("bad_request", "invalid id query parameter", k400BadRequest);
        }

        GlobalIdService service;
        const auto lookup = co_await service.getByGlobalId(globalId);
        if (!lookup.found)
        {
            co_return makeSuccessResponse(globalId, false, 0);
        }

        std::string tableName;
        if (!tryGetTableNameByObjectType(lookup.objectType, tableName))
        {
            Logger::instance().error("RowFindByIdController: unknown object type: " + lookup.objectType);
            co_return makeErrorResponse("internal", "Unknown object type mapping", k500InternalServerError);
        }

        int nodeId = 0;
        if (!tryGetTableIdByName(tableName, nodeId))
        {
            Logger::instance().error("RowFindByIdController: table is not mapped to nodeId: " + tableName);
            co_return makeErrorResponse("internal", "Unknown table to nodeId mapping", k500InternalServerError);
        }

        co_return makeSuccessResponse(globalId, true, nodeId);
    }
    catch (const std::exception &e)
    {
        Logger::instance().error("RowFindByIdController: fatal error: " + std::string(e.what()));
        co_return makeErrorResponse("internal", "Internal error: " + std::string(e.what()), k500InternalServerError);
    }
}

drogon::HttpResponsePtr RowFindByIdController::makeSuccessResponse(int64_t globalId,
                                                                   bool exists,
                                                                   int nodeId)
{
    Json::Value root;
    root["ok"] = true;
    root["data"]["id"] = static_cast<Json::Int64>(globalId);
    root["data"]["exists"] = exists;
    if (exists)
    {
        root["data"]["nodeId"] = nodeId;
    }
    return makeJsonResponse(root, drogon::k200OK);
}

drogon::HttpResponsePtr RowFindByIdController::makeErrorResponse(const std::string &code,
                                                                const std::string &message,
                                                                drogon::HttpStatusCode status)
{
    return makeJsonResponse(makeErrorObj(code, message), status);
}
