// termkey.h
//
// Copyright (c) 2026 Kristofer Berggren
// All rights reserved.
//
// nchat is distributed under the MIT license, see LICENSE for details.

#pragma once

#include <string>

// Decoding of key presses reported as escape sequences, independent of curses. Keys
// with ctrl / alt are resolved to the character of the same key on a US keyboard, so
// that key bindings work regardless of the active keyboard layout.
class TermKey
{
public:
  enum Modifier
  {
    ModShift = (1 << 0),
    ModAlt = (1 << 1),
    ModCtrl = (1 << 2),
  };

  // Parses the parameters and final character of a CSI sequence: kitty keyboard protocol
  // (CSI u), xterm modifyOtherKeys (CSI 27 ; mod ; key ~) and modified function keys.
  // Returns the sequence a terminal without these protocols sends for the key, or an
  // empty string if there is none.
  static std::string FromCsi(const std::string& p_Params, char p_Final);

  // Same as FromCsi, for a character received after an escape character.
  static std::string FromMeta(wchar_t p_Char);

  // Strips modifiers from a function key sequence, e.g. "\033[1;5D" to "\033[D".
  static std::string StripModifiers(const std::string& p_Sequence);

  // Returns the US keyboard character for a character of a non-Latin layout, other
  // characters are returned as is.
  static wchar_t ToLatin(wchar_t p_Char);

  // Layout to prefer when a character is on different keys in different layouts, named
  // as in XKB, for example "bg" or "ru(phonetic)".
  static bool SetLayout(const std::string& p_Name);
};
