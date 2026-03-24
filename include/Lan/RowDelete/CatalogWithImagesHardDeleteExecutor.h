#pragma once

#include "Lan/RowDelete/HardDeleteExecutor.h"

struct CatalogWithImagesDeleteSpec
{
    std::string catalogTable;
    std::string imagesTable;
    std::string imageFkColumn;
    std::string schema = "public";
};

class CatalogWithImagesHardDeleteExecutor : public IHardDeleteExecutor
{
public:
    explicit CatalogWithImagesHardDeleteExecutor(CatalogWithImagesDeleteSpec spec);

    drogon::Task<HardDeleteResult> execute(const HardDeleteRequest &request) override;

private:
    CatalogWithImagesDeleteSpec spec_;
};
