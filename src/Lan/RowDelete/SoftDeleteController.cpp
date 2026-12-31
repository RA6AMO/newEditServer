#include "Lan/RowDelete/SoftDeleteController.h"
#include "Lan/ObjectInterfaceBindingSupport.h"
#include "Lan/ToolInsertCompatibilitySupport.h"
#include "Lan/allTableList.h"
#include "Loger/Logger.h"

#include <drogon/drogon.h>
#include <drogon/orm/Exception.h>
#include <json/reader.h>

#include <cctype>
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

bool parseRowId(const Json::Value &value, int64_t &out)
{
    if (value.isInt64())
    {
        out = value.asInt64();
        return true;
    }
    if (value.isUInt64())
    {
        const auto v = value.asUInt64();
        if (v > static_cast<uint64_t>(std::numeric_limits<int64_t>::max()))
        {
            return false;
        }
        out = static_cast<int64_t>(v);
        return true;
    }
    if (value.isInt())
    {
        out = value.asInt();
        return true;
    }
    if (value.isUInt())
    {
        out = static_cast<int64_t>(value.asUInt());
        return true;
    }
    if (value.isString())
    {
        try
        {
            size_t idx = 0;
            const std::string s = value.asString();
            const long long parsed = std::stoll(s, &idx, 10);
            if (idx != s.size())
            {
                return false;
            }
            out = static_cast<int64_t>(parsed);
            return true;
        }
        catch (const std::exception &)
        {
            return false;
        }
    }
    return false;
}
} // namespace

drogon::Task<drogon::HttpResponsePtr> SoftDeleteController::softDelete(drogon::HttpRequestPtr req)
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

        ParsedRequest parsed;
        try
        {
            parsed = parseJsonRequest(req);
        }
        catch (const std::exception &e)
        {
            co_return makeErrorResponse("bad_request",
                                        "Failed to parse request payload: " + std::string(e.what()),
                                        k400BadRequest);
        }

        const std::string baseTable = resolveBaseTable(parsed.table);
        int tableId = 0;
        if (!tryGetTableIdByName(baseTable, tableId))
        {
            Logger::instance().error("SoftDeleteController: table is not supported: " + parsed.table);
            co_return makeErrorResponse("bad_request", "Table is not supported", k400BadRequest);
        }
        if (kSoftDeleteTables.find(baseTable) == kSoftDeleteTables.end())
        {
            Logger::instance().error("SoftDeleteController: table does not support soft delete: " + baseTable);
            co_return makeErrorResponse("bad_request", "Table does not support soft delete", k400BadRequest);
        }
        if (!isSafeIdentifier(baseTable))
        {
            Logger::instance().error("SoftDeleteController: unsafe table name: " + baseTable);
            co_return makeErrorResponse("bad_request", "Invalid table name", k400BadRequest);
        }
        if (parsed.rowId <= 0)
        {
            co_return makeErrorResponse("bad_request", "Invalid request: rowId must be positive", k400BadRequest);
        }

        auto dbClient = drogon::app().getDbClient("default");
        const std::string sql = "UPDATE public." + quoteIdent(baseTable) +
            " SET is_deleted = true, deleted_at = now() WHERE id = $1";
        auto result = co_await dbClient->execSqlCoro(sql, parsed.rowId);

        if (result.affectedRows() == 0)
        {
            Logger::instance().error("SoftDeleteController: row not found " + baseTable + " id=" + std::to_string(parsed.rowId));
            co_return makeErrorResponse("not_found", "Row not found", k404NotFound);
        }

        Logger::instance().info("SoftDeleteController: soft deleted " + baseTable + " id=" + std::to_string(parsed.rowId));
        co_return makeSuccessResponse(parsed.rowId);
    }
    catch (const std::exception &e)
    {
        const std::string reason = e.what();
        if (reason.find("Сначала спишите остаток") != std::string::npos ||
            reason.find("Сначала верните или спишите") != std::string::npos)
            co_return makeErrorResponse("stock_balance",
                "У позиции есть остаток. Сначала оформите возврат или списание в разделе «Склад и оснастка».",
                k409Conflict);
        LOG_ERROR(std::string("softDelete fatal error: ") + e.what());
        co_return makeErrorResponse("internal", "Internal error: " + std::string(e.what()), k500InternalServerError);
    }
}

drogon::Task<drogon::HttpResponsePtr> SoftDeleteController::restore(drogon::HttpRequestPtr req)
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

        ParsedRequest parsed;
        try
        {
            parsed = parseJsonRequest(req);
        }
        catch (const std::exception &e)
        {
            co_return makeErrorResponse("bad_request",
                                        "Failed to parse request payload: " + std::string(e.what()),
                                        k400BadRequest);
        }

        const std::string baseTable = resolveBaseTable(parsed.table);
        int tableId = 0;
        if (!tryGetTableIdByName(baseTable, tableId))
        {
            Logger::instance().error("SoftDeleteController: table is not supported: " + parsed.table);
            co_return makeErrorResponse("bad_request", "Table is not supported", k400BadRequest);
        }
        if (kSoftDeleteTables.find(baseTable) == kSoftDeleteTables.end())
        {
            Logger::instance().error("SoftDeleteController: table does not support soft delete: " + baseTable);
            co_return makeErrorResponse("bad_request", "Table does not support soft delete", k400BadRequest);
        }
        if (!isSafeIdentifier(baseTable))
        {
            Logger::instance().error("SoftDeleteController: unsafe table name: " + baseTable);
            co_return makeErrorResponse("bad_request", "Invalid table name", k400BadRequest);
        }
        if (parsed.rowId <= 0)
        {
            co_return makeErrorResponse("bad_request", "Invalid request: rowId must be positive", k400BadRequest);
        }

        auto dbClient = drogon::app().getDbClient("default");
        const std::string sql = "UPDATE public." + quoteIdent(baseTable) +
            " SET is_deleted = false, deleted_at = NULL WHERE id = $1";
        try
        {
            auto result = co_await dbClient->execSqlCoro(sql, parsed.rowId);

            if (result.affectedRows() == 0)
            {
                Logger::instance().error("SoftDeleteController: row not found " + baseTable + " id=" + std::to_string(parsed.rowId));
                co_return makeErrorResponse("not_found", "Row not found", k404NotFound);
            }

            Logger::instance().info("SoftDeleteController: restored " + baseTable + " id=" + std::to_string(parsed.rowId));
            co_return makeSuccessResponse(parsed.rowId);
        }
        catch (const drogon::orm::DrogonDbException &e)
        {
            const std::string dbError = e.base().what();
            if (baseTable == objectinterfacebinding::kTableName &&
                objectinterfacebinding::isRestoreBlockedByDeletedParentError(dbError))
            {
                Json::Value details(Json::objectValue);
                details["rowId"] = static_cast<Json::Int64>(parsed.rowId);
                details["table"] = baseTable;
                details["dbError"] = dbError;
                Logger::instance().error(
                    "SoftDeleteController: restore blocked for object_interface_binding id=" +
                    std::to_string(parsed.rowId) + " error=" + dbError);
                co_return makeJsonResponse(
                    makeErrorObj("conflict",
                                 "Cannot restore object interface binding while owner or interface is soft-deleted",
                                 details),
                    k409Conflict);
            }
            if (baseTable == toolinsertcompat::kTableName &&
                toolinsertcompat::isActiveDuplicateConstraintError(dbError))
            {
                Json::Value details(Json::objectValue);
                details["rowId"] = static_cast<Json::Int64>(parsed.rowId);
                details["table"] = baseTable;
                details["dbError"] = dbError;
                Logger::instance().error(
                    "SoftDeleteController: restore conflict for tool_insert_compatibility_catalog id=" +
                    std::to_string(parsed.rowId) + " error=" + dbError);
                co_return makeJsonResponse(makeErrorObj("conflict", "Compatibility already exists", details),
                                           k409Conflict);
            }
            if (baseTable == objectinterfacebinding::kTableName &&
                objectinterfacebinding::isActiveDuplicateConstraintError(dbError))
            {
                Json::Value details(Json::objectValue);
                details["rowId"] = static_cast<Json::Int64>(parsed.rowId);
                details["table"] = baseTable;
                details["dbError"] = dbError;
                Logger::instance().error(
                    "SoftDeleteController: restore conflict for object_interface_binding id=" +
                    std::to_string(parsed.rowId) + " error=" + dbError);
                co_return makeJsonResponse(
                    makeErrorObj("conflict", "Object interface binding already exists", details),
                    k409Conflict);
            }
            throw;
        }
    }
    catch (const std::exception &e)
    {
        LOG_ERROR(std::string("restore fatal error: ") + e.what());
        co_return makeErrorResponse("internal", "Internal error: " + std::string(e.what()), k500InternalServerError);
    }
}

SoftDeleteController::ParsedRequest SoftDeleteController::parseJsonRequest(drogon::HttpRequestPtr req)
{
    const std::string body(req->body());
    if (body.empty())
    {
        throw std::runtime_error("Empty request body");
    }

    Json::Value payload;
    Json::Reader reader;
    if (!reader.parse(body, payload))
    {
        throw std::runtime_error("Invalid JSON in request body");
    }
    if (!payload.isObject())
    {
        throw std::runtime_error("Invalid payload: expected JSON object");
    }

    ParsedRequest result;
    if (!payload.isMember("table") || !payload["table"].isString())
    {
        throw std::runtime_error("Invalid payload: table is required");
    }
    if (!payload.isMember("rowId"))
    {
        throw std::runtime_error("Invalid payload: rowId is required");
    }

    result.table = payload["table"].asString();
    if (!parseRowId(payload["rowId"], result.rowId))
    {
        throw std::runtime_error("Invalid payload: rowId must be integer");
    }

    return result;
}

drogon::HttpResponsePtr SoftDeleteController::makeSuccessResponse(int64_t rowId)
{
    Json::Value root;
    root["ok"] = true;
    root["data"]["id"] = static_cast<Json::Int64>(rowId);
    return makeJsonResponse(root, drogon::k200OK);
}

drogon::HttpResponsePtr SoftDeleteController::makeErrorResponse(const std::string &code,
                                                                const std::string &message,
                                                                drogon::HttpStatusCode status)
{
    return makeJsonResponse(makeErrorObj(code, message), status);
}
