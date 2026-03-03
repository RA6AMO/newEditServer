#pragma once

#include "Lan/RowDelete/HardDeleteExecutor.h"

#include <memory>

class DetailsCatalogHardDeleteExecutor : public IHardDeleteExecutor
{
public:
    explicit DetailsCatalogHardDeleteExecutor(
        std::shared_ptr<HardDeleteExecutorRegistry> executorRegistry);

    drogon::Task<HardDeleteResult> execute(const HardDeleteRequest &request) override;

private:
    std::shared_ptr<HardDeleteExecutorRegistry> executorRegistry_;
};
