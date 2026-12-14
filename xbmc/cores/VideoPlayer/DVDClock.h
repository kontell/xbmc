/*
 *  Copyright (C) 2005-2018 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "threads/CriticalSection.h"

#include <deque>
#include <memory>
#include <stdint.h>

class CVideoReferenceClock;

class CDVDClock
{
public:

  CDVDClock();
  ~CDVDClock();

  double GetClock(bool interpolated = true);
  double GetClock(double& absolute, bool interpolated = true);

  double ErrorAdjust(double error, const char* log);
  void Discontinuity(double clock, double absolute);
  void Discontinuity(double clock = 0LL)
  {
    Discontinuity(clock, GetAbsoluteClock());
  }

  void Reset() { m_bReset = true; }
  void SetSpeed(int iSpeed);
  /*!
   * \brief Change speed at a later absolute time, for output that is heard later than it is
   * asked for. Changes still to come are taken in turn, each when it is due; one due no later
   * than a change still to come takes its place, and a speed set now or a reset takes the place
   * of them all. A pause keeps them: resumed at the last of their speeds, the clock goes on at
   * the speed it stood at, and they come due when it has run for the time that was left.
   */
  void SetSpeedAt(int iSpeed, double absolute);
  //! Take the last speed set with SetSpeedAt() now: the output it was timed for is gone
  void TakeSpeedToCome();
  void SetSpeedAdjust(double adjust);
  double GetSpeedAdjust() const;

  double GetClockSpeed()
      const; /**< get the current speed of the clock relative normal system time */
  //! The speed once the changes set with SetSpeedAt() have come due
  double GetClockSpeedToCome() const;

  /* tells clock at what framerate video is, to  *
   * allow it to adjust speed for a better match */
  int UpdateFramerate(double fps, double* interval = NULL);

  void SetMaxSpeedAdjust(double speed);

  double GetAbsoluteClock(bool interpolated = true);
  double GetFrequency() { return (double)m_systemFrequency ; }

  bool GetClockInfo(int& MissedVblanks, double& ClockSpeed, double& RefreshRate) const;
  void SetVsyncAdjust(double adjustment);
  double GetVsyncAdjust();

  void Pause(bool pause);
  bool IsPaused() const;
  void Advance(double time);

protected:
  double SystemToAbsolute(int64_t system) const;
  int64_t AbsoluteToSystem(double absolute) const;
  double SystemToPlaying(int64_t system);
  //! Take the speed changes set with SetSpeedAt() whose time has come. Hold m_critSection.
  void CommitDueSpeed(int64_t system);

  mutable CCriticalSection m_critSection;
  int64_t m_systemUsed;
  int64_t m_startClock;
  int64_t m_pauseClock;
  double m_iDisc;
  bool m_bReset;
  bool m_paused;
  int m_speedAfterPause;
  std::unique_ptr<CVideoReferenceClock> m_videoRefClock;

  int64_t m_systemFrequency;
  int64_t m_systemOffset;
  CCriticalSection m_systemsection;

  int64_t m_systemAdjust;
  int64_t m_lastSystemTime;
  double m_speedAdjust;
  double m_vSyncAdjust;
  double m_frameTime;

  double m_maxspeedadjust;

  struct PendingSpeed
  {
    int speed;
    int64_t system; //!< when it is due
    int64_t used; //!< m_systemUsed at that speed
  };
  std::deque<PendingSpeed> m_pendingSpeeds; //!< in the order they are due
  CCriticalSection m_speedsection;
};
