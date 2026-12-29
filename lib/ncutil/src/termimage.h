// termimage.h
//
// Copyright (c) 2026 Kristofer Berggren
// All rights reserved.
//
// nchat is distributed under the MIT license, see LICENSE for details.

#pragma once

#include <functional>
#include <string>

// Images for the kitty graphics protocol, displayed using Unicode placeholders: the
// terminal draws a part of the image in each cell holding a placeholder character, so
// that images are laid out, scrolled and covered like text.
class TermImage
{
public:
  struct Size
  {
    int width = 0;
    int height = 0;
  };

  // Whether the file name has the extension of a supported format
  static bool IsImageName(const std::string& p_Path);

  // Reads only the file header, returns false if the image cannot be displayed
  static bool GetPixelSize(const std::string& p_Path, Size& p_Size);

  // Returns number of cells for an image, keeping its aspect ratio and not enlarging it
  static Size FitCells(const Size& p_Pixels, const Size& p_CellPixels, const Size& p_MaxCells);

  // Returns sequence transferring the image, scaled down to the given cells, or an empty string on failure
  static std::string GetTransfer(const std::string& p_Path, int p_Id, const Size& p_Cells, const Size& p_CellPixels);
  static std::string GetDelete(int p_Id);

  static bool IsAnimated(const std::string& p_Path);

  // Called with the transfer sequence of a frame and its time from start, returns false to stop
  typedef std::function<bool(const std::string&, int)> FrameFunc;

  // Decodes an animation once, one frame at a time
  static void Play(const std::string& p_Path, int p_Id, const Size& p_Cells, const Size& p_CellPixels,
                   const FrameFunc& p_FrameFunc);

  // Returns the characters of a cell showing the given part of the image. Its foreground
  // color, as index in the 256-color palette, is the image id.
  static std::wstring GetPlaceholder(int p_Row, int p_Col);

  static const int s_MaxCells = 297; // limit for both rows and columns
};
