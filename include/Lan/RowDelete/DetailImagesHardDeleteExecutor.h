#pragma once

#include "Lan/RowDelete/HardDeleteExecutor.h"

class DetailImagesHardDeleteExecutor : public IHardDeleteExecutor
{
public:
    drogon::Task<HardDeleteResult> execute(const HardDeleteRequest &request) override;
};
