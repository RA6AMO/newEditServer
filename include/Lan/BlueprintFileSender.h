#pragma once

#include "AuthController.h"

#include <drogon/HttpController.h>
#include <drogon/drogon.h>
#include <drogon/utils/coroutine.h>

/// Выдача одного чертежа (файла) по global_id.
/// POST /blueprint/get
/// Headers: token
/// Body: { "global_id": <int64>, "detail": <bool> }
///
/// detail=true  -> global_id детали, выбрать главный чертеж по приоритету статусов
/// detail=false -> global_id чертежа, вернуть указанный чертеж
/// copy=true -> в ответе заголовок X-Blueprint-Copy: true
class BlueprintFileSender : public drogon::HttpController<BlueprintFileSender>
{
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(BlueprintFileSender::getBlueprintFile, "/blueprint/get", drogon::Post);
    ADD_METHOD_TO(BlueprintFileSender::getBlueprintFile, "/blueprint/file", drogon::Post);
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> getBlueprintFile(drogon::HttpRequestPtr req);
};
