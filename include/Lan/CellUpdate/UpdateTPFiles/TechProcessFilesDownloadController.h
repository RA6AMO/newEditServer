#pragma once

#include "AuthController.h"

#include <drogon/HttpController.h>
#include <drogon/drogon.h>

class TechProcessFilesDownloadController
    : public drogon::HttpController<TechProcessFilesDownloadController>
{
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(TechProcessFilesDownloadController::download,
                  "/tech_process_files/download",
                  drogon::Post);
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> download(drogon::HttpRequestPtr req);
};
