// The AI providers of the Tiện ích AI panel (add-ai-side-panel, design D4).
// See provider_list.h.

#include "vietbrowser/browser/ai_panel/provider_list.h"

#include <set>
#include <utility>

#include "base/check.h"
#include "base/json/json_reader.h"
#include "base/no_destructor.h"
#include "base/strings/string_util.h"
#include "base/values.h"
#include "url/url_constants.h"

namespace vietbrowser::ai_panel {

namespace {

constexpr char kPromptPlaceholder[] = "{prompt}";

std::vector<Provider>* g_providers_for_testing = nullptr;

// A host name as providers.json writes it: lower case letters, digits, dots
// and hyphens, optionally after "*.".
bool IsPlainHostPattern(std::string_view host) {
  if (base::StartsWith(host, "*.")) {
    host.remove_prefix(2);
  }
  if (host.empty() || host.front() == '.' || host.back() == '.') {
    return false;
  }
  for (char c : host) {
    if (!(base::IsAsciiLower(c) || base::IsAsciiDigit(c) || c == '.' ||
          c == '-')) {
      return false;
    }
  }
  return true;
}

bool ReadHosts(const base::DictValue& entry,
               std::string_view key,
               std::vector<std::string>* hosts,
               std::string* error) {
  const base::ListValue* list = entry.FindList(key);
  if (!list) {
    *error = std::string(key) + " is missing";
    return false;
  }
  for (const base::Value& value : *list) {
    if (!value.is_string() || !IsPlainHostPattern(value.GetString())) {
      *error = std::string(key) + " has an entry that is not a host name";
      return false;
    }
    hosts->push_back(value.GetString());
  }
  return true;
}

bool ReadString(const base::DictValue& entry,
                std::string_view key,
                bool required,
                std::string* out,
                std::string* error) {
  const std::string* value = entry.FindString(key);
  if (!value || (required && value->empty())) {
    *error = std::string(key) + " is missing";
    return false;
  }
  *out = *value;
  return true;
}

std::optional<Provider> ParseProvider(const base::Value& value,
                                      std::string* error) {
  if (!value.is_dict()) {
    *error = "a provider is not an object";
    return std::nullopt;
  }
  const base::DictValue& entry = value.GetDict();
  Provider provider;
  std::string home;
  if (!ReadString(entry, "id", true, &provider.id, error) ||
      !ReadString(entry, "name", true, &provider.name, error) ||
      !ReadString(entry, "company", true, &provider.company, error) ||
      !ReadString(entry, "line_vi", true, &provider.line_vi, error) ||
      !ReadString(entry, "line_en", true, &provider.line_en, error) ||
      !ReadString(entry, "home", true, &home, error) ||
      !ReadString(entry, "prompt_url", false, &provider.prompt_url, error) ||
      !ReadHosts(entry, "hosts", &provider.hosts, error) ||
      !ReadHosts(entry, "sign_in_hosts", &provider.sign_in_hosts, error)) {
    return std::nullopt;
  }
  const std::string name = provider.id;
  provider.home = GURL(home);
  if (!IsProviderAddress(provider, provider.home)) {
    *error = name + ": home is not https on one of its hosts";
    return std::nullopt;
  }
  if (provider.has_prompt_url()) {
    const size_t at = provider.prompt_url.find(kPromptPlaceholder);
    std::string example = provider.prompt_url;
    if (at == std::string::npos ||
        example.find(kPromptPlaceholder, at + 1) != std::string::npos) {
      *error = name + ": prompt_url must hold {prompt} once";
      return std::nullopt;
    }
    example.replace(at, sizeof(kPromptPlaceholder) - 1, "x");
    if (!IsProviderAddress(provider, GURL(example))) {
      *error = name + ": prompt_url is not https on one of its hosts";
      return std::nullopt;
    }
  }
  const std::optional<int> max_bytes = entry.FindInt("max_prompt_url_bytes");
  if (!max_bytes || *max_bytes < 256) {
    *error = name + ": max_prompt_url_bytes is missing or below 256";
    return std::nullopt;
  }
  provider.max_prompt_url_bytes = static_cast<size_t>(*max_bytes);
  return provider;
}

}  // namespace

Provider::Provider() = default;
Provider::Provider(const Provider&) = default;
Provider& Provider::operator=(const Provider&) = default;
Provider::Provider(Provider&&) = default;
Provider& Provider::operator=(Provider&&) = default;
Provider::~Provider() = default;

const std::string& Provider::LineFor(std::string_view locale) const {
  return base::StartsWith(locale, "vi") ? line_vi : line_en;
}

std::optional<std::vector<Provider>> ParseProviderList(std::string_view json,
                                                       std::string* error) {
  std::optional<base::Value> root = base::JSONReader::Read(json, 0);
  const base::DictValue* dict = root ? root->GetIfDict() : nullptr;
  const base::ListValue* list = dict ? dict->FindList("providers") : nullptr;
  if (!list) {
    *error = "not a provider list";
    return std::nullopt;
  }
  std::vector<Provider> providers;
  std::set<std::string> ids;
  for (const base::Value& value : *list) {
    std::optional<Provider> provider = ParseProvider(value, error);
    if (!provider) {
      return std::nullopt;
    }
    if (!ids.insert(provider->id).second) {
      *error = provider->id + ": the id is used twice";
      return std::nullopt;
    }
    providers.push_back(std::move(*provider));
  }
  return providers;
}

const std::vector<Provider>& Providers() {
  if (g_providers_for_testing) {
    return *g_providers_for_testing;
  }
  static const base::NoDestructor<std::vector<Provider>> built_in([] {
    std::string error;
    std::optional<std::vector<Provider>> providers =
        ParseProviderList(kBuiltInProvidersJson, &error);
    // embed_providers.py checked the JSON, and the unit tests check the
    // list; a list that does not parse is a build error.
    CHECK(providers) << error;
    return std::move(*providers);
  }());
  return *built_in;
}

const Provider* FindProvider(std::string_view id) {
  for (const Provider& provider : Providers()) {
    if (provider.id == id) {
      return &provider;
    }
  }
  return nullptr;
}

bool IsOnHosts(const GURL& url, const std::vector<std::string>& hosts) {
  if (!url.is_valid() || !url.SchemeIs(url::kHttpsScheme)) {
    return false;
  }
  const std::string_view host = url.host();
  for (const std::string& pattern : hosts) {
    if (base::StartsWith(pattern, "*.")) {
      const std::string_view domain = std::string_view(pattern).substr(1);
      if (host.size() > domain.size() && base::EndsWith(host, domain)) {
        return true;
      }
    } else if (host == pattern) {
      return true;
    }
  }
  return false;
}

bool IsProviderAddress(const Provider& provider, const GURL& url) {
  return IsOnHosts(url, provider.hosts);
}

bool IsSignInAddress(const Provider& provider, const GURL& url) {
  return IsOnHosts(url, provider.sign_in_hosts);
}

ScopedProvidersForTesting::ScopedProvidersForTesting(
    std::vector<Provider> providers) {
  CHECK(!g_providers_for_testing);
  g_providers_for_testing = new std::vector<Provider>(std::move(providers));
}

ScopedProvidersForTesting::~ScopedProvidersForTesting() {
  delete g_providers_for_testing;
  g_providers_for_testing = nullptr;
}

}  // namespace vietbrowser::ai_panel
