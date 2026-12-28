// textedit.h
//
// Copyright (c) 2026 Kristofer Berggren
// All rights reserved.
//
// nchat is distributed under the MIT license, see LICENSE for details.

#pragma once

#include <deque>
#include <functional>
#include <string>
#include <utility>

// Emacs-style text editing commands. The text and cursor position are owned by the
// caller, and may be changed by others between commands (such changes can be undone too).
class TextEdit
{
public:
  enum Command
  {
    ForwardChar,
    BackwardChar,
    ForwardWord,
    BackwardWord,
    BeginningOfLine,
    EndOfLine,
    BeginningOfBuffer,
    EndOfBuffer,
    DeleteChar,
    DeleteBackwardChar,
    KillLine,
    KillWord,
    BackwardKillWord,
    KillRegion,
    CopyRegion,
    Yank,
    YankPop,
    SetMark,
    ExchangePointAndMark,
    MarkWholeBuffer,
    TransposeChars,
    TransposeWords,
    UpcaseWord,
    DowncaseWord,
    CapitalizeWord,
    OpenLine,
    Undo,
    KeyboardQuit,
  };

  // Editing state for one text
  struct Buffer
  {
    typedef std::pair<std::wstring, int> State;

    int mark = -1;
    bool markActive = false;
    std::wstring text;
    int pos = 0;
    std::deque<State> undo;
    size_t undoIndex = 0;
  };

  typedef std::function<std::wstring()> GetClipboardFunc;
  typedef std::function<void(const std::wstring&)> SetClipboardFunc;

  TextEdit(const GetClipboardFunc& p_GetClipboard, const SetClipboardFunc& p_SetClipboard);

  // Returns a message for the user, if any
  std::wstring Run(Buffer& p_Buffer, std::wstring& p_Str, int& p_Pos, Command p_Command, int p_Arg = 1,
                   bool p_HasArg = false);
  void Insert(Buffer& p_Buffer, std::wstring& p_Str, int& p_Pos, const std::wstring& p_Text, int p_Count = 1);

  // To be called for commands handled elsewhere, ends sequences of kill, yank and undo
  void EndSequence();

  // Returns position of the match, or -1. Ignores case unless p_Text has uppercase characters.
  static int Search(const std::wstring& p_Str, const std::wstring& p_Text, int p_Pos, bool p_Forward);

private:
  enum Sequence
  {
    SequenceNone,
    SequenceInsert,
    SequenceKill,
    SequenceYank,
    SequenceUndo,
  };

  void Sync(Buffer& p_Buffer, const std::wstring& p_Str, int p_Pos);
  void PushUndo(Buffer& p_Buffer, const Buffer::State& p_State);
  void Replace(Buffer& p_Buffer, std::wstring& p_Str, int p_Begin, int p_End, const std::wstring& p_Text);
  void Kill(Buffer& p_Buffer, std::wstring& p_Str, int& p_Pos, int p_Begin, int p_End, bool p_Prepend);
  void PushKill(const std::wstring& p_Text);
  void FetchClipboard();
  std::wstring PerformUndo(Buffer& p_Buffer, std::wstring& p_Str, int& p_Pos);
  void PerformTransposeChars(Buffer& p_Buffer, std::wstring& p_Str, int& p_Pos);
  void PerformTransposeWords(Buffer& p_Buffer, std::wstring& p_Str, int& p_Pos);
  void PerformCaseWord(Buffer& p_Buffer, std::wstring& p_Str, int& p_Pos, Command p_Command, int p_Arg);

private:
  GetClipboardFunc m_GetClipboard;
  SetClipboardFunc m_SetClipboard;
  std::deque<std::wstring> m_KillRing;
  size_t m_YankIndex = 0;
  int m_YankBegin = 0;
  int m_InsertCount = 0;
  Sequence m_Sequence = SequenceNone;
  const Buffer* m_LastBuffer = nullptr;
};
