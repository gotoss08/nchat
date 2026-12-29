// termutil.h
//
// Copyright (c) 2026 Kristofer Berggren
// All rights reserved.
//
// nchat is distributed under the MIT license, see LICENSE for details.

#pragma once

#include <string>

// Terminal-specific display width of emoji. The terminal is probed at startup, and the
// resulting profile decides both the widths (also given to ncurses through an own
// wcwidth) and how character clusters are drawn.
class TermUtil
{
public:
  struct Profile
  {
    bool enabled = false;     // false: plain wcwidth, as before
    int vs16Width = 1;        // width of an emoji-first base + VS16, e.g. heart
    bool clusters = false;    // terminal draws modifier / zwj sequences as one glyph
    int flagWidth = 2;        // width of a regional indicator pair, when clusters
    bool keycapStrip = false; // draw keycaps as their base character
    bool vs16Pad = false;     // pad VS16 emoji with a space (glyph wider than advance)
    bool strip = false;       // draw modifier / zwj sequences as their first emoji
    bool flagPad = false;     // pad flags with a space (Terminal.app)
    std::string terminal;     // xtversion reply or TERM_PROGRAM, for logging
  };

  struct Cluster
  {
    std::wstring chars; // code points to output
    int width = 0;      // display width, including pad
    bool cell = false;  // output as one curses cell (base + combining)
    bool pad = false;   // output a space after
  };

  // Optional terminal features. To add one: send its query in Probe() and parse the reply
  // there, then enable it in UiTerm (src/uiterm.cpp).
  struct Features
  {
    bool kittyKeyboard = false;      // kitty keyboard protocol
    bool synchronizedOutput = false; // mode 2026, frames are drawn at once
    bool images = false;             // kitty graphics protocol with Unicode placeholders
  };

  static void Probe(bool p_EmojiEnabled);
  static Features FeaturesFromProbe(const std::string& p_Reply); // for tests
  static const Features& GetFeatures();
  static void Disable();
  static void SetProfile(const Profile& p_Profile); // for tests
  static Profile ProfileFromProbe(int p_Heart, int p_Thumb, int p_Flag, int p_Keycap, const std::string& p_XtVersion,
                                  const std::string& p_Term, const std::string& p_TermProgram, bool p_AlacrittyEnv);
  static const Profile& GetProfile();
  static bool CanDrawFlags();
  static int CharWidth(wchar_t p_Wc);
  static Cluster GetCluster(const std::wstring& p_Str, size_t p_Pos, size_t p_End);
  static int StringWidth(const std::wstring& p_Str);

  static const size_t s_MaxCellChars = 5; // ncurses CCHARW_MAX default
};
