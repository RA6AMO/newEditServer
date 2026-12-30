#include "Lan/AuthController.h"
#include <drogon/drogon.h>
#include <memory>
#include <sstream>

using namespace drogon;

class StockController final : public HttpController<StockController> {
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(StockController::handle, "/stock", Post);
    METHOD_LIST_END

    Task<HttpResponsePtr> handle(HttpRequestPtr req) {
        auto error = [](HttpStatusCode status, const std::string &message) {
            Json::Value body;
            body["error"] = message;
            auto resp = HttpResponse::newHttpJsonResponse(body);
            resp->addHeader("Cache-Control","no-store");
            resp->setStatusCode(status);
            return resp;
        };
        try {
            const auto token = req->getHeader("token");
            if (token.empty()) co_return error(k401Unauthorized,"Войдите в систему");
            TokenValidator validator;
            const auto ip = req->getPeerAddr().toIp();
            const auto status = co_await validator.check(token,ip);
            if (status != TokenValidator::Status::Ok)
                co_return error(TokenValidator::toHttpCode(status),"Проверьте авторизацию");
            if (req->body().size() > 1024*1024)
                co_return error(k400BadRequest,"Слишком большой запрос");
            auto body = req->getJsonObject();
            if (!body || !body->isObject())
                co_return error(k400BadRequest,"Неверный запрос");
            if ((*body)["action"].isString() && (*body)["action"].asString() == "relations") {
                auto db = app().getDbClient("default");
                auto result = co_await db->execSqlCoro("SELECT public.relation_catalog()::text");
                auto response = HttpResponse::newHttpResponse();
                response->setContentTypeCode(CT_APPLICATION_JSON);
                response->addHeader("Cache-Control","no-store");
                response->setBody(result[0][0].as<std::string>());
                co_return response;
            }
            const auto json = Json::writeString(Json::StreamWriterBuilder(),*body);
            auto db = app().getDbClient("default");
            auto result = co_await db->execSqlCoro("SELECT v::text, v->>'error' FROM public.workshop_stock($1::jsonb) AS t(v)",json);
            if (!result[0][1].isNull())
                co_return error(k400BadRequest,result[0][1].as<std::string>());
            auto response = HttpResponse::newHttpResponse();
            response->setContentTypeCode(CT_APPLICATION_JSON);
            response->addHeader("Cache-Control","no-store");
            response->setBody(result[0][0].as<std::string>());
            co_return response;
        } catch (const std::exception &) {
            co_return error(k500InternalServerError,"Не удалось обработать запрос склада. Обновите данные.");
        }
    }
};
