#include "Lan/RowDelete/BlueprintDetailsHardDeleteExecutor.h"
#include "Lan/RowDelete/CatalogWithImagesHardDeleteExecutor.h"
#include "Lan/RowDelete/DetailsCatalogHardDeleteExecutor.h"
#include "Lan/RowDelete/DetailImagesHardDeleteExecutor.h"
#include "Lan/RowDelete/HardDeleteExecutor.h"
#include "Lan/RowDelete/HardDeleteService.h"
#include "Lan/RowDelete/TechProcessCatalogHardDeleteExecutor.h"
#include "Lan/RowDelete/TechProcessVersionsHardDeleteExecutor.h"
#include "Lan/RowDelete/ToolInsertCompatibilityHardDeleteExecutor.h"
#include "Lan/ObjectInterfaceBindingSupport.h"
#include "Lan/allTableList.h"
#include "Loger/Logger.h"

#include <drogon/drogon.h>
#include <drogon/orm/Exception.h>
#include <memory>
#include <string>

namespace
{
class InterfaceCatalogHardDeleteExecutor : public IHardDeleteExecutor
{
public:
    drogon::Task<HardDeleteResult> execute(const HardDeleteRequest &request) override
    {
        HardDeleteResult result;
        result.rowId = request.rowId;

        auto dbClient = drogon::app().getDbClient("default");
        const auto rows = co_await dbClient->execSqlCoro(
            "SELECT id FROM public.interface_catalog WHERE id = $1",
            request.rowId);
        if (rows.empty())
        {
            Logger::instance().error(
                "HardDeleteService: interface_catalog not found or already deleted: id=" +
                std::to_string(request.rowId));
            co_return result;
        }

        try
        {
            const auto deleteResult = co_await dbClient->execSqlCoro(
                "DELETE FROM public.interface_catalog WHERE id = $1",
                request.rowId);
            if (deleteResult.affectedRows() == 0)
            {
                Logger::instance().error(
                    "HardDeleteService: interface_catalog not found or already deleted: id=" +
                    std::to_string(request.rowId));
            }
        }
        catch (const drogon::orm::DrogonDbException &e)
        {
            const std::string dbError = e.base().what();
            if (objectinterfacebinding::isInterfaceDeleteRestrictedError(dbError))
            {
                Json::Value details(Json::objectValue);
                details["rowId"] = static_cast<Json::Int64>(request.rowId);
                details["table"] = "interface_catalog";
                details["dbError"] = dbError;
                throw HardDeleteError("conflict",
                                      "Interface is still referenced by object interface bindings",
                                      drogon::k409Conflict,
                                      std::move(details));
            }
            throw;
        }

        co_return result;
    }
};

class ObjectInterfaceBindingHardDeleteExecutor : public IHardDeleteExecutor
{
public:
    drogon::Task<HardDeleteResult> execute(const HardDeleteRequest &request) override
    {
        HardDeleteResult result;
        result.rowId = request.rowId;

        auto dbClient = drogon::app().getDbClient("default");
        const auto rows = co_await dbClient->execSqlCoro(
            "SELECT id FROM public.object_interface_binding WHERE id = $1",
            request.rowId);
        if (rows.empty())
        {
            Logger::instance().error(
                "HardDeleteService: object_interface_binding not found or already deleted: id=" +
                std::to_string(request.rowId));
            co_return result;
        }

        const auto deleteResult = co_await dbClient->execSqlCoro(
            "DELETE FROM public.object_interface_binding WHERE id = $1",
            request.rowId);
        if (deleteResult.affectedRows() == 0)
        {
            Logger::instance().error(
                "HardDeleteService: object_interface_binding not found or already deleted: id=" +
                std::to_string(request.rowId));
        }

        co_return result;
    }
};
} // namespace

void HardDeleteExecutorRegistry::registerExecutor(const std::string &tableName,
                                                  std::shared_ptr<IHardDeleteExecutor> executor)
{
    executors_[tableName] = std::move(executor);
}

std::shared_ptr<IHardDeleteExecutor> HardDeleteExecutorRegistry::getExecutor(const std::string &tableName) const
{
    auto it = executors_.find(tableName);
    if (it == executors_.end())
    {
        const std::string baseTable = resolveBaseTable(tableName);
        if (baseTable != tableName)
        {
            auto itBase = executors_.find(baseTable);
            if (itBase != executors_.end())
            {
                return itBase->second;
            }
        }
        return nullptr;
    }
    return it->second;
}

std::shared_ptr<HardDeleteExecutorRegistry> createDefaultHardDeleteExecutorRegistry()
{
    auto registry = std::make_shared<HardDeleteExecutorRegistry>();

    // Для instrument catalog family новый catalog-with-images должен
    // подключаться через InstrumentCatalogSpec в allTableList.h.
    for (const auto &spec : kInstrumentCatalogSpecs)
    {
        registry->registerExecutor(spec.baseTable,
                                   std::make_shared<CatalogWithImagesHardDeleteExecutor>(
                                       CatalogWithImagesDeleteSpec{
                                           spec.baseTable,
                                           spec.imagesTable,
                                           spec.imageFkColumn,
                                           spec.schema,
                                       }));
    }

    registry->registerExecutor("tech_process_versions",
                              std::make_shared<TechProcessVersionsHardDeleteExecutor>());

    registry->registerExecutor("tech_process_catalog",
                               std::make_shared<TechProcessCatalogHardDeleteExecutor>(registry));

    registry->registerExecutor("detail_images", std::make_shared<DetailImagesHardDeleteExecutor>());
    registry->registerExecutor("blueprint_details", std::make_shared<BlueprintDetailsHardDeleteExecutor>());
    registry->registerExecutor("details_catalog", std::make_shared<DetailsCatalogHardDeleteExecutor>(registry));
    registry->registerExecutor("interface_catalog", std::make_shared<InterfaceCatalogHardDeleteExecutor>());
    registry->registerExecutor("object_interface_binding",
                               std::make_shared<ObjectInterfaceBindingHardDeleteExecutor>());
    registry->registerExecutor("tool_insert_compatibility_catalog",
                               std::make_shared<ToolInsertCompatibilityHardDeleteExecutor>());

    return registry;
}
