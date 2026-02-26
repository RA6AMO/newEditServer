#pragma once

#include "AuthController.h"

#include <drogon/HttpController.h>
#include <drogon/drogon.h>

class TechProcessFilesUploadController : public drogon::HttpController<TechProcessFilesUploadController>
{
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(TechProcessFilesUploadController::uploadBatch, "/tech_process_files/upload_batch", drogon::Post);
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> uploadBatch(drogon::HttpRequestPtr req);
};
