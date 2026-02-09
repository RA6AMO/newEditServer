#pragma once

#include "AuthController.h"

#include <drogon/HttpController.h>
#include <drogon/drogon.h>
#include <json/json.h>

#include <cstdint>
#include <string>

/// Контроллер для поиска объекта по глобальному id.
/// Маршрут: GET /row/findById?id=...
class RowFindByIdController : public drogon::HttpController<RowFindByIdController>
{
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(RowFindByIdController::findById, "/row/findById", drogon::Get);
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> findById(drogon::HttpRequestPtr req);

private:
    static drogon::HttpResponsePtr makeSuccessResponse(int64_t globalId,
                                                       bool exists,
                                                       const std::string &tableName);
    static drogon::HttpResponsePtr makeErrorResponse(const std::string &code,
                                                     const std::string &message,
                                                     drogon::HttpStatusCode status);
};
