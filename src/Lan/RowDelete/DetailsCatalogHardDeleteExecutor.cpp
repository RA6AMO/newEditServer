#include "Lan/RowDelete/DetailsCatalogHardDeleteExecutor.h"
#include "Lan/RowDelete/HardDeleteExecutor.h"
#include "Lan/RowDelete/HardDeleteService.h"

#include "Loger/Logger.h"

#include <drogon/drogon.h>

DetailsCatalogHardDeleteExecutor::DetailsCatalogHardDeleteExecutor(
    std::shared_ptr<HardDeleteExecutorRegistry> executorRegistry)
    : executorRegistry_(std::move(executorRegistry))
{
}

drogon::Task<HardDeleteResult> DetailsCatalogHardDeleteExecutor::execute(const HardDeleteRequest &request)
{
    HardDeleteResult result;
    result.rowId = request.rowId;

    auto dbClient = drogon::app().getDbClient("default");

    // Child executors update detail counters on their own connections.
    // Use a transaction-level lock shared with guard_detail_restore, not a row lock.
    auto guard = co_await dbClient->newTransactionCoro();
    auto lock = co_await guard->execSqlCoro(
        "SELECT pg_try_advisory_xact_lock(47001, hashint8($1::bigint)) AS acquired", request.rowId);
    if (!lock[0]["acquired"].as<bool>())
        throw HardDeleteError("busy", "Очистка детали уже выполняется", drogon::k409Conflict);

    auto catalogRows = co_await guard->execSqlCoro(
        "SELECT id, is_deleted, EXISTS (SELECT FROM public.stock_fixture_detail WHERE detail_id = $1) AS linked "
        "FROM public.details_catalog WHERE id = $1",
        request.rowId);

    if (catalogRows.empty())
    {
        Logger::instance().error("HardDeleteService: details_catalog not found or already deleted: id=" +
                                std::to_string(request.rowId));
        co_return result;
    }

    if (!catalogRows[0]["is_deleted"].as<bool>() || catalogRows[0]["linked"].as<bool>())
        throw HardDeleteError("conflict", "Деталь активна или связана с оснасткой", drogon::k409Conflict);

    auto techProcessExecutor = executorRegistry_->getExecutor("tech_process_catalog");
    if (!techProcessExecutor)
    {
        throw HardDeleteError("internal", "TechProcessCatalog executor not registered",
                             drogon::k500InternalServerError);
    }

    auto techProcessRows = co_await dbClient->execSqlCoro(
        "SELECT id FROM public.tech_process_catalog WHERE detail_id = $1",
        request.rowId);

    for (const auto &row : techProcessRows)
    {
        const int64_t techProcessId = row["id"].as<int64_t>();
        HardDeleteRequest childRequest;
        childRequest.table = "tech_process_catalog";
        childRequest.rowId = techProcessId;

        HardDeleteResult childResult = co_await techProcessExecutor->execute(childRequest);
        for (const auto &w : childResult.warnings)
        {
            result.warnings.append(w);
        }
    }

    auto blueprintExecutor = executorRegistry_->getExecutor("blueprint_details");
    if (!blueprintExecutor)
    {
        throw HardDeleteError("internal", "BlueprintDetails executor not registered",
                             drogon::k500InternalServerError);
    }

    auto blueprintRows = co_await dbClient->execSqlCoro(
        "SELECT id FROM public.blueprint_details WHERE detail_id = $1",
        request.rowId);

    for (const auto &row : blueprintRows)
    {
        const int64_t blueprintId = row["id"].as<int64_t>();
        HardDeleteRequest childRequest;
        childRequest.table = "blueprint_details";
        childRequest.rowId = blueprintId;

        HardDeleteResult childResult = co_await blueprintExecutor->execute(childRequest);
        for (const auto &w : childResult.warnings)
        {
            result.warnings.append(w);
        }
    }

    auto detailImagesExecutor = executorRegistry_->getExecutor("detail_images");
    if (!detailImagesExecutor)
    {
        throw HardDeleteError("internal", "DetailImages executor not registered",
                             drogon::k500InternalServerError);
    }

    auto detailImagesRows = co_await dbClient->execSqlCoro(
        "SELECT id FROM public.detail_images WHERE detail_id = $1",
        request.rowId);

    for (const auto &row : detailImagesRows)
    {
        const int64_t imageId = row["id"].as<int64_t>();
        HardDeleteRequest childRequest;
        childRequest.table = "detail_images";
        childRequest.rowId = imageId;

        HardDeleteResult childResult = co_await detailImagesExecutor->execute(childRequest);
        for (const auto &w : childResult.warnings)
        {
            result.warnings.append(w);
        }
    }

    auto delResult = co_await guard->execSqlCoro(
        "DELETE FROM public.details_catalog WHERE id = $1",
        request.rowId);

    if (delResult.affectedRows() == 0)
    {
        Logger::instance().error("HardDeleteService: details_catalog not found or already deleted: id=" +
                                std::to_string(request.rowId));
    }

    co_return result;
}
