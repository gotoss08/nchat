// uientryview.cpp
//
// Copyright (c) 2019-2026 Kristofer Berggren
// All rights reserved.
//
// nchat is distributed under the MIT license, see LICENSE for details.

#include "uientryview.h"

#include <algorithm>

#include "termutil.h"
#include "strutil.h"
#include "uicolorconfig.h"
#include "uidrawutil.h"
#include "uimodel.h"

UiEntryView::UiEntryView(const UiViewParams& p_Params)
  : UiViewBase(p_Params)
{
}

void UiEntryView::Draw()
{
  if (!m_Enabled) return;

  if (!m_Dirty)
  {
    wmove(m_Win, m_CursY, m_CursX);
    wnoutrefresh(m_Win);
    return;
  }

  m_Dirty = false;

  curs_set(0);

  std::wstring input = m_Model->GetEntryStrLocked();
  const int inputPos = m_Model->GetEntryPosLocked();
  std::wstring line;
  std::vector<std::wstring> lines;
  int cx = 0;
  int cy = 0;
  lines = StrUtil::WordWrap(input, m_W, false, false, false, 2, inputPos, cy, cx);

  static int colorPair = UiColorConfig::GetColorPair("entry_color");
  static int attribute = UiColorConfig::GetAttribute("entry_attr");

  werase(m_Win);
  wbkgd(m_Win, attribute | colorPair | ' ');
  wattron(m_Win, attribute | colorPair);

  int yoffs = (cy < (m_H - 1)) ? 0 : (cy - (m_H - 1));

  std::pair<int, int> regionBegin(cy, cx);
  std::pair<int, int> regionEnd(cy, cx);
  const int mark = m_Model->GetEntryMarkLocked();
  if (mark >= 0)
  {
    std::pair<int, int>& end = (mark < inputPos) ? regionBegin : regionEnd;
    StrUtil::WordWrap(input, m_W, false, false, false, 2, mark, end.first, end.second);
  }

  auto GetRegion = [&](int p_Line, int p_Size)
  {
    if ((p_Line < regionBegin.first) || (p_Line > regionEnd.first)) return std::make_pair(p_Size, p_Size);

    const int begin = (p_Line == regionBegin.first) ? std::min(regionBegin.second, p_Size) : 0;
    const int end = (p_Line == regionEnd.first) ? std::min(regionEnd.second, p_Size) : p_Size;
    return std::make_pair(begin, end);
  };

  auto DrawText = [&](int p_Y, std::wstring p_Text)
  {
    p_Text.erase(std::remove(p_Text.begin(), p_Text.end(), EMOJI_PAD), p_Text.end());
    UiDrawUtil::AddWStr(m_Win, p_Y, getcurx(m_Win), p_Text);
  };

  for (int i = 0; i < m_H; ++i)
  {
    if ((i + yoffs) < (int)lines.size())
    {
      wmove(m_Win, i, 0);
      line = lines.at(i + yoffs).c_str();
      const std::pair<int, int> region = GetRegion(i + yoffs, line.size());
      DrawText(i, line.substr(0, region.first));
      wattron(m_Win, A_REVERSE);
      DrawText(i, line.substr(region.first, region.second - region.first));
      wattroff(m_Win, A_REVERSE);
      DrawText(i, line.substr(region.second));
    }
  }

  wattroff(m_Win, attribute | colorPair);

  m_CursX = cx;
  if (TermUtil::GetProfile().enabled && (cy < (int)lines.size()))
  {
    // cursor column is the display width of the text before it
    std::wstring prefix = lines.at(cy).substr(0, cx);
    prefix.erase(std::remove(prefix.begin(), prefix.end(), EMOJI_PAD), prefix.end());
    m_CursX = StrUtil::WStringWidth(prefix);
  }

  m_CursY = (cy - yoffs);

  wmove(m_Win, m_CursY, m_CursX);
  wnoutrefresh(m_Win);
}
