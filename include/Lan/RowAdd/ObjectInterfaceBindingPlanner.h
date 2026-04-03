#pragma once

#include "Lan/RowAdd/RowWritePlanner.h"

// Planner for creating object-interface bindings.
// It validates references to global objects/interfaces and normalizes the binding role.
class ObjectInterfaceBindingPlanner : public ITableRowWritePlanner
{
public:
    ObjectInterfaceBindingPlanner(std::string tableName, std::string schema);

    drogon::Task<std::optional<ValidationError>> validate(const RowController::ParsedRequest &parsed) const override;

    drogon::Task<int64_t> insertBaseRow(const RowController::ParsedRequest &parsed,
                                        const std::shared_ptr<drogon::orm::Transaction> &trans) const override;

    RowWritePlan buildWritePlan(int64_t rowId,
                                const RowController::ParsedRequest &parsed,
                                const std::unordered_map<std::string, std::string> &objectKeys,
                                const MinioClient::Config &minioConfig) const override;

private:
    std::string tableName_;
    std::string baseTable_;
    std::string schema_;
};
