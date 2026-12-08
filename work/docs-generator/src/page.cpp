#include "data.hpp"
#include "templates.hpp"

#include <mustache/mustache.hpp>
#include <simdjson.h>

#include <string_view>

namespace {

constexpr auto make()
{
    return docs_json;
}

constexpr auto page = mustache::static_page_of<PAGE_TEMPLATE, make,
    mustache::static_partial<"head", template_head>, mustache::static_partial<"foot", template_foot>,
    mustache::static_partial<"entries", template_entries>>;

}

std::string_view PAGE_FUNCTION()
{
    return std::string_view(page.data());
}
