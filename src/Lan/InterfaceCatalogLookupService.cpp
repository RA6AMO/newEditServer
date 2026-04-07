#include "Lan/InterfaceCatalogLookupService.h"

#include "Lan/InterfaceCatalogLookupRepository.h"

#include <cctype>

namespace
{
constexpr int kDefaultLimit = 50;
constexpr int kMaxLimit = 100;
} // namespace

InterfaceCatalogLookupService::InterfaceCatalogLookupService()
    : repo_(std::make_shared<InterfaceCatalogLookupRepository>("default"))
{
}

drogon::Task<InterfaceCatalogLookupService::PageResult>
InterfaceCatalogLookupService::lookup(std::string query, int offset, int limit) const
{
    PageResult page;
    query = trimAscii(std::move(query));
    page.offset = normalizeOffset(offset);
    page.limit = normalizeLimit(limit);
    page.total = co_await repo_->countRows(query);
    if (page.total == 0)
    {
        co_return page;
    }

    const auto rows = co_await repo_->selectPage(query, page.offset, page.limit);
    page.items.reserve(rows.size());
    for (const auto &row : rows)
    {
        page.items.push_back(Item{row.id, row.name, row.description});
    }

    co_return page;
}

std::string InterfaceCatalogLookupService::trimAscii(std::string value)
{
    std::string::size_type left = 0;
    while (left < value.size() && std::isspace(static_cast<unsigned char>(value[left])))
    {
        ++left;
    }

    std::string::size_type right = value.size();
    while (right > left && std::isspace(static_cast<unsigned char>(value[right - 1])))
    {
        --right;
    }

    return value.substr(left, right - left);
}

int InterfaceCatalogLookupService::normalizeOffset(const int offset)
{
    return offset < 0 ? 0 : offset;
}

int InterfaceCatalogLookupService::normalizeLimit(const int limit)
{
    if (limit <= 0)
    {
        return kDefaultLimit;
    }
    return limit > kMaxLimit ? kMaxLimit : limit;
}
