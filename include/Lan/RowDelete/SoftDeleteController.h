#pragma once

#include "AuthController.h"

#include <drogon/HttpController.h>
#include <drogon/drogon.h>
#include <json/json.h>

#include <cstdint>
#include <string>

/// Контроллер soft delete / restore.
/// Маршруты: POST /row/delete, POST /row/restore
/// Ожидает JSON: { "table": "...", "rowId": 123 }
class SoftDeleteController : public drogon::HttpController<SoftDeleteController>
{
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(SoftDeleteController::softDelete, "/row/delete", drogon::Post);
    ADD_METHOD_TO(SoftDeleteController::restore, "/row/restore", drogon::Post);
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> softDelete(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> restore(drogon::HttpRequestPtr req);

private:
    struct ParsedRequest
    {
        std::string table;
        int64_t rowId = 0;
    };

    static drogon::HttpResponsePtr makeSuccessResponse(int64_t rowId);
    static drogon::HttpResponsePtr makeErrorResponse(const std::string &code,
                                                     const std::string &message,
                                                     drogon::HttpStatusCode status);
    static ParsedRequest parseJsonRequest(drogon::HttpRequestPtr req);
};
