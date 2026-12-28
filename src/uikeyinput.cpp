// uikeyinput.cpp
//
// Copyright (c) 2023-2026 Kristofer Berggren
// All rights reserved.
//
// nchat is distributed under the MIT license, see LICENSE for details.

#include "uikeyinput.h"

#include <algorithm>
#include <string>

#include <poll.h>
#include <unistd.h>

#include <ncurses.h>

#include "termkey.h"
#include "timeutil.h"
#include "uikeyconfig.h"

static const wint_t s_Escape = 27;
static const int64_t s_EscapePrefixMs = 1000;

static int64_t s_EscapeTime = 0;

// Next character of an escape sequence, which may arrive split
static int GetSequenceWch(wint_t* p_Wch)
{
  int rv = get_wch(p_Wch);
  if (rv == ERR)
  {
    struct pollfd pfd = { STDIN_FILENO, POLLIN, 0 };
    if (poll(&pfd, 1, 20) > 0)
    {
      rv = get_wch(p_Wch);
    }
  }

  return rv;
}

static wint_t KeyFromSequence(const std::string& p_Sequence)
{
  if (p_Sequence.empty()) return 0;

  if (p_Sequence == "\r") return UiKeyConfig::GetKeyCode("KEY_RETURN");

  if (p_Sequence[0] == '\0') return UiKeyConfig::GetKeyCode("KEY_CTRL@");

  if (p_Sequence[0] != '\033')
  {
    wchar_t wch = 0;
    mbstate_t state = mbstate_t();
    const size_t len = mbrtowc(&wch, p_Sequence.c_str(), p_Sequence.size(), &state);
    return (len <= p_Sequence.size()) ? wch : 0;
  }

  if (p_Sequence.size() == 1)
  {
    // a separate escape key press may be used instead of alt
    s_EscapeTime = TimeUtil::GetCurrentTimeMSec();
    return 0;
  }

  const int key = UiKeyConfig::GetSequenceKeyCode(p_Sequence);
  if (key > 0) return key;

  const std::string plain = TermKey::StripModifiers(p_Sequence);
  return std::max(UiKeyConfig::GetSequenceKeyCode(plain), 0);
}

static wint_t ReadCsi()
{
  std::string params;
  wint_t wch = 0;
  while (GetSequenceWch(&wch) == OK)
  {
    if ((wch >= 0x40) && (wch <= 0x7e)) return KeyFromSequence(TermKey::FromCsi(params, (char)wch));

    if ((wch < 0x20) || (wch > 0x7e)) break;

    params += (char)wch;
  }

  return 0;
}

// Terminal replies (OSC, DCS, APC), of which none are currently expected here
static void SkipString()
{
  wint_t wch = 0;
  while ((GetSequenceWch(&wch) == OK) && (wch != 7))
  {
    if (wch == s_Escape)
    {
      GetSequenceWch(&wch);
      return;
    }
  }
}

static wint_t ReadEscape()
{
  wint_t wch = 0;
  const int rv = GetSequenceWch(&wch);
  if (rv == ERR) return 0; // curses has already waited for a key to combine it with

  if (rv == KEY_CODE_YES) return UiKeyConfig::GetOffsettedKeyCode(wch, true);

  if (wch == '[') return ReadCsi();

  if ((wch == ']') || (wch == 'P') || (wch == '_'))
  {
    wint_t next = 0;
    if (GetSequenceWch(&next) == OK)
    {
      unget_wch(next);
      SkipString();
      return 0;
    }
  }

  return KeyFromSequence(TermKey::FromMeta(wch));
}

int UiKeyInput::GetWch(wint_t* p_Wch)
{
  const int rv = get_wch(p_Wch);
  if (rv == ERR) return ERR;

  const bool isEscapePrefixed =
    (s_EscapeTime != 0) && ((TimeUtil::GetCurrentTimeMSec() - s_EscapeTime) < s_EscapePrefixMs);
  if (rv == KEY_CODE_YES)
  {
    *p_Wch = UiKeyConfig::GetOffsettedKeyCode(*p_Wch, true);
  }
  else if (*p_Wch == s_Escape)
  {
    s_EscapeTime = 0;
    *p_Wch = ReadEscape();
    return rv;
  }
  else if (isEscapePrefixed)
  {
    *p_Wch = KeyFromSequence(TermKey::FromMeta(*p_Wch));
  }
  else if (*p_Wch == 0)
  {
    *p_Wch = KeyFromSequence(std::string(1, '\0'));
  }

  s_EscapeTime = 0;
  return rv;
}
