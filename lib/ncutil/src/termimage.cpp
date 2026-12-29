// termimage.cpp
//
// Copyright (c) 2026 Kristofer Berggren
// All rights reserved.
//
// nchat is distributed under the MIT license, see LICENSE for details.

#include "termimage.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <vector>

#ifdef HAVE_TURBOJPEG_H
#include <turbojpeg.h>
#endif

#ifdef HAVE_PNG_H
#include <png.h>
#endif

#ifdef HAVE_WEBP_H
#include <webp/decode.h>
#endif

#ifdef HAVE_WEBPDEMUX_H
#include <webp/demux.h>
#endif

#ifdef HAVE_ZLIB_H
#include <zlib.h>
#endif

#include "strutil.h"

#include "termimage_diacritics.inc"

static_assert((sizeof(s_Diacritics) / sizeof(s_Diacritics[0])) == TermImage::s_MaxCells, "unexpected table size");

typedef std::vector<uint8_t> Bytes;

static const size_t s_MaxFileSize = 32 * 1024 * 1024;
static const int64_t s_MaxPixels = 50 * 1000 * 1000;

// Pixels are RGBA
struct Pixels
{
  int width = 0;
  int height = 0;
  Bytes data;
};

static bool HasPrefix(const Bytes& p_Data, const char* p_Prefix, size_t p_Size, size_t p_Offset = 0)
{
  return (p_Data.size() >= (p_Offset + p_Size)) && (memcmp(p_Data.data() + p_Offset, p_Prefix, p_Size) == 0);
}

static bool IsJpeg(const Bytes& p_Data)
{
  return HasPrefix(p_Data, "\xff\xd8\xff", 3);
}

static bool IsPng(const Bytes& p_Data)
{
  return HasPrefix(p_Data, "\x89PNG\r\n\x1a\n", 8);
}

static bool IsWebp(const Bytes& p_Data)
{
  return HasPrefix(p_Data, "RIFF", 4) && HasPrefix(p_Data, "WEBP", 4, 8);
}

static Bytes ReadBytes(const std::string& p_Path, size_t p_MaxSize)
{
  std::ifstream file(p_Path, std::ios::binary | std::ios::ate);
  if (!file) return Bytes();

  const std::streamoff size = file.tellg();
  if (size <= 0) return Bytes();

  Bytes data(std::min((size_t)size, p_MaxSize));
  file.seekg(0);
  file.read(reinterpret_cast<char*>(data.data()), data.size());
  return file ? data : Bytes();
}

static bool ReadSize(const Bytes& p_Data, TermImage::Size& p_Size)
{
#ifdef HAVE_TURBOJPEG_H
  if (IsJpeg(p_Data))
  {
    int subsamp = 0;
    int colorspace = 0;
    tjhandle handle = tjInitDecompress();
    const int rv = tjDecompressHeader3(handle, p_Data.data(), p_Data.size(), &p_Size.width, &p_Size.height, &subsamp,
                                       &colorspace);
    tjDestroy(handle);
    return (rv == 0) && (colorspace != TJCS_CMYK) && (colorspace != TJCS_YCCK);
  }
#endif

#ifdef HAVE_PNG_H
  if (IsPng(p_Data) && (p_Data.size() >= 24))
  {
    auto readInt = [&](size_t p_Offset)
    {
      const uint8_t* bytes = p_Data.data() + p_Offset;
      return ((bytes[0] & 0x7f) << 24) | (bytes[1] << 16) | (bytes[2] << 8) | bytes[3];
    };
    p_Size.width = readInt(16);
    p_Size.height = readInt(20);
    return true;
  }
#endif

#ifdef HAVE_WEBP_H
  if (IsWebp(p_Data))
  {
    WebPBitstreamFeatures features;
    if (WebPGetFeatures(p_Data.data(), p_Data.size(), &features) != VP8_STATUS_OK) return false;

    p_Size.width = features.width;
    p_Size.height = features.height;
#ifdef HAVE_WEBPDEMUX_H
    return true;
#else
    return !features.has_animation;
#endif
  }
#endif

  return false;
}

static bool IsValidSize(const TermImage::Size& p_Size)
{
  return (p_Size.width > 0) && (p_Size.height > 0) && (((int64_t)p_Size.width * p_Size.height) <= s_MaxPixels);
}

#ifdef HAVE_WEBPDEMUX_H
static bool IsAnimatedWebp(const Bytes& p_Data)
{
  WebPBitstreamFeatures features;
  return (WebPGetFeatures(p_Data.data(), p_Data.size(), &features) == VP8_STATUS_OK) && features.has_animation;
}

// Calls p_Func with the pixels of each frame and its start time, until it returns false
static bool DecodeFrames(const Bytes& p_Data, const TermImage::Size& p_Size,
                         const std::function<bool(const uint8_t*, int)>& p_Func)
{
  WebPAnimDecoderOptions options;
  if (WebPAnimDecoderOptionsInit(&options) == 0) return false;

  options.color_mode = MODE_RGBA;
  const WebPData webpData = { p_Data.data(), p_Data.size() };
  WebPAnimDecoder* decoder = WebPAnimDecoderNew(&webpData, &options);
  if (decoder == nullptr) return false;

  WebPAnimInfo info;
  const bool isValid = (WebPAnimDecoderGetInfo(decoder, &info) != 0) &&
    ((int)info.canvas_width == p_Size.width) && ((int)info.canvas_height == p_Size.height);
  int startTime = 0;
  while (isValid && WebPAnimDecoderHasMoreFrames(decoder))
  {
    uint8_t* frame = nullptr;
    int endTime = 0;
    if (WebPAnimDecoderGetNext(decoder, &frame, &endTime) == 0) break;

    if (!p_Func(frame, startTime)) break;

    startTime = endTime;
  }

  WebPAnimDecoderDelete(decoder);
  return isValid;
}

// Decodes the first frame having any content, as some animations start out empty
static bool DecodeAnimatedWebp(const Bytes& p_Data, Pixels& p_Pixels)
{
  TermImage::Size size;
  size.width = p_Pixels.width;
  size.height = p_Pixels.height;
  const size_t dataSize = (size_t)size.width * size.height * 4;
  DecodeFrames(p_Data, size, [&](const uint8_t* p_Frame, int)
  {
    p_Pixels.data.assign(p_Frame, p_Frame + dataSize);
    for (size_t i = 3; i < dataSize; i += 4)
    {
      if (p_Frame[i] != 0) return false;
    }

    return true;
  });
  return !p_Pixels.data.empty();
}
#endif

// Decodes to at least the target size, if the format supports scaling while decoding
static bool Decode(const Bytes& p_Data, const TermImage::Size& p_Size, const TermImage::Size& p_Target,
                   Pixels& p_Pixels)
{
  p_Pixels.width = p_Size.width;
  p_Pixels.height = p_Size.height;

#ifdef HAVE_TURBOJPEG_H
  if (IsJpeg(p_Data))
  {
    for (int denom : { 2, 4, 8 })
    {
      const tjscalingfactor factor = { 1, denom };
      const int width = TJSCALED(p_Size.width, factor);
      const int height = TJSCALED(p_Size.height, factor);
      if ((width < p_Target.width) || (height < p_Target.height)) break;

      p_Pixels.width = width;
      p_Pixels.height = height;
    }

    p_Pixels.data.resize((size_t)p_Pixels.width * p_Pixels.height * 4);
    tjhandle handle = tjInitDecompress();
    const int rv = tjDecompress2(handle, p_Data.data(), p_Data.size(), p_Pixels.data.data(), p_Pixels.width, 0,
                                 p_Pixels.height, TJPF_RGBA, TJFLAG_LIMITSCANS);
    const bool isUsable = (rv == 0) || (tjGetErrorCode(handle) == TJERR_WARNING);
    tjDestroy(handle);
    return isUsable;
  }
#endif

#ifdef HAVE_PNG_H
  if (IsPng(p_Data))
  {
    png_image image;
    memset(&image, 0, sizeof(image));
    image.version = PNG_IMAGE_VERSION;
    if (png_image_begin_read_from_memory(&image, p_Data.data(), p_Data.size()) == 0) return false;

    image.format = PNG_FORMAT_RGBA;
    p_Pixels.data.resize(PNG_IMAGE_SIZE(image));
    const bool isRead = (png_image_finish_read(&image, nullptr, p_Pixels.data.data(), 0, nullptr) != 0);
    png_image_free(&image);
    return isRead;
  }
#endif

#ifdef HAVE_WEBP_H
#ifdef HAVE_WEBPDEMUX_H
  if (IsWebp(p_Data) && IsAnimatedWebp(p_Data)) return DecodeAnimatedWebp(p_Data, p_Pixels);
#endif

  if (IsWebp(p_Data))
  {
    WebPDecoderConfig config;
    if (WebPInitDecoderConfig(&config) == 0) return false;

    p_Pixels.width = p_Target.width;
    p_Pixels.height = p_Target.height;
    p_Pixels.data.resize((size_t)p_Pixels.width * p_Pixels.height * 4);
    config.options.use_scaling = 1;
    config.options.scaled_width = p_Pixels.width;
    config.options.scaled_height = p_Pixels.height;
    config.output.colorspace = MODE_RGBA;
    config.output.is_external_memory = 1;
    config.output.u.RGBA.rgba = p_Pixels.data.data();
    config.output.u.RGBA.stride = p_Pixels.width * 4;
    config.output.u.RGBA.size = p_Pixels.data.size();
    return (WebPDecode(p_Data.data(), p_Data.size(), &config) == VP8_STATUS_OK);
  }
#endif

  return false;
}

// Scales down by averaging the source pixels covered by each target pixel
static void ScaleDown(Pixels& p_Pixels, const TermImage::Size& p_Target)
{
  if ((p_Pixels.width == p_Target.width) && (p_Pixels.height == p_Target.height)) return;

  Bytes scaled((size_t)p_Target.width * p_Target.height * 4);
  for (int y = 0; y < p_Target.height; ++y)
  {
    const int beginY = (int64_t)y * p_Pixels.height / p_Target.height;
    const int endY = std::max<int>((int64_t)(y + 1) * p_Pixels.height / p_Target.height, beginY + 1);
    for (int x = 0; x < p_Target.width; ++x)
    {
      const int beginX = (int64_t)x * p_Pixels.width / p_Target.width;
      const int endX = std::max<int>((int64_t)(x + 1) * p_Pixels.width / p_Target.width, beginX + 1);
      uint64_t sums[4] = { 0, 0, 0, 0 };
      for (int srcY = beginY; srcY < endY; ++srcY)
      {
        const uint8_t* src = p_Pixels.data.data() + ((size_t)srcY * p_Pixels.width + beginX) * 4;
        for (int srcX = beginX; srcX < endX; ++srcX, src += 4)
        {
          for (int i = 0; i < 4; ++i) sums[i] += src[i];
        }
      }

      const uint64_t count = (uint64_t)(endX - beginX) * (endY - beginY);
      uint8_t* dst = scaled.data() + ((size_t)y * p_Target.width + x) * 4;
      for (int i = 0; i < 4; ++i) dst[i] = sums[i] / count;
    }
  }

  p_Pixels.width = p_Target.width;
  p_Pixels.height = p_Target.height;
  p_Pixels.data.swap(scaled);
}

// Returns number of bytes per pixel left, 3 if the image is opaque
static int StripOpaqueAlpha(Bytes& p_Data)
{
  for (size_t i = 3; i < p_Data.size(); i += 4)
  {
    if (p_Data[i] != 0xff) return 4;
  }

  const size_t count = p_Data.size() / 4;
  for (size_t i = 1; i < count; ++i)
  {
    memmove(p_Data.data() + i * 3, p_Data.data() + i * 4, 3);
  }

  p_Data.resize(count * 3);
  return 3;
}

static std::string Base64(const uint8_t* p_Data, size_t p_Size)
{
  static const char chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string str;
  str.reserve((p_Size + 2) / 3 * 4);
  for (size_t i = 0; i < p_Size; i += 3)
  {
    const size_t count = std::min<size_t>(p_Size - i, 3);
    const uint32_t bits = (p_Data[i] << 16) | ((count > 1) ? (p_Data[i + 1] << 8) : 0) |
      ((count > 2) ? p_Data[i + 2] : 0);
    str += chars[(bits >> 18) & 0x3f];
    str += chars[(bits >> 12) & 0x3f];
    str += (count > 1) ? chars[(bits >> 6) & 0x3f] : '=';
    str += (count > 2) ? chars[bits & 0x3f] : '=';
  }

  return str;
}

bool TermImage::IsImageName(const std::string& p_Path)
{
  const size_t pos = p_Path.rfind('.');
  if (pos == std::string::npos) return false;

  const std::string ext = StrUtil::ToLower(p_Path.substr(pos + 1));
#ifdef HAVE_TURBOJPEG_H
  if ((ext == "jpg") || (ext == "jpeg") || (ext == "jfif")) return true;
#endif

#ifdef HAVE_PNG_H
  if (ext == "png") return true;
#endif

#ifdef HAVE_WEBP_H
  if (ext == "webp") return true;
#endif

  return false;
}

bool TermImage::GetPixelSize(const std::string& p_Path, Size& p_Size)
{
  // metadata may precede the size in jpeg files
  static const size_t maxHeaderSize = 256 * 1024;
  return ReadSize(ReadBytes(p_Path, maxHeaderSize), p_Size) && IsValidSize(p_Size);
}

TermImage::Size TermImage::FitCells(const Size& p_Pixels, const Size& p_CellPixels, const Size& p_MaxCells)
{
  const double maxWidth = std::min(p_MaxCells.width, s_MaxCells) * p_CellPixels.width;
  const double maxHeight = std::min(p_MaxCells.height, s_MaxCells) * p_CellPixels.height;
  const double scale = std::min({ 1.0, maxWidth / p_Pixels.width, maxHeight / p_Pixels.height });

  Size cells;
  cells.width = std::max(1, (int)(p_Pixels.width * scale / p_CellPixels.width + 0.5));
  cells.height = std::max(1, (int)(p_Pixels.height * scale / p_CellPixels.height + 0.5));
  return cells;
}

static TermImage::Size GetTarget(const TermImage::Size& p_Size, const TermImage::Size& p_Cells,
                                 const TermImage::Size& p_CellPixels)
{
  TermImage::Size target;
  target.width = std::min(p_Size.width, p_Cells.width * p_CellPixels.width);
  target.height = std::min(p_Size.height, p_Cells.height * p_CellPixels.height);
  return target;
}

static void Compress(Bytes& p_Data, std::string& p_Params)
{
#ifdef HAVE_ZLIB_H
  uLongf size = compressBound(p_Data.size());
  Bytes compressed(size);
  if ((compress2(compressed.data(), &size, p_Data.data(), p_Data.size(), Z_BEST_SPEED) == Z_OK) &&
      (size < p_Data.size()))
  {
    compressed.resize(size);
    p_Data.swap(compressed);
    p_Params += ",o=z";
  }
#else
  (void)p_Data;
  (void)p_Params;
#endif
}

static std::string MakeTransfer(Pixels& p_Pixels, int p_Id, const TermImage::Size& p_Cells)
{
  const int pixelBytes = StripOpaqueAlpha(p_Pixels.data);

  // the placement id makes a repeated transfer replace the placement
  std::string params = "a=T,U=1,q=2,p=1,f=" + std::to_string(pixelBytes * 8) + ",i=" + std::to_string(p_Id) +
    ",s=" + std::to_string(p_Pixels.width) + ",v=" + std::to_string(p_Pixels.height) +
    ",c=" + std::to_string(p_Cells.width) + ",r=" + std::to_string(p_Cells.height);
  Compress(p_Pixels.data, params);

  // chunks are limited to 4096 characters
  static const size_t chunkSize = 3072;
  const Bytes& data = p_Pixels.data;
  std::string sequence;
  sequence.reserve(data.size() * 4 / 3 + (data.size() / chunkSize + 1) * 16 + 128);
  for (size_t pos = 0; pos < data.size(); pos += chunkSize)
  {
    const size_t count = std::min(chunkSize, data.size() - pos);
    sequence += "\033_G" + ((pos == 0) ? (params + ",") : "");
    sequence += ((pos + count) < data.size()) ? "m=1;" : "m=0;";
    sequence += Base64(data.data() + pos, count);
    sequence += "\033\\";
  }

  return sequence;
}

std::string TermImage::GetTransfer(const std::string& p_Path, int p_Id, const Size& p_Cells,
                                   const Size& p_CellPixels)
{
  Bytes data = ReadBytes(p_Path, s_MaxFileSize + 1);
  Size size;
  if ((data.size() > s_MaxFileSize) || !ReadSize(data, size) || !IsValidSize(size)) return "";

  const Size target = GetTarget(size, p_Cells, p_CellPixels);
  Pixels pixels;
  if (!Decode(data, size, target, pixels)) return "";

  Bytes().swap(data);
  ScaleDown(pixels, target);
  return MakeTransfer(pixels, p_Id, p_Cells);
}

bool TermImage::IsAnimated(const std::string& p_Path)
{
#ifdef HAVE_WEBPDEMUX_H
  static const size_t maxHeaderSize = 64;
  const Bytes data = ReadBytes(p_Path, maxHeaderSize);
  return IsWebp(data) && IsAnimatedWebp(data);
#else
  (void)p_Path;
  return false;
#endif
}

void TermImage::Play(const std::string& p_Path, int p_Id, const Size& p_Cells, const Size& p_CellPixels,
                     const FrameFunc& p_FrameFunc)
{
#ifdef HAVE_WEBPDEMUX_H
  const Bytes data = ReadBytes(p_Path, s_MaxFileSize + 1);
  Size size;
  if ((data.size() > s_MaxFileSize) || !ReadSize(data, size) || !IsValidSize(size)) return;

  const Size target = GetTarget(size, p_Cells, p_CellPixels);
  static const int minFrameTime = 80;
  int nextTime = 0;
  DecodeFrames(data, size, [&](const uint8_t* p_Frame, int p_Time)
  {
    if (p_Time < nextTime) return true;

    nextTime = p_Time + minFrameTime;
    Pixels pixels;
    pixels.width = size.width;
    pixels.height = size.height;
    pixels.data.assign(p_Frame, p_Frame + (size_t)size.width * size.height * 4);
    ScaleDown(pixels, target);
    return p_FrameFunc(MakeTransfer(pixels, p_Id, p_Cells), p_Time);
  });
#else
  (void)p_Path;
  (void)p_Id;
  (void)p_Cells;
  (void)p_CellPixels;
  (void)p_FrameFunc;
#endif
}

std::string TermImage::GetDelete(int p_Id)
{
  return "\033_Ga=d,d=I,q=2,i=" + std::to_string(p_Id) + "\033\\";
}

std::wstring TermImage::GetPlaceholder(int p_Row, int p_Col)
{
  return { (wchar_t)0x10EEEE, s_Diacritics[p_Row], s_Diacritics[p_Col] };
}
