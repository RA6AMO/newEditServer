#include "Lan/RowDelete/ToolInsertCompatibilityHardDeleteExecutor.h"

#include "Loger/Logger.h"

#include <drogon/drogon.h>

drogon::Task<HardDeleteResult> ToolInsertCompatibilityHardDeleteExecutor::execute(
    const HardDeleteRequest &request)
{
    HardDeleteResult result;
    result.rowId = request.rowId;

    auto dbClient = drogon::app().getDbClient("default");
    const auto rows = co_await dbClient->execSqlCoro(
        "SELECT id FROM public.tool_insert_compatibility_catalog WHERE id = $1",
        request.rowId);

    if (rows.empty())
    {
        Logger::instance().error(
            "HardDeleteService: tool_insert_compatibility_catalog not found or already deleted: id=" +
            std::to_string(request.rowId));
        co_return result;
    }

    const auto deleteResult = co_await dbClient->execSqlCoro(
        "DELETE FROM public.tool_insert_compatibility_catalog WHERE id = $1",
        request.rowId);

    if (deleteResult.affectedRows() == 0)
    {
        Logger::instance().error(
            "HardDeleteService: tool_insert_compatibility_catalog not found or already deleted: id=" +
            std::to_string(request.rowId));
    }

    co_return result;
}
