#pragma once

#include "AuthController.h"

#include <drogon/HttpController.h>
#include <drogon/drogon.h>

class ChangeVersionTechProcessFilesController
    : public drogon::HttpController<ChangeVersionTechProcessFilesController>
{
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(ChangeVersionTechProcessFilesController::changeVersion,
                  "/tech_process_files/change_version",
                  drogon::Post);
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> changeVersion(drogon::HttpRequestPtr req);
};
