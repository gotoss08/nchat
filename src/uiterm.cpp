// uiterm.cpp
//
// Copyright (c) 2026 Kristofer Berggren
// All rights reserved.
//
// nchat is distributed under the MIT license, see LICENSE for details.

#include "uiterm.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "termutil.h"
#include "uiconfig.h"

struct TermMode
{
  const char* enable;
  const char* restore;
};

static std::vector<TermMode> GetModes()
{
  std::vector<TermMode> modes =
  {
    // focus in/out events
    { "\033[?1004h", "\033[?1004l" },

    // xterm meta/alt sends escape, so that alt-key combinations are sent esc-prefixed
    // (ignored by terminals not supporting it)
    { "\033[?1036;1039s\033[?1036;1039h", "\033[?1036;1039r" },
  };

  if (UiConfig::GetBool("keyboard_protocol"))
  {
    const std::string term = (getenv("TERM") != nullptr) ? getenv("TERM") : "";
    if (TermUtil::GetFeatures().kittyKeyboard)
    {
      // disambiguate escape codes (1) and report alternate keys (4)
      modes.push_back({ "\033[>5u", "\033[<u" });
    }
    else if (term.rfind("linux", 0) != 0)
    {
      // xterm modifyOtherKeys, only for keys lacking a well-defined sequence
      modes.push_back({ "\033[>4;1m", "\033[>4m" });
    }
  }

  return modes;
}

static const std::vector<TermMode>& Modes()
{
  static const std::vector<TermMode> modes = GetModes();
  return modes;
}

void UiTerm::EnableModes()
{
  for (const TermMode& mode : Modes())
  {
    fputs(mode.enable, stdout);
  }

  fflush(stdout);
}

void UiTerm::RestoreModes()
{
  for (auto mode = Modes().rbegin(); mode != Modes().rend(); ++mode)
  {
    fputs(mode->restore, stdout);
  }

  fflush(stdout);
}

void UiTerm::BeginFrame()
{
  if (!TermUtil::GetFeatures().synchronizedOutput) return;

  fputs("\033[?2026h", stdout);
  fflush(stdout);
}

void UiTerm::EndFrame()
{
  if (!TermUtil::GetFeatures().synchronizedOutput) return;

  fputs("\033[?2026l", stdout);
  fflush(stdout);
}
