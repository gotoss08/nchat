// termkey.cpp
//
// Copyright (c) 2026 Kristofer Berggren
// All rights reserved.
//
// nchat is distributed under the MIT license, see LICENSE for details.

#include "termkey.h"

#include <cstdlib>
#include <cwchar>
#include <vector>

#include "strutil.h"

struct Layout
{
  const char* name;
  const wchar_t* chars;
};

#include "termkey_layouts.inc"

static const Layout* s_PreferredLayout = nullptr;

static wchar_t FindInLayout(const Layout& p_Layout, wchar_t p_Char)
{
  const wchar_t* match = wcschr(p_Layout.chars, p_Char);
  return (match != nullptr) ? (wchar_t)(0x21 + (match - p_Layout.chars)) : 0;
}

static wchar_t UsShift(wchar_t p_Char)
{
  static const std::wstring plain = L"`1234567890-=[]\\;',./";
  static const std::wstring shifted = L"~!@#$%^&*()_+{}|:\"<>?";
  if ((p_Char >= 'a') && (p_Char <= 'z')) return p_Char - 'a' + 'A';

  const size_t pos = plain.find(p_Char);
  return (pos != std::wstring::npos) ? shifted[pos] : p_Char;
}

static bool IsAscii(wchar_t p_Char)
{
  return (p_Char > 0) && (p_Char < 0x80);
}

static std::string CtrlSequence(wchar_t p_Char)
{
  if ((p_Char >= 'a') && (p_Char <= 'z')) return std::string(1, (char)(p_Char - 'a' + 1));

  if ((p_Char >= '@') && (p_Char <= '_')) return std::string(1, (char)(p_Char - '@'));

  if (p_Char == ' ') return std::string(1, '\0');

  if (p_Char == '/') return std::string(1, '\x1f');

  return "";
}

static std::string CharSequence(wchar_t p_Char, int p_Mods)
{
  std::string sequence = (p_Mods & TermKey::ModCtrl) ? CtrlSequence(p_Char)
                                                     : StrUtil::ToString(std::wstring(1, p_Char));
  if (sequence.empty()) return "";

  return ((p_Mods & TermKey::ModAlt) ? "\033" : "") + sequence;
}

static std::string FunctionSequence(int p_Number, char p_Final, int p_Mods)
{
  if (p_Mods == 0)
  {
    return "\033[" + ((p_Final == '~') ? std::to_string(p_Number) : "") + p_Final;
  }

  return "\033[" + std::to_string(p_Number) + ";" + std::to_string(p_Mods + 1) + p_Final;
}

// Keypad keys have own codes in the kitty protocol
static std::string KeypadSequence(int p_Code, int p_Mods)
{
  static const std::string chars = "0123456789./*-+\r=";
  if ((p_Code >= 57399) && (p_Code < (57399 + (int)chars.size())))
  {
    return CharSequence(chars[p_Code - 57399], p_Mods);
  }

  switch (p_Code)
  {
    case 57417: return FunctionSequence(1, 'D', p_Mods);
    case 57418: return FunctionSequence(1, 'C', p_Mods);
    case 57419: return FunctionSequence(1, 'A', p_Mods);
    case 57420: return FunctionSequence(1, 'B', p_Mods);
    case 57421: return FunctionSequence(5, '~', p_Mods);
    case 57422: return FunctionSequence(6, '~', p_Mods);
    case 57423: return FunctionSequence(1, 'H', p_Mods);
    case 57424: return FunctionSequence(1, 'F', p_Mods);
    case 57425: return FunctionSequence(2, '~', p_Mods);
    case 57426: return FunctionSequence(3, '~', p_Mods);
    default: return "";
  }
}

static std::string KeySequence(int p_Code, int p_Shifted, int p_Base, int p_Mods)
{
  const bool isShift = (p_Mods & TermKey::ModShift);
  switch (p_Code)
  {
    case 9:
      return isShift ? "\033[Z" : CharSequence(9, p_Mods & TermKey::ModAlt);

    case 13:
      return "\r";

    case 27:
      return "\033";

    case 127:
      return (p_Mods & (TermKey::ModAlt | TermKey::ModCtrl)) ? "\033\177" : "\177";

    default:
      break;
  }

  if ((p_Code >= 57344) && (p_Code <= 63743)) return KeypadSequence(p_Code, p_Mods);

  if (p_Code < 0x20) return "";

  const wchar_t shifted = (p_Shifted > 0) ? p_Shifted : (isShift ? UsShift(p_Code) : p_Code);
  if ((p_Mods & (TermKey::ModAlt | TermKey::ModCtrl)) == 0) return CharSequence(shifted, 0);

  const wchar_t base = isShift ? UsShift(p_Base) : p_Base;
  if (!IsAscii(p_Code)) return CharSequence((base > 0) ? base : TermKey::ToLatin(shifted), p_Mods);

  // punctuation is on other keys in non-Latin layouts, for example ctrl-/ is reported as ctrl-.
  const std::string sequence = CharSequence(shifted, p_Mods);
  return (sequence.empty() && (base > 0)) ? CharSequence(base, p_Mods) : sequence;
}

static std::vector<int> SplitNumbers(const std::string& p_Str, char p_Delim)
{
  std::vector<int> numbers;
  size_t pos = 0;
  while (true)
  {
    numbers.push_back(atoi(p_Str.c_str() + pos));
    pos = p_Str.find(p_Delim, pos);
    if (pos == std::string::npos) return numbers;

    ++pos;
  }
}

std::string TermKey::FromCsi(const std::string& p_Params, char p_Final)
{
  std::vector<std::string> params;
  size_t start = 0;
  while (true)
  {
    const size_t end = p_Params.find(';', start);
    params.push_back(p_Params.substr(start, end - start));
    if (end == std::string::npos) break;

    start = end + 1;
  }

  const int number = atoi(params[0].c_str());
  const int modsParam = (params.size() > 1) ? atoi(params[1].c_str()) : 1;
  const int reported = (modsParam > 0) ? (modsParam - 1) : 0;
  const int superHyper = (1 << 3) | (1 << 4);
  const int meta = (1 << 5);
  if (reported & superHyper) return "";

  // lock modifiers are ignored
  const int mods = (reported & (ModShift | ModAlt | ModCtrl)) | ((reported & meta) ? ModAlt : 0);

  if (p_Final == 'u')
  {
    std::vector<int> codes = SplitNumbers(params[0], ':');
    codes.resize(3);
    return KeySequence(codes[0], codes[1], codes[2], mods);
  }

  if ((p_Final == '~') && (number == 27) && (params.size() == 3))
  {
    return KeySequence(atoi(params[2].c_str()), 0, 0, mods);
  }

  static const std::string functionFinals = "ABCDEFHPQRS";
  if ((p_Final == '~') || (functionFinals.find(p_Final) != std::string::npos))
  {
    return FunctionSequence((p_Final == '~') ? number : 1, p_Final, mods);
  }

  return "";
}

std::string TermKey::FromMeta(wchar_t p_Char)
{
  return CharSequence(ToLatin(p_Char), ModAlt);
}

std::string TermKey::StripModifiers(const std::string& p_Sequence)
{
  const size_t pos = p_Sequence.find(';');
  if (pos == std::string::npos) return p_Sequence;

  const char final = p_Sequence.back();
  return (final == '~') ? (p_Sequence.substr(0, pos) + final) : (std::string("\033[") + final);
}

wchar_t TermKey::ToLatin(wchar_t p_Char)
{
  if (p_Char < 0x80) return p_Char;

  if (s_PreferredLayout != nullptr)
  {
    const wchar_t latin = FindInLayout(*s_PreferredLayout, p_Char);
    if (latin != 0) return latin;
  }

  for (const Layout& layout : s_Layouts)
  {
    const wchar_t latin = FindInLayout(layout, p_Char);
    if (latin != 0) return latin;
  }

  return p_Char;
}

bool TermKey::SetLayout(const std::string& p_Name)
{
  s_PreferredLayout = nullptr;
  if (p_Name.empty()) return true;

  for (const Layout& layout : s_Layouts)
  {
    if (p_Name == layout.name)
    {
      s_PreferredLayout = &layout;
      return true;
    }
  }

  return false;
}
