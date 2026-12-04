// kiwi_brand_exe - build tool that brands Kiwi.exe.
//
// Kiwi.exe is a copy of CEF's bootstrap.exe (the sandboxed launcher that loads
// Kiwi.dll). This tool replaces the copy's embedded Windows icon and version
// information with Kiwi's. It carries those resources itself (compiled from
// win/kiwi_exe.rc) and writes them into the target with the Win32 resource
// update API. Everything else in the executable is left untouched.
//
// Usage: kiwi_brand_exe <path\to\Kiwi.exe>

#include <windows.h>

#include <cstdio>
#include <string>
#include <vector>

namespace {

struct ResourceId {
  LPCWSTR type;               // RT_ICON, RT_GROUP_ICON or RT_VERSION
  std::wstring name_string;   // set for string names
  WORD name_id = 0;           // set for integer names
  WORD lang = 0;

  LPCWSTR Name() const {
    return name_string.empty() ? MAKEINTRESOURCEW(name_id)
                               : name_string.c_str();
  }
};

struct EnumContext {
  LPCWSTR type;
  std::vector<ResourceId>* out;
};

BOOL CALLBACK OnLang(HMODULE, LPCWSTR, LPCWSTR name, WORD lang, LONG_PTR p) {
  auto* ctx = reinterpret_cast<EnumContext*>(p);
  ResourceId id;
  id.type = ctx->type;
  if (IS_INTRESOURCE(name)) {
    id.name_id = static_cast<WORD>(reinterpret_cast<ULONG_PTR>(name));
  } else {
    id.name_string = name;
  }
  id.lang = lang;
  ctx->out->push_back(id);
  return TRUE;
}

BOOL CALLBACK OnName(HMODULE module, LPCWSTR type, LPWSTR name, LONG_PTR p) {
  ::EnumResourceLanguagesW(module, type, name, OnLang, p);
  return TRUE;
}

// Lists all icon, icon-group and version resources in |module|.
std::vector<ResourceId> ListBrandingResources(HMODULE module) {
  std::vector<ResourceId> ids;
  for (LPCWSTR type : {RT_GROUP_ICON, RT_ICON, RT_VERSION}) {
    EnumContext ctx{type, &ids};
    ::EnumResourceNamesW(module, type, OnName,
                         reinterpret_cast<LONG_PTR>(&ctx));
  }
  return ids;
}

int Fail(const char* what) {
  std::fprintf(stderr, "kiwi_brand_exe: %s failed (error %lu)\n", what,
               ::GetLastError());
  return 1;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
  if (argc != 2) {
    std::fprintf(stderr, "usage: kiwi_brand_exe <path\\to\\Kiwi.exe>\n");
    return 2;
  }
  const wchar_t* target = argv[1];

  // 1. What the target currently has (to be removed).
  HMODULE old_module = ::LoadLibraryExW(
      target, nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
  if (!old_module) {
    return Fail("loading the target");
  }
  const std::vector<ResourceId> old_ids = ListBrandingResources(old_module);
  ::FreeLibrary(old_module);

  // 2. Kiwi's resources, carried by this tool.
  HMODULE self = ::GetModuleHandleW(nullptr);
  const std::vector<ResourceId> new_ids = ListBrandingResources(self);
  if (new_ids.empty()) {
    std::fprintf(stderr, "kiwi_brand_exe: no Kiwi resources embedded\n");
    return 1;
  }

  // 3. Rewrite: delete the old entries, add Kiwi's.
  HANDLE update = ::BeginUpdateResourceW(target, FALSE);
  if (!update) {
    return Fail("BeginUpdateResource");
  }
  for (const ResourceId& id : old_ids) {
    if (!::UpdateResourceW(update, id.type, id.Name(), id.lang, nullptr, 0)) {
      ::EndUpdateResourceW(update, TRUE);
      return Fail("removing an old resource");
    }
  }
  for (const ResourceId& id : new_ids) {
    HRSRC res = ::FindResourceExW(self, id.type, id.Name(), id.lang);
    HGLOBAL data = res ? ::LoadResource(self, res) : nullptr;
    void* bytes = data ? ::LockResource(data) : nullptr;
    if (!bytes ||
        !::UpdateResourceW(update, id.type, id.Name(), id.lang, bytes,
                           ::SizeofResource(self, res))) {
      ::EndUpdateResourceW(update, TRUE);
      return Fail("adding a Kiwi resource");
    }
  }
  if (!::EndUpdateResourceW(update, FALSE)) {
    return Fail("EndUpdateResource");
  }

  std::printf("kiwi_brand_exe: replaced %zu resources with %zu Kiwi resources\n",
              old_ids.size(), new_ids.size());
  return 0;
}
