#pragma once

#include "Lan/RowAdd/RowWriteTypes.h"

#include <drogon/utils/coroutine.h>
#include <json/json.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace toolinsertcompat
{
inline constexpr const char *kTableName = "tool_insert_compatibility_catalog";

struct LinkedEntity
{
    int64_t globalId = 0;
    int64_t objectId = 0;
    std::string objectType;
    std::string tableName;
};

struct ExistingRowState
{
    int64_t rowId = 0;
    int64_t toolGlobalId = 0;
    int64_t insertGlobalId = 0;
    std::string insertRole;
    std::optional<std::string> seatCode;
};

bool isWritableField(std::string_view fieldName);
bool isKnownField(std::string_view fieldName);
bool isServerManagedField(std::string_view fieldName);
std::optional<std::string> normalizeInsertRole(std::string_view value);
bool isAllowedInsertRole(const std::string &value);
bool isScalarOrNull(const Json::Value &value);
bool parsePositiveInt64(const Json::Value &value, int64_t &out);
bool isActiveDuplicateConstraintError(const std::string &dbError);
std::string effectiveInsertRole(const std::optional<std::string> &insertRole);

ValidationError makeBadRequestError(std::string message, Json::Value details = Json::nullValue);
ValidationError makeConflictError(std::string message, Json::Value details = Json::nullValue);
ValidationError makeNotFoundError(std::string message, Json::Value details = Json::nullValue);

std::optional<ValidationError> validateTextFields(const Json::Value &fields,
                                                  const Json::Value &columnsMeta,
                                                  const std::string &tableName);

drogon::Task<std::optional<ValidationError>> resolveLinkedEntities(int64_t toolGlobalId,
                                                                   int64_t insertGlobalId,
                                                                   LinkedEntity &toolEntity,
                                                                   LinkedEntity &insertEntity);

drogon::Task<std::optional<ValidationError>> ensureNoActiveDuplicate(int64_t toolGlobalId,
                                                                     int64_t insertGlobalId,
                                                                     const std::optional<std::string> &seatCode,
                                                                     const std::optional<std::string> &insertRole,
                                                                     std::optional<int64_t> excludeRowId = std::nullopt);

drogon::Task<std::optional<ValidationError>> loadExistingRowState(int64_t rowId,
                                                                  ExistingRowState &outState);
} // namespace toolinsertcompat
