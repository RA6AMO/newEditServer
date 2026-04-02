#include "Lan/RowDelete/BlueprintDetailsHardDeleteExecutor.h"
#include "Lan/RowDelete/CatalogWithImagesHardDeleteExecutor.h"
#include "Lan/RowDelete/DetailsCatalogHardDeleteExecutor.h"
#include "Lan/RowDelete/DetailImagesHardDeleteExecutor.h"
#include "Lan/RowDelete/HardDeleteExecutor.h"
#include "Lan/RowDelete/TechProcessCatalogHardDeleteExecutor.h"
#include "Lan/RowDelete/TechProcessVersionsHardDeleteExecutor.h"
#include "Lan/RowDelete/ToolInsertCompatibilityHardDeleteExecutor.h"
#include "Lan/allTableList.h"

#include <memory>
#include <string>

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
    registry->registerExecutor("tool_insert_compatibility_catalog",
                               std::make_shared<ToolInsertCompatibilityHardDeleteExecutor>());

    return registry;
}
