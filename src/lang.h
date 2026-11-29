#pragma once
// Interface language (English by default, French on request). Shared by the mod and the
// installer: every visible text is written as Tr(L"English", L"Français").
#include <cwchar>
#include <string>

enum class Lang { En = 0, Fr = 1 };

inline Lang& CurrentLangRef() {
  static Lang lang = Lang::En;
  return lang;
}
inline Lang CurrentLang() { return CurrentLangRef(); }
inline void SetLang(Lang lang) { CurrentLangRef() = lang; }

inline const wchar_t* Tr(const wchar_t* en, const wchar_t* fr) { return CurrentLang() == Lang::Fr ? fr : en; }

// "en" / "fr" as stored in CS2FreeParty.ini ([General] Language). Anything else: English.
inline Lang LangFromCode(const std::wstring& code) { return _wcsicmp(code.c_str(), L"fr") == 0 ? Lang::Fr : Lang::En; }
inline const wchar_t* LangCode(Lang lang) { return lang == Lang::Fr ? L"fr" : L"en"; }

// Names shown in the language menus (each in its own language).
inline const wchar_t* LangName(Lang lang) { return lang == Lang::Fr ? L"Français" : L"English"; }
