// uiemacskeys.cpp
//
// Copyright (c) 2026 Kristofer Berggren
// All rights reserved.
//
// nchat is distributed under the MIT license, see LICENSE for details.

#include "uiemacskeys.h"

#include <algorithm>

#include "clipboard.h"
#include "strutil.h"
#include "termkey.h"
#include "uiconfig.h"
#include "uikeyconfig.h"

static const int s_MaxArg = 1000;

static const std::map<wchar_t, std::string>& GetPrefixFunctions(wchar_t p_Prefix)
{
  static const std::map<wchar_t, std::string> ctrlC =
  {
    { 'C' - '@', "send_msg" },
    { 'K' - '@', "cancel" },
    { 'c', "ext_call" },
    { 'd', "delete_chat" },
    { 'e', "select_emoji" },
    { 'f', "unread_chat" },
    { 'h', "toggle_help" },
    { 'l', "open_link" },
    { 'm', "select_mention" },
    { 'n', "goto_chat" },
    { 'o', "other_commands_help" },
    { 'p', "jump_pinned" },
    { 't', "transfer" },
    { 'v', "open" },
    { 'w', "open_msg" },
    { 'y', "toggle_emoji" },
  };
  static const std::map<wchar_t, std::string> ctrlX =
  {
    { 'C' - '@', "quit" },
  };
  return (p_Prefix == 'c') ? ctrlC : ctrlX;
}

static const std::map<wchar_t, TextEdit::Command>& GetCtrlXCommands()
{
  static const std::map<wchar_t, TextEdit::Command> commands =
  {
    { 'X' - '@', TextEdit::ExchangePointAndMark },
    { 'h', TextEdit::MarkWholeBuffer },
    { 'u', TextEdit::Undo },
  };
  return commands;
}

static bool IsCtrl(wint_t p_Key, char p_Char)
{
  return p_Key == (wint_t)(p_Char - '@');
}

UiEmacsKeys::UiEmacsKeys(const TextEdit::GetClipboardFunc& p_GetClipboard,
                         const TextEdit::SetClipboardFunc& p_SetClipboard)
  : m_TextEdit(p_GetClipboard, p_SetClipboard)
{
}

bool UiEmacsKeys::IsEnabled()
{
  static const bool isEnabled = (UiConfig::GetStr("entry_keymap") == "emacs");
  return isEnabled;
}

std::string UiEmacsKeys::GetKeyDisplay(const std::string& p_Func)
{
  static const std::map<std::string, std::string> keys = []()
  {
    std::map<std::string, std::string> displays =
    {
      { "cut", "C-w" },
      { "copy", "M-w" },
      { "paste", "C-y" },
    };
    for (const wchar_t prefix : { L'c', L'x' })
    {
      for (const auto& function : GetPrefixFunctions(prefix))
      {
        const wchar_t ch = function.first;
        displays[function.second] = std::string("C-") + (char)prefix + " " +
          ((ch < 0x20) ? (std::string("C-") + (char)(ch - 1 + 'a')) : std::string(1, (char)ch));
      }
    }

    return displays;
  }();

  auto it = keys.find(p_Func);
  return (it != keys.end()) ? it->second : "";
}

void UiEmacsKeys::InitKeys()
{
  static const std::map<std::string, TextEdit::Command> commands =
  {
    { "C-f", TextEdit::ForwardChar },
    { "C-b", TextEdit::BackwardChar },
    { "M-f", TextEdit::ForwardWord },
    { "M-b", TextEdit::BackwardWord },
    { "C-a", TextEdit::BeginningOfLine },
    { "C-e", TextEdit::EndOfLine },
    { "M-<", TextEdit::BeginningOfBuffer },
    { "M->", TextEdit::EndOfBuffer },
    { "C-d", TextEdit::DeleteChar },
    { "C-k", TextEdit::KillLine },
    { "M-d", TextEdit::KillWord },
    { "C-w", TextEdit::KillRegion },
    { "M-w", TextEdit::CopyRegion },
    { "C-y", TextEdit::Yank },
    { "M-y", TextEdit::YankPop },
    { "C-@", TextEdit::SetMark },
    { "C-t", TextEdit::TransposeChars },
    { "M-t", TextEdit::TransposeWords },
    { "M-u", TextEdit::UpcaseWord },
    { "M-l", TextEdit::DowncaseWord },
    { "M-c", TextEdit::CapitalizeWord },
    { "C-o", TextEdit::OpenLine },
    { "C-_", TextEdit::Undo },
    { "C-g", TextEdit::KeyboardQuit },
  };
  for (const auto& command : commands)
  {
    m_Commands[UiKeyConfig::GetChordKey(command.first)] = command.second;
  }

  static const std::map<std::string, TextEdit::Command> configCommands =
  {
    { "left", TextEdit::BackwardChar },
    { "right", TextEdit::ForwardChar },
    { "backward_word", TextEdit::BackwardWord },
    { "forward_word", TextEdit::ForwardWord },
    { "backspace", TextEdit::DeleteBackwardChar },
    { "backspace_alt", TextEdit::DeleteBackwardChar },
    { "delete", TextEdit::DeleteChar },
    { "kill_word", TextEdit::KillWord },
    { "backward_kill_word", TextEdit::BackwardKillWord },
  };
  for (const auto& command : configCommands)
  {
    m_Commands[UiKeyConfig::GetKey(command.first)] = command.second;
  }

  m_Functions[UiKeyConfig::GetChordKey("C-v")] = "next_page";
  m_Functions[UiKeyConfig::GetChordKey("M-v")] = "prev_page";

  m_SelectFunctions = m_Functions;
  m_SelectFunctions[UiKeyConfig::GetChordKey("C-n")] = "down";
  m_SelectFunctions[UiKeyConfig::GetChordKey("C-p")] = "up";
  m_SelectFunctions[UiKeyConfig::GetChordKey("M-w")] = "copy";
  m_SelectFunctions[UiKeyConfig::GetChordKey("C-v")] = "open";

  for (int i = 0; i <= 9; ++i)
  {
    m_MetaDigits[UiKeyConfig::GetChordKey("M-" + std::to_string(i))] = i;
  }

  m_KeyNextLine = UiKeyConfig::GetChordKey("C-n");
  m_KeyPrevLine = UiKeyConfig::GetChordKey("C-p");
  m_KeyCopy = UiKeyConfig::GetChordKey("M-w");
  m_KeyMetaMinus = UiKeyConfig::GetChordKey("M--");
  m_KeyIgnore = UiKeyConfig::GetChordKey("M-x"); // cuts all text in the default key map
}

UiEmacsKeys::Action UiEmacsKeys::HandleKey(wint_t& p_Key, Entry p_Entry, int& p_Count)
{
  if (m_Commands.empty())
  {
    InitKeys();
  }

  static const wint_t keyResize = UiKeyConfig::GetKey("terminal_resize");
  static const wint_t keyFocusIn = UiKeyConfig::GetKey("terminal_focus_in");
  static const wint_t keyFocusOut = UiKeyConfig::GetKey("terminal_focus_out");
  if ((p_Key == keyResize) || (p_Key == keyFocusIn) || (p_Key == keyFocusOut)) return ActionPass;

  m_Echo.clear();

  if (m_IsSearch)
  {
    bool isHandled = false;
    const Action action = HandleSearchKey(p_Key, p_Entry, isHandled);
    if (isHandled) return action;
  }

  if (m_Prefix != 0) return HandlePrefixKey(p_Key, p_Entry);

  if (IsCtrl(p_Key, 'C') || IsCtrl(p_Key, 'X'))
  {
    m_Prefix = IsCtrl(p_Key, 'C') ? 'c' : 'x';
    m_Echo = std::wstring(L"C-") + m_Prefix + L"-";
    return ActionNone;
  }

  auto selectFunction = p_Entry.isSelect ? m_SelectFunctions.find(p_Key) : m_SelectFunctions.end();
  if (!p_Entry.isTextFocus)
  {
    if (IsCtrl(p_Key, 'G')) return ActionEndSelect;

    if ((selectFunction == m_SelectFunctions.end()) &&
        (!StrUtil::IsValidTextKey(p_Key) || UiKeyConfig::IsFunctionKey(p_Key))) return ActionPass;
  }

  if (HandleArgKey(p_Key)) return ActionNone;

  const bool hasArg = m_HasArg;
  const int arg = m_IsArgNegative ? -m_Arg : m_Arg;
  m_HasArg = false;
  m_HasArgDigits = false;
  m_IsArgNegative = false;
  m_Arg = 1;

  // an active region in the text takes precedence for copy
  const bool isCopyRegion = p_Entry.isTextFocus && (GetActiveMark(p_Entry.id) >= 0) && (p_Key == m_KeyCopy);
  if ((selectFunction != m_SelectFunctions.end()) && !isCopyRegion)
  {
    m_TextEdit.EndSequence();
    p_Key = UiKeyConfig::GetKey(selectFunction->second);
    return ActionPass;
  }

  if ((p_Key == m_KeyNextLine) || (p_Key == m_KeyPrevLine))
  {
    m_TextEdit.EndSequence();
    p_Count = std::abs(arg);
    return ((p_Key == m_KeyNextLine) == (arg >= 0)) ? ActionNextLine : ActionPrevLine;
  }

  if (IsCtrl(p_Key, 'S') || IsCtrl(p_Key, 'R'))
  {
    m_TextEdit.EndSequence();
    m_IsSearch = true;
    m_IsSearchForward = IsCtrl(p_Key, 'S');
    m_SearchStart = p_Entry.pos;
    m_SearchText.clear();
    UpdateSearch(p_Entry, p_Entry.pos);
    return ActionNone;
  }

  if (p_Key == m_KeyIgnore) return ActionNone;

  auto command = m_Commands.find(p_Key);
  if (command != m_Commands.end())
  {
    if ((command->second == TextEdit::KeyboardQuit) && p_Entry.isSelect && (GetActiveMark(p_Entry.id) < 0))
    {
      return ActionEndSelect;
    }

    if ((command->second == TextEdit::Yank) && Clipboard::HasImage())
    {
      m_TextEdit.EndSequence();
      p_Key = UiKeyConfig::GetKey("paste");
      return ActionPass;
    }

    return RunCommand(p_Entry, command->second, arg, hasArg);
  }

  auto function = m_Functions.find(p_Key);
  if (function != m_Functions.end())
  {
    p_Key = UiKeyConfig::GetKey(function->second);
    return ActionPass;
  }

  static const wint_t keyLinebreak = UiKeyConfig::GetKey("linebreak");
  const bool isText = StrUtil::IsValidTextKey(p_Key) && !UiKeyConfig::IsFunctionKey(p_Key);
  if (!isText && (p_Key != keyLinebreak))
  {
    m_TextEdit.EndSequence();
    return ActionPass;
  }

  std::wstring text(1, isText ? (wchar_t)p_Key : L'\n');
  if (isText && (p_Key > 0xff) && (StrUtil::WStringWidth(text) > 1))
  {
    text += (wchar_t)EMOJI_PAD;
  }

  m_TextEdit.Insert(m_Buffers[p_Entry.id], p_Entry.str, p_Entry.pos, text, std::max(arg, 0));
  return ActionTextChanged;
}

UiEmacsKeys::Action UiEmacsKeys::HandlePrefixKey(wint_t& p_Key, Entry& p_Entry)
{
  const wchar_t prefix = m_Prefix;
  m_Prefix = 0;
  m_HasArg = false;
  m_HasArgDigits = false;
  m_IsArgNegative = false;
  m_Arg = 1;

  if (IsCtrl(p_Key, 'G'))
  {
    m_Echo = L"Quit";
    return ActionNone;
  }

  const wchar_t ch = UiKeyConfig::IsFunctionKey(p_Key) ? 0 : TermKey::ToLatin(p_Key);
  if (prefix == 'x')
  {
    auto command = GetCtrlXCommands().find(ch);
    if (command != GetCtrlXCommands().end()) return RunCommand(p_Entry, command->second, 1, false);
  }

  const std::map<wchar_t, std::string>& functions = GetPrefixFunctions(prefix);
  auto function = functions.find(ch);
  if (function != functions.end())
  {
    m_TextEdit.EndSequence();
    p_Key = UiKeyConfig::GetKey(function->second);
    return ActionPass;
  }

  m_Echo = std::wstring(L"C-") + prefix + L" key is undefined";
  return ActionNone;
}

UiEmacsKeys::Action UiEmacsKeys::HandleSearchKey(wint_t& p_Key, Entry& p_Entry, bool& p_IsHandled)
{
  static const wint_t keyBackspace = UiKeyConfig::GetKey("backspace");
  static const wint_t keyBackspaceAlt = UiKeyConfig::GetKey("backspace_alt");
  static const wint_t keyReturn = UiKeyConfig::GetKeyCode("KEY_RETURN");

  p_IsHandled = true;
  if (IsCtrl(p_Key, 'G'))
  {
    m_IsSearch = false;
    p_Entry.pos = m_SearchStart;
    m_Echo = L"Quit";
  }
  else if (IsCtrl(p_Key, 'S') || IsCtrl(p_Key, 'R'))
  {
    const bool isForward = IsCtrl(p_Key, 'S');
    const bool isWrap = m_IsSearchFailed && (isForward == m_IsSearchForward);
    m_IsSearchForward = isForward;
    if (m_SearchText.empty())
    {
      m_SearchText = m_LastSearchText;
      UpdateSearch(p_Entry, p_Entry.pos);
    }
    else if (isWrap)
    {
      UpdateSearch(p_Entry, isForward ? 0 : (int)p_Entry.str.size());
    }
    else
    {
      // a forward match leaves the cursor at its end, a backward match at its start
      UpdateSearch(p_Entry, isForward ? p_Entry.pos : (p_Entry.pos - 1));
    }
  }
  else if ((p_Key == keyBackspace) || (p_Key == keyBackspaceAlt))
  {
    if (!m_SearchText.empty())
    {
      m_SearchText.pop_back();
    }

    p_Entry.pos = m_SearchStart;
    UpdateSearch(p_Entry, m_SearchStart);
  }
  else if (StrUtil::IsValidTextKey(p_Key) && !UiKeyConfig::IsFunctionKey(p_Key))
  {
    // extend the current match
    const int length = m_SearchText.size();
    m_SearchText += (wchar_t)p_Key;
    UpdateSearch(p_Entry, (m_IsSearchForward && !m_IsSearchFailed) ? (p_Entry.pos - length) : p_Entry.pos);
  }
  else
  {
    m_IsSearch = false;
    if (m_SearchStart != p_Entry.pos)
    {
      TextEdit::Buffer& buffer = m_Buffers[p_Entry.id];
      if (!buffer.markActive) buffer.mark = m_SearchStart;
    }

    p_IsHandled = (p_Key == keyReturn);
  }

  if (!m_SearchText.empty())
  {
    m_LastSearchText = m_SearchText;
  }

  return ActionNone;
}

bool UiEmacsKeys::HandleArgKey(wint_t p_Key)
{
  auto metaDigit = m_MetaDigits.find(p_Key);
  int digit = -1;
  if (metaDigit != m_MetaDigits.end())
  {
    digit = metaDigit->second;
  }
  else if (m_HasArg && (p_Key >= '0') && (p_Key <= '9'))
  {
    digit = p_Key - '0';
  }

  if (IsCtrl(p_Key, 'U'))
  {
    m_Arg = std::min(m_Arg * 4, s_MaxArg);
  }
  else if (digit >= 0)
  {
    m_Arg = std::min((m_HasArgDigits ? (m_Arg * 10) : 0) + digit, s_MaxArg);
    m_HasArgDigits = true;
  }
  else if ((p_Key == m_KeyMetaMinus) || (m_HasArg && !m_HasArgDigits && (p_Key == '-')))
  {
    m_IsArgNegative = !m_IsArgNegative;
    m_Arg = 1;
  }
  else
  {
    return false;
  }

  m_HasArg = true;
  m_Echo = L"Arg: " + std::to_wstring(m_IsArgNegative ? -m_Arg : m_Arg);
  return true;
}

UiEmacsKeys::Action UiEmacsKeys::RunCommand(Entry& p_Entry, TextEdit::Command p_Command, int p_Arg, bool p_HasArg)
{
  const std::wstring before = p_Entry.str;
  m_Echo = m_TextEdit.Run(m_Buffers[p_Entry.id], p_Entry.str, p_Entry.pos, p_Command, p_Arg, p_HasArg);
  return (before != p_Entry.str) ? ActionTextChanged : ActionNone;
}

void UiEmacsKeys::UpdateSearch(Entry& p_Entry, int p_Pos)
{
  m_IsSearchFailed = false;
  if (!m_SearchText.empty())
  {
    const int match = TextEdit::Search(p_Entry.str, m_SearchText, p_Pos, m_IsSearchForward);
    m_IsSearchFailed = (match < 0);
    if (!m_IsSearchFailed)
    {
      p_Entry.pos = m_IsSearchForward ? (match + (int)m_SearchText.size()) : match;
    }
  }

  m_Echo = std::wstring(m_IsSearchFailed ? L"Failing " : L"") + L"I-search" +
    (m_IsSearchForward ? L"" : L" backward") + L": " + m_SearchText;
}

const std::wstring& UiEmacsKeys::GetEcho() const
{
  return m_Echo;
}

int UiEmacsKeys::GetActiveMark(const std::string& p_Id) const
{
  auto it = m_Buffers.find(p_Id);
  return ((it != m_Buffers.end()) && it->second.markActive) ? it->second.mark : -1;
}
