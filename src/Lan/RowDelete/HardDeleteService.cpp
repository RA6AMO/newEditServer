#include "Lan/RowDelete/HardDeleteService.h"
#include "Lan/RowDelete/HardDeleteExecutor.h"
#include "Lan/allTableList.h"

#include <drogon/drogon.h>

#include "Loger/Logger.h"

HardDeleteService::HardDeleteService()
    : executorRegistry_(createDefaultHardDeleteExecutorRegistry())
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

    const std::string baseTable = resolveBaseTable(request.table);
    auto executor = executorRegistry_->getExecutor(baseTable);

    if (executor)
    {
        co_return co_await executor->execute(request);
    }

    Logger::instance().error("HardDeleteService: hard delete is not supported for table: " + baseTable);
    throw HardDeleteError("internal",
                          "Hard delete is not supported for table",
                          drogon::k500InternalServerError);
}
