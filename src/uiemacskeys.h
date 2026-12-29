// uiemacskeys.h
//
// Copyright (c) 2026 Kristofer Berggren
// All rights reserved.
//
// nchat is distributed under the MIT license, see LICENSE for details.

#pragma once

#include <functional>
#include <map>
#include <string>

#include <wchar.h>

#include "textedit.h"

// Emacs key bindings for the text entry (entry_keymap=emacs)
class UiEmacsKeys
{
public:
  // What the caller shall do for a key press
  enum Action
  {
    ActionNone,        // handled
    ActionPass,        // handle key normally, it may have been replaced by another one
    ActionTextChanged, // handled, text was changed
    ActionPrevLine,    // move cursor count lines up / down
    ActionNextLine,
    ActionEndSelect,   // leave message selection
  };

  struct Entry
  {
    std::string id;     // identifies the text, i.e. the chat
    std::wstring& str;
    int& pos;
    bool isTextFocus;   // false when keys are for the selected message
    bool isSelect;      // message selection active
  };

  UiEmacsKeys(const TextEdit::GetClipboardFunc& p_GetClipboard, const TextEdit::SetClipboardFunc& p_SetClipboard);

  static bool IsEnabled();
  static std::string GetKeyDisplay(const std::string& p_Func);

  Action HandleKey(wint_t& p_Key, Entry p_Entry, int& p_Count);
  const std::wstring& GetEcho() const;
  int GetActiveMark(const std::string& p_Id) const;

private:
  void InitKeys();
  Action HandlePrefixKey(wint_t& p_Key, Entry& p_Entry);
  Action HandleSearchKey(wint_t& p_Key, Entry& p_Entry, bool& p_IsHandled);
  bool HandleArgKey(wint_t p_Key);
  Action RunCommand(Entry& p_Entry, TextEdit::Command p_Command, int p_Arg, bool p_HasArg);
  void UpdateSearch(Entry& p_Entry, int p_Pos);

private:
  TextEdit m_TextEdit;
  std::map<std::string, TextEdit::Buffer> m_Buffers;
  std::map<wint_t, TextEdit::Command> m_Commands;
  std::map<wint_t, std::string> m_Functions;       // no message selected, nchat functions
  std::map<wint_t, std::string> m_SelectFunctions; // message selected, nchat functions
  std::map<wint_t, int> m_MetaDigits;
  std::wstring m_Echo;

  wint_t m_KeyNextLine = 0;
  wint_t m_KeyPrevLine = 0;
  wint_t m_KeyCopy = 0;
  wint_t m_KeyMetaMinus = 0;
  wint_t m_KeyIgnore = 0;

  wchar_t m_Prefix = 0; // 'c' or 'x', while waiting for the key after ctrl-c / ctrl-x

  bool m_HasArg = false;
  bool m_HasArgDigits = false;
  bool m_IsArgNegative = false;
  int m_Arg = 1;

  bool m_IsSearch = false;
  bool m_IsSearchForward = true;
  bool m_IsSearchFailed = false;
  int m_SearchStart = 0;
  std::wstring m_SearchText;
  std::wstring m_LastSearchText;
};
