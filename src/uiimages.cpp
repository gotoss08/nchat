// uiimages.cpp
//
// Copyright (c) 2026 Kristofer Berggren
// All rights reserved.
//
// nchat is distributed under the MIT license, see LICENSE for details.

#include "uiimages.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <thread>
#include <unordered_map>

#include <sys/ioctl.h>
#include <unistd.h>

#include "log.h"
#include "termimage.h"
#include "termutil.h"
#include "uiconfig.h"

static const int s_MaxImages = 40;
static const int s_FirstId = 200;        // also a color index, thus at most 255
static const int s_FirstColorPair = 500; // above those used by UiColorConfig

struct Image
{
  int id = 0;
  int serial = 0;
  bool isSent = false;
  int64_t lastUsed = 0;
};

struct Job
{
  std::string key;
  std::string path;
  int id = 0;
  int serial = 0;
  TermImage::Size cells;
  TermImage::Size cellPixels;
  std::string transfer;
};

static std::map<std::string, Image> s_Images; // key is path and size
static std::unordered_map<std::string, TermImage::Size> s_PixelSizes; // zero size if not usable
static int s_Serial = 0;
static int64_t s_UseCount = 0;

static std::thread s_Thread;
static std::mutex s_Mutex;
static std::condition_variable s_CondVar;
static bool s_Running = false;
static std::deque<Job> s_Jobs;
static std::deque<Job> s_LoadedJobs;

static std::thread s_AnimationThread;
static std::string s_AnimationId;
static bool s_AnimationRunning = false;

static TermImage::Size GetCellPixels()
{
  TermImage::Size size;
  struct winsize ws;
  if ((ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0) && (ws.ws_col > 0) && (ws.ws_row > 0))
  {
    size.width = ws.ws_xpixel / ws.ws_col;
    size.height = ws.ws_ypixel / ws.ws_row;
  }

  if ((size.width == 0) || (size.height == 0))
  {
    size.width = 8;
    size.height = 16;
  }

  return size;
}

static void Process()
{
  std::unique_lock<std::mutex> lock(s_Mutex);
  while (true)
  {
    s_CondVar.wait(lock, []() { return !s_Running || !s_Jobs.empty(); });
    if (!s_Running) return;

    Job job = s_Jobs.front();
    s_Jobs.pop_front();
    lock.unlock();
    job.transfer = TermImage::GetTransfer(job.path, job.id, job.cells, job.cellPixels);
    lock.lock();
    s_LoadedJobs.push_back(std::move(job));
  }
}

// Replaces a frame not sent yet, for terminals not keeping up
static void PushFrame(const Job& p_Job)
{
  auto it = std::find_if(s_LoadedJobs.begin(), s_LoadedJobs.end(),
                         [&](const Job& p_Loaded) { return p_Loaded.serial == p_Job.serial; });
  if (it != s_LoadedJobs.end())
  {
    *it = p_Job;
  }
  else
  {
    s_LoadedJobs.push_back(p_Job);
  }
}

static void Animate(Job p_Job)
{
  static const int maxTime = 10000;
  const auto start = std::chrono::steady_clock::now();
  TermImage::Play(p_Job.path, p_Job.id, p_Job.cells, p_Job.cellPixels,
                  [&](const std::string& p_Transfer, int p_Time)
  {
    std::unique_lock<std::mutex> lock(s_Mutex);
    s_CondVar.wait_until(lock, start + std::chrono::milliseconds(p_Time), []() { return !s_AnimationRunning; });
    if (!s_AnimationRunning || (p_Time > maxTime)) return false;

    p_Job.transfer = p_Transfer;
    PushFrame(p_Job);
    return true;
  });

  // leave it as before
  p_Job.transfer = TermImage::GetTransfer(p_Job.path, p_Job.id, p_Job.cells, p_Job.cellPixels);
  std::unique_lock<std::mutex> lock(s_Mutex);
  PushFrame(p_Job);
}

static void StopAnimation()
{
  {
    std::unique_lock<std::mutex> lock(s_Mutex);
    s_AnimationRunning = false;
    s_CondVar.notify_all();
  }

  if (s_AnimationThread.joinable())
  {
    s_AnimationThread.join();
  }

  s_AnimationId.clear();
}

static void Write(const std::string& p_Str)
{
  fwrite(p_Str.c_str(), 1, p_Str.size(), stdout);
}

static int AllocateId()
{
  if ((int)s_Images.size() < s_MaxImages)
  {
    // ids are only released all at once, or reused below
    return s_FirstId + (int)s_Images.size();
  }

  auto oldest = s_Images.begin();
  for (auto it = s_Images.begin(); it != s_Images.end(); ++it)
  {
    if (it->second.lastUsed < oldest->second.lastUsed) oldest = it;
  }

  const int id = oldest->second.id;
  if (oldest->second.isSent)
  {
    Write(TermImage::GetDelete(id));
  }

  s_Images.erase(oldest);
  return id;
}

static Job MakeJob(const std::string& p_Path, int p_Cols, int p_Rows)
{
  Job job;
  job.key = p_Path + ":" + std::to_string(p_Cols) + "x" + std::to_string(p_Rows);
  job.path = p_Path;
  job.cells.width = p_Cols;
  job.cells.height = p_Rows;
  job.cellPixels = GetCellPixels();
  return job;
}

static const Image& GetImage(const std::string& p_Path, int p_Cols, int p_Rows)
{
  const std::string key = p_Path + ":" + std::to_string(p_Cols) + "x" + std::to_string(p_Rows);
  auto it = s_Images.find(key);
  if (it == s_Images.end())
  {
    Image image;
    image.id = AllocateId();
    image.serial = ++s_Serial;
    it = s_Images.insert(std::make_pair(key, image)).first;

    Job job = MakeJob(p_Path, p_Cols, p_Rows);
    job.id = image.id;
    job.serial = image.serial;

    std::unique_lock<std::mutex> lock(s_Mutex);
    s_Jobs.push_back(job);
    if (!s_Running)
    {
      s_Running = true;
      s_Thread = std::thread(Process);
    }

    s_CondVar.notify_all();
  }

  it->second.lastUsed = ++s_UseCount;
  return it->second;
}

bool UiImages::IsEnabled()
{
  static const bool isEnabled = UiConfig::GetBool("images_enabled") && TermUtil::GetFeatures().images &&
    (COLORS >= 256) && (COLOR_PAIRS > (s_FirstColorPair + s_MaxImages));
  return isEnabled;
}

bool UiImages::IsImageName(const std::string& p_Path)
{
  return IsEnabled() && TermImage::IsImageName(p_Path);
}

bool UiImages::GetCells(const std::string& p_Path, int p_MaxCols, int p_MaxRows, int& p_Cols, int& p_Rows)
{
  if (!IsImageName(p_Path) || (p_MaxCols < 1) || (p_MaxRows < 1)) return false;

  auto it = s_PixelSizes.find(p_Path);
  if (it == s_PixelSizes.end())
  {
    TermImage::Size size;
    if (!TermImage::GetPixelSize(p_Path, size))
    {
      LOG_DEBUG("cannot show image %s", p_Path.c_str());
      size = TermImage::Size();
    }

    it = s_PixelSizes.insert(std::make_pair(p_Path, size)).first;
  }

  if (it->second.width == 0) return false;

  TermImage::Size maxCells;
  maxCells.width = p_MaxCols;
  maxCells.height = p_MaxRows;
  const TermImage::Size cells = TermImage::FitCells(it->second, GetCellPixels(), maxCells);
  p_Cols = cells.width;
  p_Rows = cells.height;
  return true;
}

void UiImages::DrawRow(WINDOW* p_Win, int p_Y, const std::string& p_Path, int p_Cols, int p_Rows, int p_Row)
{
  const Image& image = GetImage(p_Path, p_Cols, p_Rows);
  if (!image.isSent) return;

  const short pair = s_FirstColorPair + (image.id - s_FirstId);
  init_pair(pair, image.id, -1);
  for (int col = 0; col < p_Cols; ++col)
  {
    const std::wstring chars = TermImage::GetPlaceholder(p_Row, col);
    const wchar_t base[2] = { chars[0], 0 };
    cchar_t cc;
    memset(&cc, 0, sizeof(cc));
    setcchar(&cc, base, A_NORMAL, pair, nullptr);
    for (size_t i = 1; i < chars.size(); ++i)
    {
      cc.chars[i] = chars[i];
    }

    mvwadd_wch(p_Win, p_Y, col, &cc);
  }
}

void UiImages::SetAnimated(const std::string& p_Id, const std::string& p_Path, int p_Cols, int p_Rows)
{
  if (p_Id == s_AnimationId) return;

  StopAnimation();
  s_AnimationId = p_Id;
  if (p_Id.empty() || !TermImage::IsAnimated(p_Path)) return;

  const Image& image = GetImage(p_Path, p_Cols, p_Rows);
  Job job = MakeJob(p_Path, p_Cols, p_Rows);
  job.id = image.id;
  job.serial = image.serial;
  s_AnimationRunning = true;
  s_AnimationThread = std::thread(Animate, job);
}

bool UiImages::HasLoaded()
{
  std::unique_lock<std::mutex> lock(s_Mutex);
  return !s_LoadedJobs.empty();
}

bool UiImages::SendLoaded()
{
  bool isRedrawNeeded = false;
  std::deque<Job> jobs;
  {
    std::unique_lock<std::mutex> lock(s_Mutex);
    jobs.swap(s_LoadedJobs);
  }

  for (const Job& job : jobs)
  {
    auto it = s_Images.find(job.key);
    if ((it == s_Images.end()) || (it->second.serial != job.serial)) continue;

    if (job.transfer.empty())
    {
      LOG_WARNING("failed loading image %s", job.path.c_str());
      s_PixelSizes[job.path] = TermImage::Size();
      isRedrawNeeded = true;
      continue;
    }

    Write(job.transfer);
    isRedrawNeeded |= !it->second.isSent;
    it->second.isSent = true;
  }

  fflush(stdout);
  return isRedrawNeeded;
}

void UiImages::Clear()
{
  StopAnimation();
  {
    std::unique_lock<std::mutex> lock(s_Mutex);
    s_Jobs.clear();
    s_LoadedJobs.clear();
  }

  for (const auto& image : s_Images)
  {
    if (image.second.isSent) Write(TermImage::GetDelete(image.second.id));
  }

  fflush(stdout);
  s_Images.clear();
}

void UiImages::Cleanup()
{
  Clear();
  {
    std::unique_lock<std::mutex> lock(s_Mutex);
    s_Running = false;
    s_CondVar.notify_all();
  }

  if (s_Thread.joinable())
  {
    s_Thread.join();
  }
}
