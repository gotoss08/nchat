// test005.cpp - key sequence decoding and Emacs-style text editing
//
// Copyright (c) 2026 Kristofer Berggren
// All rights reserved.
//
// nchat is distributed under the MIT license, see LICENSE for details.

#include <clocale>
#include <iostream>
#include <string>

#include "termkey.h"
#include "termutil.h"
#include "textedit.h"

#include "unittest.h"

static void ExpectKey(const std::string& p_Params, char p_Final, const std::string& p_Expected)
{
  unittest::ExpectEqual(std::string, TermKey::FromCsi(p_Params, p_Final), p_Expected);
}

static void TestKittyKeys()
{
  ExpectKey("99;5", 'u', "\x03");
  ExpectKey("1089::99;5", 'u', "\x03");              // ru, ctrl-c
  ExpectKey("1089::99;197", 'u', "\x03");            // with caps lock and num lock
  ExpectKey("1082::114;3", 'u', "\033r");            // ru, alt-r
  ExpectKey("1073:1041:44;4", 'u', "\033<");         // ru, alt-shift-,
  ExpectKey("46:44:47;5", 'u', "\x1f");              // ru, ctrl-/
  ExpectKey("233::50;3", 'u', "\0332");              // fr, alt-2
  ExpectKey("44:60;4", 'u', "\033<");
  ExpectKey("45:95;6", 'u', "\x1f");
  ExpectKey("32;5", 'u', std::string(1, '\0'));
  ExpectKey("27", 'u', "\033");
  ExpectKey("13;2", 'u', "\r");
  ExpectKey("9;2", 'u', "\033[Z");
  ExpectKey("127;3", 'u', "\033\177");
  ExpectKey("127;5", 'u', "\033\177");
  ExpectKey("57414", 'u', "\r");
  ExpectKey("57419;129", 'u', "\033[A");
  ExpectKey("99;9", 'u', "");                        // super is for the window manager
  ExpectKey("49;5", 'u', "");
}

static void TestOtherKeys()
{
  ExpectKey("27;5;1089", '~', "\x03");               // modifyOtherKeys, ru ctrl-c
  ExpectKey("27;4;1041", '~', "\033<");
  ExpectKey("1;129", 'D', "\033[D");                 // left with num lock
  ExpectKey("1;133", 'D', "\033[1;5D");
  ExpectKey("3;131", '~', "\033[3;3~");
  unittest::ExpectEqual(std::string, TermKey::StripModifiers("\033[1;5D"), "\033[D");
  unittest::ExpectEqual(std::string, TermKey::StripModifiers("\033[3;5~"), "\033[3~");
}

static void TestLayouts()
{
  unittest::ExpectEqual(std::string, TermKey::FromMeta(L'к'), "\033r");
  unittest::ExpectEqual(std::string, TermKey::FromMeta(L'Б'), "\033<");
  unittest::ExpectEqual(std::string, TermKey::FromMeta(L'і'), "\033s"); // ua
  unittest::ExpectEqual(std::string, TermKey::FromMeta(L'ρ'), "\033r"); // gr
  unittest::ExpectEqual(std::string, TermKey::FromMeta(L'ר'), "\033r"); // il
  unittest::ExpectEqual(std::string, TermKey::FromMeta(L'ق'), "\033r"); // ara
  unittest::ExpectEqual(std::string, TermKey::FromMeta(L'x'), "\033x");

  unittest::ExpectTrue(TermKey::SetLayout("bg"));
  unittest::ExpectEqual(std::string, TermKey::FromMeta(L'и'), "\033r");
  unittest::ExpectFalse(TermKey::SetLayout("nosuch"));
  unittest::ExpectEqual(std::string, TermKey::FromMeta(L'и'), "\033b");
}

static void TestFeatures()
{
  const TermUtil::Features all = TermUtil::FeaturesFromProbe("\033P>|ghostty 1.4\033\\\033[?0u\033[?2026;2$y\033[1;3R");
  unittest::ExpectTrue(all.kittyKeyboard);
  unittest::ExpectTrue(all.synchronizedOutput);

  const TermUtil::Features none = TermUtil::FeaturesFromProbe("\033[?2026;0$y\033[1;3R");
  unittest::ExpectFalse(none.kittyKeyboard);
  unittest::ExpectFalse(none.synchronizedOutput);
  unittest::ExpectFalse(none.images);

  const std::string graphics = "\033_Gi=1;OK\033\\";
  unittest::ExpectTrue(TermUtil::FeaturesFromProbe("\033P>|ghostty 1.4\033\\" + graphics).images);
  unittest::ExpectFalse(TermUtil::FeaturesFromProbe("\033P>|WezTerm 2026\033\\" + graphics).images);
}

class Editor
{
public:
  Editor(const std::wstring& p_Str, int p_Pos)
    : str(p_Str)
    , pos(p_Pos)
    , m_Edit([this]() { return clipboard; }, [this](const std::wstring& p_Text) { clipboard = p_Text; })
  {
  }

  void Run(TextEdit::Command p_Command)
  {
    m_Edit.Run(m_Buffer, str, pos, p_Command);
  }

  void Run(TextEdit::Command p_Command, int p_Arg)
  {
    m_Edit.Run(m_Buffer, str, pos, p_Command, p_Arg, true);
  }

  void Type(const std::wstring& p_Text)
  {
    for (wchar_t ch : p_Text)
    {
      m_Edit.Insert(m_Buffer, str, pos, std::wstring(1, ch));
    }
  }

  void Expect(const std::wstring& p_Str, int p_Pos)
  {
    unittest::ExpectEqual(std::wstring, str, p_Str);
    unittest::ExpectEqual(int, pos, p_Pos);
  }

  std::wstring str;
  int pos;
  std::wstring clipboard;

private:
  TextEdit m_Edit;
  TextEdit::Buffer m_Buffer;
};

static void TestMove()
{
  Editor e(L"привет, мир\nabc", 0);
  e.Run(TextEdit::ForwardWord);
  e.Expect(e.str, 6);
  e.Run(TextEdit::ForwardWord);
  e.Expect(e.str, 11);
  e.Run(TextEdit::BackwardWord);
  e.Expect(e.str, 8);
  e.Run(TextEdit::EndOfLine);
  e.Expect(e.str, 11);
  e.Run(TextEdit::BeginningOfLine);
  e.Expect(e.str, 0);
  e.Run(TextEdit::ForwardChar, 4);
  e.Expect(e.str, 4);
  e.Run(TextEdit::ForwardChar, -3);
  e.Expect(e.str, 1);
  e.Run(TextEdit::EndOfBuffer);
  e.Expect(e.str, 15);
  e.Run(TextEdit::ForwardChar);
  e.Expect(e.str, 15);
}

static void TestKillYank()
{
  Editor e(L"one\ntwo\nthree", 0);
  e.Run(TextEdit::KillLine);
  e.Expect(L"\ntwo\nthree", 0);
  e.Run(TextEdit::KillLine);
  e.Run(TextEdit::KillLine);
  e.Expect(L"\nthree", 0);
  unittest::ExpectEqual(std::wstring, e.clipboard, L"one\ntwo");
  e.Run(TextEdit::Yank);
  e.Expect(L"one\ntwo\nthree", 7);

  // backward kills are prepended, a move starts a new kill
  e.Run(TextEdit::EndOfBuffer);
  e.Run(TextEdit::BackwardKillWord);
  e.Run(TextEdit::BackwardKillWord);
  e.Expect(L"one\n", 4);
  unittest::ExpectEqual(std::wstring, e.clipboard, L"two\nthree");
  e.Run(TextEdit::Yank);
  e.Run(TextEdit::YankPop);
  e.Expect(L"one\none\ntwo", 11);

  // text copied in another program
  e.clipboard = L"!";
  e.Run(TextEdit::Yank);
  e.Expect(L"one\none\ntwo!", 12);

  Editor k(L"a\nb\nc", 0);
  k.Run(TextEdit::KillLine, 2);
  k.Expect(L"c", 0);
}

static void TestRegion()
{
  Editor e(L"hello world", 0);
  e.Run(TextEdit::SetMark);
  e.Run(TextEdit::ForwardWord);
  e.Run(TextEdit::CopyRegion);
  e.Expect(L"hello world", 5);
  unittest::ExpectEqual(std::wstring, e.clipboard, L"hello");
  e.Run(TextEdit::ExchangePointAndMark);
  e.Expect(L"hello world", 0);
  e.Run(TextEdit::KillRegion);
  e.Expect(L" world", 0);
  e.Run(TextEdit::MarkWholeBuffer);
  e.Run(TextEdit::KillRegion);
  e.Expect(L"", 0);

  // no mark
  Editor n(L"abc", 1);
  n.Run(TextEdit::KillRegion);
  n.Expect(L"abc", 1);
}

static void TestUndo()
{
  Editor e(L"", 0);
  e.Type(L"abc");
  e.Run(TextEdit::BackwardKillWord);
  e.Expect(L"", 0);
  e.Run(TextEdit::Undo);
  e.Expect(L"abc", 3);
  e.Run(TextEdit::Undo);
  e.Expect(L"", 0);

  // undo after another command redoes
  e.Run(TextEdit::KeyboardQuit);
  e.Run(TextEdit::Undo);
  e.Expect(L"abc", 3);

  // changed outside, for example sent or cleared
  Editor c(L"", 0);
  c.Type(L"draft");
  c.str.clear();
  c.pos = 0;
  c.Run(TextEdit::Undo);
  c.Expect(L"draft", 5);
}

static void TestTransform()
{
  Editor e(L"ab cd", 1);
  e.Run(TextEdit::TransposeChars);
  e.Expect(L"ba cd", 2);
  e.Run(TextEdit::TransposeWords);
  e.Expect(L"cd ba", 5);
  e.Run(TextEdit::TransposeChars);
  e.Expect(L"cd ab", 5);
  e.Run(TextEdit::BeginningOfBuffer);
  e.Run(TextEdit::CapitalizeWord);
  e.Run(TextEdit::UpcaseWord);
  e.Expect(L"Cd AB", 5);

  Editor s(L"a", 0);
  s.Run(TextEdit::TransposeChars);
  s.Run(TextEdit::TransposeWords);
  s.Expect(L"a", 0);

  Editor r(L"", 0);
  r.Run(TextEdit::TransposeChars);
  r.Run(TextEdit::KillLine);
  r.Run(TextEdit::DeleteBackwardChar);
  r.Run(TextEdit::Undo);
  r.Expect(L"", 0);
}

static void TestSearch()
{
  unittest::ExpectEqual(int, TextEdit::Search(L"Мир и мир", L"мир", 0, true), 0);
  unittest::ExpectEqual(int, TextEdit::Search(L"мир и Мир", L"Мир", 0, true), 6);
  unittest::ExpectEqual(int, TextEdit::Search(L"мир и мир", L"мир", 5, false), 0);
  unittest::ExpectEqual(int, TextEdit::Search(L"abc", L"x", 0, true), -1);
  unittest::ExpectEqual(int, TextEdit::Search(L"abc", L"a", -1, false), -1);
}

int main()
{
  try
  {
    if (setlocale(LC_ALL, "C.UTF-8") == nullptr) setlocale(LC_ALL, "en_US.UTF-8");

    TestKittyKeys();
    TestOtherKeys();
    TestLayouts();
    TestFeatures();
    TestMove();
    TestKillYank();
    TestRegion();
    TestUndo();
    TestTransform();
    TestSearch();
  }
  catch (const std::exception& ex)
  {
    std::cerr << ex.what() << std::endl;
    return 1;
  }

  return 0;
}
