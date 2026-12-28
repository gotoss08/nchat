// uikeyinput.h
//
// Copyright (c) 2023-2026 Kristofer Berggren
// All rights reserved.
//
// nchat is distributed under the MIT license, see LICENSE for details.

#pragma once

#include <ncurses.h>

class UiKeyInput
{
public:
  // Key is set to 0 for input which is not a key press known to nchat
  static int GetWch(wint_t* p_Wch);
};
