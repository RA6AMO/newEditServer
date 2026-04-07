#pragma once

#include "Lan/AuthController.h"

#include <drogon/HttpController.h>
#include <drogon/drogon.h>

#include <string>

class InterfaceCatalogLookupController : public drogon::HttpController<InterfaceCatalogLookupController>
{
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(InterfaceCatalogLookupController::lookup, "/interfaceCatalog/lookup", drogon::Get);
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> lookup(drogon::HttpRequestPtr req);

private:
    static drogon::HttpResponsePtr makeSuccessResponse(const Json::Value &items,
                                                       int64_t total,
                                                       int offset,
                                                       int limit);
    static drogon::HttpResponsePtr makeErrorResponse(const std::string &code,
                                                     const std::string &message,
                                                     drogon::HttpStatusCode status,
                                                     const Json::Value &details = Json::nullValue);
};
