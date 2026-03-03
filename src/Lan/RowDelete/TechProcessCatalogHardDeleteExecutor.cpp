#include "Lan/RowDelete/TechProcessCatalogHardDeleteExecutor.h"
#include "Lan/RowDelete/HardDeleteExecutor.h"
#include "Lan/RowDelete/HardDeleteService.h"

#include "Loger/Logger.h"

#include <drogon/drogon.h>

TechProcessCatalogHardDeleteExecutor::TechProcessCatalogHardDeleteExecutor(
    std::shared_ptr<HardDeleteExecutorRegistry> executorRegistry)
    : executorRegistry_(std::move(executorRegistry))
{
}

drogon::Task<HardDeleteResult> TechProcessCatalogHardDeleteExecutor::execute(const HardDeleteRequest &request)
{
    HardDeleteResult result;
    result.rowId = request.rowId;

    auto dbClient = drogon::app().getDbClient("default");

    auto catalogRows = co_await dbClient->execSqlCoro(
        "SELECT global_id FROM public.tech_process_catalog WHERE id = $1",
        request.rowId);

    if (catalogRows.empty())
    {
        Logger::instance().error("HardDeleteService: catalog not found or already deleted: id=" +
                                std::to_string(request.rowId));
        co_return result;
    }

    const int64_t globalId = catalogRows[0]["global_id"].as<int64_t>();

    auto versionRows = co_await dbClient->execSqlCoro(
        "SELECT id FROM public.tech_process_versions WHERE techc_process_id = $1",
        globalId);

    auto versionsExecutor = executorRegistry_->getExecutor("tech_process_versions");
    if (!versionsExecutor)
    {
        throw HardDeleteError("internal", "TechProcessVersions executor not registered",
                             drogon::k500InternalServerError);
    }

    for (const auto &row : versionRows)
    {
        const int64_t versionId = row["id"].as<int64_t>();
        HardDeleteRequest versionRequest;
        versionRequest.table = "tech_process_versions";
        versionRequest.rowId = versionId;

        HardDeleteResult versionResult = co_await versionsExecutor->execute(versionRequest);
        for (const auto &w : versionResult.warnings)
        {
            result.warnings.append(w);
        }
    }

    auto delResult = co_await dbClient->execSqlCoro(
        "DELETE FROM public.tech_process_catalog WHERE id = $1",
        request.rowId);

    if (delResult.affectedRows() == 0)
    {
        Logger::instance().error("HardDeleteService: catalog not found or already deleted: id=" +
                                std::to_string(request.rowId));
    }

    co_return result;
}
