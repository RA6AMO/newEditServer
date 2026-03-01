#pragma once

#include "AuthController.h"

#include <drogon/HttpController.h>
#include <drogon/drogon.h>

class ApplyDeltaTechProcessFilesController
    : public drogon::HttpController<ApplyDeltaTechProcessFilesController>
{
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(ApplyDeltaTechProcessFilesController::applyDelta,
                  "/tech_process_files/change_version/apply_delta",
                  drogon::Post);
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> applyDelta(drogon::HttpRequestPtr req);
};
