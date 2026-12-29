// uiimages.h
//
// Copyright (c) 2026 Kristofer Berggren
// All rights reserved.
//
// nchat is distributed under the MIT license, see LICENSE for details.

#pragma once

#include <string>

#include <ncurses.h>

// Images shown by the terminal. They are decoded in a separate thread, and only kept by
// the terminal, which is told to delete the ones not used recently.
class UiImages
{
public:
  static bool IsEnabled();
  static bool IsImageName(const std::string& p_Path);

  // Returns false if the file cannot be shown as an image
  static bool GetCells(const std::string& p_Path, int p_MaxCols, int p_MaxRows, int& p_Cols, int& p_Rows);

  // Draws one row of an image, empty until the image is loaded
  static void DrawRow(WINDOW* p_Win, int p_Y, const std::string& p_Path, int p_Cols, int p_Rows, int p_Row);

  // Plays an animated image once, when p_Id differs from the previous call. No image is
  // animated when p_Id is empty.
  static void SetAnimated(const std::string& p_Id, const std::string& p_Path, int p_Cols, int p_Rows);

  static bool HasLoaded();

  // Sends loaded images to the terminal, returns true if views showing images need to be redrawn
  static bool SendLoaded();

  // Deletes all images from the terminal, they are loaded again when needed
  static void Clear();
  static void Cleanup();
};
