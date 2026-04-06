#pragma once

#include "Lan/RowAdd/RowWriteTypes.h"

#include <drogon/utils/coroutine.h>
#include <json/json.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace objectinterfacebinding
{
inline constexpr const char *kTableName = "object_interface_binding";
inline constexpr const char *kInterfaceTableName = "interface_catalog";
inline constexpr const char *kActiveUniqueIndexName = "ux_object_interface_binding_active";

struct ExistingRowState
{
    int64_t rowId = 0;
    int64_t ownerGlobalId = 0;
    int64_t interfaceId = 0;
    std::string role;
};

bool isWritableField(std::string_view fieldName);
bool isKnownField(std::string_view fieldName);
bool isServerManagedField(std::string_view fieldName);
bool isScalarOrNull(const Json::Value &value);
bool parsePositiveInt64(const Json::Value &value, int64_t &out);
std::optional<std::string> normalizeRole(std::string_view value);
bool isAllowedRole(const std::string &value);
bool isActiveDuplicateConstraintError(const std::string &dbError);
bool isInterfaceDeleteRestrictedError(const std::string &dbError);
bool isRestoreBlockedByDeletedParentError(const std::string &dbError);

ValidationError makeBadRequestError(std::string message, Json::Value details = Json::nullValue);
ValidationError makeConflictError(std::string message, Json::Value details = Json::nullValue);
ValidationError makeNotFoundError(std::string message, Json::Value details = Json::nullValue);

std::optional<ValidationError> validateTextFields(const Json::Value &fields,
                                                  const Json::Value &columnsMeta,
                                                  const std::string &tableName);

drogon::Task<std::optional<ValidationError>> resolveCreateReferences(int64_t ownerGlobalId,
                                                                     int64_t interfaceId);

drogon::Task<std::optional<ValidationError>> ensureNoActiveDuplicate(int64_t ownerGlobalId,
                                                                     int64_t interfaceId,
                                                                     const std::string &role,
                                                                     std::optional<int64_t> excludeRowId =
                                                                         std::nullopt);

drogon::Task<std::optional<ValidationError>> loadExistingRowState(int64_t rowId,
                                                                  ExistingRowState &outState);
} // namespace objectinterfacebinding
