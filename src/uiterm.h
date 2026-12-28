// uiterm.h
//
// Copyright (c) 2026 Kristofer Berggren
// All rights reserved.
//
// nchat is distributed under the MIT license, see LICENSE for details.

#pragma once

// Terminal modes and output outside of curses. All modes are enabled and restored here,
// and all output curses is not aware of belongs between BeginFrame() and EndFrame().
class UiTerm
{
public:
  // To be called with curses active, as some modes are kept per screen by the terminal
  static void EnableModes();
  static void RestoreModes();

  static void BeginFrame();
  static void EndFrame();
};
