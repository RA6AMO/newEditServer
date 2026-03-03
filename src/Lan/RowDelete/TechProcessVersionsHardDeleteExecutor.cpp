#include "Lan/RowDelete/TechProcessVersionsHardDeleteExecutor.h"
#include "Lan/RowDelete/DeleteTPFiles/TechProcessFilesDeleteService.h"
#include "Lan/RowDelete/HardDeleteService.h"

#include "Loger/Logger.h"

#include <drogon/drogon.h>

drogon::Task<HardDeleteResult> TechProcessVersionsHardDeleteExecutor::execute(const HardDeleteRequest &request)
{
    HardDeleteResult result;
    result.rowId = request.rowId;

    TechProcessFilesDeleteService filesSvc;
    TechProcessFilesDeleteResult filesResult;
    try
    {
        filesResult = co_await filesSvc.deleteByVersionId(request.rowId);
    }
    catch (const TechProcessFilesDeleteError &e)
    {
        const auto status = (e.code() == "bad_request") ? drogon::k400BadRequest : drogon::k500InternalServerError;
        throw HardDeleteError(e.code(), e.what(), status, e.details());
    }

    for (const auto &w : filesResult.warnings)
    {
        result.warnings.append(w);
    }

    auto dbClient = drogon::app().getDbClient("default");
    auto delResult = co_await dbClient->execSqlCoro(
        "DELETE FROM public.tech_process_versions WHERE id = $1",
        request.rowId);

    if (delResult.affectedRows() == 0)
    {
        Logger::instance().error("HardDeleteService: version not found or already deleted: id=" +
                                std::to_string(request.rowId));
    }

    co_return result;
}
