#include "Lan/RowDelete/HardDeleteService.h"

#include <drogon/drogon.h>

#include "Loger/Logger.h"

HardDeleteService::HardDeleteService()
    : registry_(createDefaultHardDeletePlannerRegistry())
{
}

drogon::Task<HardDeleteResult> HardDeleteService::execute(const HardDeleteRequest &request)
{
    if (request.table.empty())
    {
        Logger::instance().error("HardDeleteService: missing table");
        throw HardDeleteError("bad_request", "Invalid request: missing table", drogon::k400BadRequest);
    }
    if (request.rowId <= 0)
    {
        Logger::instance().error("HardDeleteService: invalid rowId");
        throw HardDeleteError("bad_request", "Invalid request: rowId must be positive", drogon::k400BadRequest);
    }

    // TODO: реализовать hard delete через planner —
    // получить plan из registry_, выполнить DB-операции в транзакции,
    // удалить объекты из MinIO.

    HardDeleteResult result;
    result.rowId = request.rowId;
    co_return result;
}
