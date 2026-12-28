// textedit.cpp
//
// Copyright (c) 2026 Kristofer Berggren
// All rights reserved.
//
// nchat is distributed under the MIT license, see LICENSE for details.

#include "textedit.h"

#include <algorithm>
#include <cstdlib>
#include <cwctype>

#include "strutil.h"

static const size_t s_MaxKillRing = 30;
static const size_t s_MaxUndo = 100;
static const int s_MaxInsertUndo = 20; // typed characters undone at once, as in Emacs

static bool IsWordChar(wchar_t p_Char)
{
  return iswalnum(p_Char);
}

static int WordEnd(const std::wstring& p_Str, int p_Pos)
{
  const int size = p_Str.size();
  while ((p_Pos < size) && !IsWordChar(p_Str[p_Pos])) ++p_Pos;
  while ((p_Pos < size) && IsWordChar(p_Str[p_Pos])) ++p_Pos;
  return p_Pos;
}

static int WordBegin(const std::wstring& p_Str, int p_Pos)
{
  while ((p_Pos > 0) && !IsWordChar(p_Str[p_Pos - 1])) --p_Pos;
  while ((p_Pos > 0) && IsWordChar(p_Str[p_Pos - 1])) --p_Pos;
  return p_Pos;
}

static int LineBegin(const std::wstring& p_Str, int p_Pos)
{
  if (p_Pos == 0) return 0;

  const size_t match = p_Str.rfind(L'\n', p_Pos - 1);
  return (match != std::wstring::npos) ? (match + 1) : 0;
}

static int LineEnd(const std::wstring& p_Str, int p_Pos)
{
  const size_t match = p_Str.find(L'\n', p_Pos);
  return (match != std::wstring::npos) ? match : p_Str.size();
}

typedef int (* MoveFunc)(const std::wstring&, int);

// Moves p_Count steps, backward for a negative count
static int Move(const std::wstring& p_Str, int p_Pos, int p_Count, MoveFunc p_Forward, MoveFunc p_Backward)
{
  MoveFunc func = (p_Count > 0) ? p_Forward : p_Backward;
  for (int i = std::abs(p_Count); i > 0; --i)
  {
    const int pos = func(p_Str, p_Pos);
    if (pos == p_Pos) break;

    p_Pos = pos;
  }

  return p_Pos;
}

static int MoveChars(const std::wstring& p_Str, int p_Pos, int p_Count)
{
  return Move(p_Str, p_Pos, p_Count, StrUtil::NextCursorPos, StrUtil::PrevCursorPos);
}

static int MoveWords(const std::wstring& p_Str, int p_Pos, int p_Count)
{
  return StrUtil::SnapCursorPos(p_Str, Move(p_Str, p_Pos, p_Count, WordEnd, WordBegin));
}

static int KillLineTarget(const std::wstring& p_Str, int p_Pos, int p_Arg, bool p_HasArg)
{
  const int size = p_Str.size();
  if (!p_HasArg)
  {
    const int end = LineEnd(p_Str, p_Pos);
    return (end == p_Pos) ? std::min(end + 1, size) : end;
  }

  int pos = p_Pos;
  if (p_Arg > 0)
  {
    for (int i = 0; (i < p_Arg) && (pos < size); ++i)
    {
      pos = std::min(LineEnd(p_Str, pos) + 1, size);
    }
  }
  else
  {
    pos = LineBegin(p_Str, pos);
    for (int i = 0; (i < -p_Arg) && (pos > 0); ++i)
    {
      pos = LineBegin(p_Str, pos - 1);
    }
  }

  return pos;
}

TextEdit::TextEdit(const GetClipboardFunc& p_GetClipboard, const SetClipboardFunc& p_SetClipboard)
  : m_GetClipboard(p_GetClipboard)
  , m_SetClipboard(p_SetClipboard)
{
}

std::wstring TextEdit::Run(Buffer& p_Buffer, std::wstring& p_Str, int& p_Pos, Command p_Command, int p_Arg,
                           bool p_HasArg)
{
  Sync(p_Buffer, p_Str, p_Pos);

  const int size = p_Str.size();
  const Sequence prevSequence = m_Sequence;
  Sequence sequence = SequenceNone;
  std::wstring message;

  switch (p_Command)
  {
    case ForwardChar:
      p_Pos = MoveChars(p_Str, p_Pos, p_Arg);
      break;

    case BackwardChar:
      p_Pos = MoveChars(p_Str, p_Pos, -p_Arg);
      break;

    case ForwardWord:
      p_Pos = MoveWords(p_Str, p_Pos, p_Arg);
      break;

    case BackwardWord:
      p_Pos = MoveWords(p_Str, p_Pos, -p_Arg);
      break;

    case BeginningOfLine:
      p_Pos = LineBegin(p_Str, p_Pos);
      break;

    case EndOfLine:
      p_Pos = LineEnd(p_Str, p_Pos);
      break;

    case BeginningOfBuffer:
    case EndOfBuffer:
      p_Buffer.mark = p_Pos;
      p_Pos = (p_Command == BeginningOfBuffer) ? 0 : size;
      break;

    case DeleteChar:
    case DeleteBackwardChar:
      {
        const int target = MoveChars(p_Str, p_Pos, (p_Command == DeleteChar) ? p_Arg : -p_Arg);
        const int begin = std::min(p_Pos, target);
        Replace(p_Buffer, p_Str, begin, std::max(p_Pos, target), L"");
        p_Pos = begin;
      }
      break;

    case KillLine:
      {
        const int target = KillLineTarget(p_Str, p_Pos, p_Arg, p_HasArg);
        Kill(p_Buffer, p_Str, p_Pos, std::min(p_Pos, target), std::max(p_Pos, target), (target < p_Pos));
        sequence = SequenceKill;
      }
      break;

    case KillWord:
    case BackwardKillWord:
      {
        const int target = MoveWords(p_Str, p_Pos, (p_Command == KillWord) ? p_Arg : -p_Arg);
        Kill(p_Buffer, p_Str, p_Pos, std::min(p_Pos, target), std::max(p_Pos, target), (target < p_Pos));
        sequence = SequenceKill;
      }
      break;

    case KillRegion:
    case CopyRegion:
      if (p_Buffer.mark < 0)
      {
        message = L"The mark is not set now";
      }
      else if (p_Command == KillRegion)
      {
        Kill(p_Buffer, p_Str, p_Pos, std::min(p_Pos, p_Buffer.mark), std::max(p_Pos, p_Buffer.mark),
             (p_Buffer.mark < p_Pos));
        sequence = SequenceKill;
      }
      else
      {
        const int begin = std::min(p_Pos, p_Buffer.mark);
        PushKill(p_Str.substr(begin, std::max(p_Pos, p_Buffer.mark) - begin));
        p_Buffer.markActive = false;
      }
      break;

    case Yank:
      FetchClipboard();
      if (m_KillRing.empty())
      {
        message = L"Kill ring is empty";
      }
      else
      {
        m_YankIndex = 0;
        m_YankBegin = p_Pos;
        Replace(p_Buffer, p_Str, p_Pos, p_Pos, m_KillRing.front());
        p_Buffer.mark = m_YankBegin;
        p_Pos += m_KillRing.front().size();
        sequence = SequenceYank;
      }
      break;

    case YankPop:
      if (prevSequence != SequenceYank)
      {
        message = L"Previous command was not a yank";
      }
      else
      {
        m_YankIndex = (m_YankIndex + 1) % m_KillRing.size();
        const std::wstring& text = m_KillRing[m_YankIndex];
        Replace(p_Buffer, p_Str, m_YankBegin, p_Pos, text);
        p_Buffer.mark = m_YankBegin;
        p_Pos = m_YankBegin + text.size();
        sequence = SequenceYank;
      }
      break;

    case SetMark:
      p_Buffer.markActive = !(p_Buffer.markActive && (p_Buffer.mark == p_Pos));
      p_Buffer.mark = p_Pos;
      message = p_Buffer.markActive ? L"Mark set" : L"Mark deactivated";
      break;

    case ExchangePointAndMark:
      if (p_Buffer.mark < 0)
      {
        message = L"No mark set in this buffer";
      }
      else
      {
        std::swap(p_Pos, p_Buffer.mark);
        p_Buffer.markActive = true;
      }
      break;

    case MarkWholeBuffer:
      p_Buffer.mark = size;
      p_Buffer.markActive = true;
      p_Pos = 0;
      break;

    case TransposeChars:
      PerformTransposeChars(p_Buffer, p_Str, p_Pos);
      break;

    case TransposeWords:
      PerformTransposeWords(p_Buffer, p_Str, p_Pos);
      break;

    case UpcaseWord:
    case DowncaseWord:
    case CapitalizeWord:
      PerformCaseWord(p_Buffer, p_Str, p_Pos, p_Command, p_Arg);
      break;

    case OpenLine:
      Replace(p_Buffer, p_Str, p_Pos, p_Pos, std::wstring(std::max(p_Arg, 0), L'\n'));
      break;

    case Undo:
      message = PerformUndo(p_Buffer, p_Str, p_Pos);
      sequence = SequenceUndo;
      break;

    case KeyboardQuit:
      p_Buffer.markActive = false;
      message = L"Quit";
      break;

    default:
      break;
  }

  m_Sequence = sequence;
  p_Buffer.text = p_Str;
  p_Buffer.pos = p_Pos;
  return message;
}

void TextEdit::Insert(Buffer& p_Buffer, std::wstring& p_Str, int& p_Pos, const std::wstring& p_Text, int p_Count)
{
  Sync(p_Buffer, p_Str, p_Pos);

  std::wstring text;
  for (int i = 0; i < p_Count; ++i)
  {
    text += p_Text;
  }

  if ((m_Sequence == SequenceInsert) && (m_InsertCount < s_MaxInsertUndo))
  {
    // part of the previous undo step
    if (p_Buffer.mark > p_Pos) p_Buffer.mark += text.size();
    p_Buffer.markActive = false;
    p_Str.insert(p_Pos, text);
    ++m_InsertCount;
  }
  else
  {
    Replace(p_Buffer, p_Str, p_Pos, p_Pos, text);
    m_InsertCount = 1;
  }

  p_Pos += text.size();
  m_Sequence = SequenceInsert;
  p_Buffer.text = p_Str;
  p_Buffer.pos = p_Pos;
}

void TextEdit::EndSequence()
{
  m_Sequence = SequenceNone;
}

int TextEdit::Search(const std::wstring& p_Str, const std::wstring& p_Text, int p_Pos, bool p_Forward)
{
  std::wstring str = p_Str;
  if (std::none_of(p_Text.begin(), p_Text.end(), [](wchar_t p_Char) { return iswupper(p_Char); }))
  {
    std::transform(str.begin(), str.end(), str.begin(), towlower);
  }

  if (p_Pos < 0) return -1;

  const size_t match = p_Forward ? str.find(p_Text, p_Pos) : str.rfind(p_Text, p_Pos);
  return (match != std::wstring::npos) ? (int)match : -1;
}

void TextEdit::Sync(Buffer& p_Buffer, const std::wstring& p_Str, int p_Pos)
{
  if (m_LastBuffer != &p_Buffer)
  {
    m_LastBuffer = &p_Buffer;
    EndSequence();
  }

  if (p_Buffer.text != p_Str)
  {
    PushUndo(p_Buffer, std::make_pair(p_Buffer.text, p_Buffer.pos));
    p_Buffer.mark = std::min(p_Buffer.mark, (int)p_Str.size());
    p_Buffer.markActive = false;
    EndSequence();
  }
  else if (p_Buffer.pos != p_Pos)
  {
    EndSequence();
  }

  p_Buffer.pos = p_Pos;
}

void TextEdit::PushUndo(Buffer& p_Buffer, const Buffer::State& p_State)
{
  p_Buffer.undo.push_back(p_State);
  if (p_Buffer.undo.size() > s_MaxUndo)
  {
    p_Buffer.undo.pop_front();
    if (p_Buffer.undoIndex > 0) --p_Buffer.undoIndex;
  }
}

void TextEdit::Replace(Buffer& p_Buffer, std::wstring& p_Str, int p_Begin, int p_End, const std::wstring& p_Text)
{
  if ((p_Begin == p_End) && p_Text.empty()) return;

  PushUndo(p_Buffer, std::make_pair(p_Str, p_Buffer.pos));
  p_Str.replace(p_Begin, p_End - p_Begin, p_Text);

  if (p_Buffer.mark >= p_End)
  {
    // text inserted at the mark goes after it
    const bool isAtMark = (p_Begin == p_End) && (p_Buffer.mark == p_Begin);
    p_Buffer.mark += isAtMark ? 0 : ((int)p_Text.size() - (p_End - p_Begin));
  }
  else if (p_Buffer.mark > p_Begin)
  {
    p_Buffer.mark = p_Begin;
  }

  p_Buffer.markActive = false;
}

void TextEdit::Kill(Buffer& p_Buffer, std::wstring& p_Str, int& p_Pos, int p_Begin, int p_End, bool p_Prepend)
{
  if (p_Begin == p_End) return;

  const std::wstring text = p_Str.substr(p_Begin, p_End - p_Begin);
  if ((m_Sequence == SequenceKill) && !m_KillRing.empty())
  {
    std::wstring& front = m_KillRing.front();
    front = p_Prepend ? (text + front) : (front + text);
    m_SetClipboard(front);
  }
  else
  {
    PushKill(text);
  }

  Replace(p_Buffer, p_Str, p_Begin, p_End, L"");
  p_Pos = p_Begin;
}

void TextEdit::PushKill(const std::wstring& p_Text)
{
  if (p_Text.empty()) return;

  m_KillRing.push_front(p_Text);
  if (m_KillRing.size() > s_MaxKillRing)
  {
    m_KillRing.pop_back();
  }

  m_SetClipboard(p_Text);
}

void TextEdit::FetchClipboard()
{
  const std::wstring text = m_GetClipboard();
  if (!text.empty() && (m_KillRing.empty() || (m_KillRing.front() != text)))
  {
    m_KillRing.push_front(text);
    if (m_KillRing.size() > s_MaxKillRing)
    {
      m_KillRing.pop_back();
    }
  }
}

// An undo is recorded as a change too, so undoing after another command redoes
std::wstring TextEdit::PerformUndo(Buffer& p_Buffer, std::wstring& p_Str, int& p_Pos)
{
  if (m_Sequence != SequenceUndo)
  {
    p_Buffer.undoIndex = p_Buffer.undo.size();
  }

  if (p_Buffer.undoIndex == 0) return L"No further undo information";

  const Buffer::State state = p_Buffer.undo[--p_Buffer.undoIndex];
  PushUndo(p_Buffer, std::make_pair(p_Str, p_Pos));
  p_Str = state.first;
  p_Pos = std::min(state.second, (int)p_Str.size());
  p_Buffer.mark = std::min(p_Buffer.mark, (int)p_Str.size());
  p_Buffer.markActive = false;
  return L"Undo";
}

void TextEdit::PerformTransposeChars(Buffer& p_Buffer, std::wstring& p_Str, int& p_Pos)
{
  const int middle = (LineEnd(p_Str, p_Pos) == p_Pos) ? StrUtil::PrevCursorPos(p_Str, p_Pos) : p_Pos;
  const int begin = StrUtil::PrevCursorPos(p_Str, middle);
  const int end = StrUtil::NextCursorPos(p_Str, middle);
  if ((begin == middle) || (middle == end) || (p_Str[begin] == L'\n')) return;

  Replace(p_Buffer, p_Str, begin, end, p_Str.substr(middle, end - middle) + p_Str.substr(begin, middle - begin));
  p_Pos = end;
}

void TextEdit::PerformTransposeWords(Buffer& p_Buffer, std::wstring& p_Str, int& p_Pos)
{
  const int begin1 = WordBegin(p_Str, p_Pos);
  const int end1 = WordEnd(p_Str, begin1);
  const int end2 = WordEnd(p_Str, end1);
  const int begin2 = WordBegin(p_Str, end2);
  if (begin2 < end1) return;

  Replace(p_Buffer, p_Str, begin1, end2,
          p_Str.substr(begin2, end2 - begin2) + p_Str.substr(end1, begin2 - end1) + p_Str.substr(begin1, end1 - begin1));
  p_Pos = end2;
}

void TextEdit::PerformCaseWord(Buffer& p_Buffer, std::wstring& p_Str, int& p_Pos, Command p_Command, int p_Arg)
{
  const int target = Move(p_Str, p_Pos, p_Arg, WordEnd, WordBegin);
  const int begin = std::min(p_Pos, target);
  const int end = std::max(p_Pos, target);
  std::wstring text = p_Str.substr(begin, end - begin);
  bool isInWord = false;
  for (wchar_t& ch : text)
  {
    const bool isUpper = (p_Command == UpcaseWord) || ((p_Command == CapitalizeWord) && !isInWord);
    isInWord = IsWordChar(ch);
    ch = isUpper ? towupper(ch) : towlower(ch);
  }

  Replace(p_Buffer, p_Str, begin, end, text);
  p_Pos = end;
}
