// test006.cpp - images for the kitty graphics protocol
//
// Copyright (c) 2026 Kristofer Berggren
// All rights reserved.
//
// nchat is distributed under the MIT license, see LICENSE for details.

#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>

#include "termimage.h"

#include "unittest.h"

static TermImage::Size MakeSize(int p_Width, int p_Height)
{
  TermImage::Size size;
  size.width = p_Width;
  size.height = p_Height;
  return size;
}

static void ExpectFit(const TermImage::Size& p_Pixels, int p_Cols, int p_Rows)
{
  const TermImage::Size cells = TermImage::FitCells(p_Pixels, MakeSize(10, 20), MakeSize(80, 15));
  unittest::ExpectEqual(int, cells.width, p_Cols);
  unittest::ExpectEqual(int, cells.height, p_Rows);
}

static void TestFitCells()
{
  ExpectFit(MakeSize(100, 100), 10, 5);     // not enlarged
  ExpectFit(MakeSize(3000, 3000), 30, 15);  // limited by height
  ExpectFit(MakeSize(8000, 1000), 80, 5);   // limited by width
  ExpectFit(MakeSize(1, 1), 1, 1);
  ExpectFit(MakeSize(10000, 1), 80, 1);
  ExpectFit(MakeSize(1, 10000), 1, 15);
}

static void TestPlaceholder()
{
  unittest::ExpectEqual(std::wstring, TermImage::GetPlaceholder(0, 1), std::wstring({ 0x10EEEE, 0x0305, 0x030D }));
}

static void TestInvalidFiles()
{
  const std::string path = "test006.tmp";
  const std::string jpegStart("\xff\xd8\xff\xe0\x00\x10JFIF", 10);
  const std::string pngHuge("\x89PNG\r\n\x1a\n\0\0\0\rIHDR\x7f\xff\xff\xff\x7f\xff\xff\xff\x08\x06\0\0\0", 29);
  const std::string pngTruncated("\x89PNG\r\n\x1a\n\0\0\0\rIHDR\0\0\0\x10\0\0\0\x10\x08\x06\0\0\0", 29);
  const std::string webpStart("RIFF\x10\0\0\0WEBPVP8 ", 16);
  for (const std::string& data : { std::string(), std::string("text"), jpegStart, pngHuge, pngTruncated, webpStart })
  {
    std::ofstream(path, std::ios::binary) << data;
    TermImage::Size size;
    if (data != pngTruncated)
    {
      unittest::ExpectFalse(TermImage::GetPixelSize(path, size));
    }

    unittest::ExpectEqual(std::string, TermImage::GetTransfer(path, 1, MakeSize(2, 2), MakeSize(10, 20)), "");
  }

  remove(path.c_str());
  TermImage::Size size;
  unittest::ExpectFalse(TermImage::GetPixelSize(path, size));
}

int main()
{
  try
  {
    TestFitCells();
    TestPlaceholder();
    TestInvalidFiles();
  }
  catch (const std::exception& ex)
  {
    std::cerr << ex.what() << std::endl;
    return 1;
  }

  return 0;
}
