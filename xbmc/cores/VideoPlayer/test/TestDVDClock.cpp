/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "cores/VideoPlayer/DVDClock.h"
#include "cores/VideoPlayer/Interface/TimingConstants.h"

#include <gtest/gtest.h>

namespace
{
constexpr double SECOND = DVD_TIME_BASE;
constexpr double TOLERANCE = DVD_MSEC_TO_TIME(1);

class CTestClock : public CDVDClock
{
public:
  CTestClock()
  {
    Discontinuity(0);
    SetSpeed(DVD_PLAYSPEED_NORMAL);
    m_start = GetAbsoluteClock();
  }

  //! What the clock will read at a time after its start, without waiting for it
  double PlayingAfter(double seconds)
  {
    return SystemToPlaying(AbsoluteToSystem(m_start + seconds * SECOND));
  }

  void SetSpeedAfter(int speed, double seconds) { SetSpeedAt(speed, m_start + seconds * SECOND); }

private:
  double m_start;
};
} // namespace

TEST(TestDVDClock, ASpeedSetForLaterIsTakenWhenItIsDue)
{
  CTestClock clock;
  const double start = clock.PlayingAfter(0);

  clock.SetSpeedAfter(2 * DVD_PLAYSPEED_NORMAL, 1);

  EXPECT_NEAR(clock.GetClockSpeed(), 1.0, 1e-6);
  EXPECT_NEAR(clock.GetClockSpeedToCome(), 2.0, 1e-6);
  EXPECT_NEAR(clock.PlayingAfter(1) - start, 1 * SECOND, TOLERANCE);
  EXPECT_NEAR(clock.PlayingAfter(3) - start, (1 + 2 * 2) * SECOND, TOLERANCE);
}

TEST(TestDVDClock, SpeedsSetForLaterAreTakenInTurn)
{
  CTestClock clock;
  const double start = clock.PlayingAfter(0);

  clock.SetSpeedAfter(2 * DVD_PLAYSPEED_NORMAL, 1);
  clock.SetSpeedAfter(3 * DVD_PLAYSPEED_NORMAL, 2);

  EXPECT_NEAR(clock.GetClockSpeedToCome(), 3.0, 1e-6);
  EXPECT_NEAR(clock.PlayingAfter(2) - start, (1 + 2) * SECOND, TOLERANCE);
  EXPECT_NEAR(clock.PlayingAfter(3) - start, (1 + 2 + 3) * SECOND, TOLERANCE);
}

TEST(TestDVDClock, ASpeedDueNoLaterReplacesOneStillToCome)
{
  CTestClock clock;
  const double start = clock.PlayingAfter(0);

  clock.SetSpeedAfter(2 * DVD_PLAYSPEED_NORMAL, 2);
  clock.SetSpeedAfter(3 * DVD_PLAYSPEED_NORMAL, 1);

  EXPECT_NEAR(clock.PlayingAfter(3) - start, (1 + 2 * 3) * SECOND, TOLERANCE);
}

TEST(TestDVDClock, ASpeedSetNowReplacesThoseToCome)
{
  CTestClock clock;
  const double start = clock.PlayingAfter(0);

  clock.SetSpeedAfter(2 * DVD_PLAYSPEED_NORMAL, 1);
  clock.SetSpeed(DVD_PLAYSPEED_NORMAL);

  EXPECT_NEAR(clock.GetClockSpeedToCome(), 1.0, 1e-6);
  EXPECT_NEAR(clock.PlayingAfter(3) - start, 3 * SECOND, TOLERANCE);
}

TEST(TestDVDClock, ASpeedSetForThePastIsTakenAtOnce)
{
  CTestClock clock;

  clock.SetSpeedAfter(2 * DVD_PLAYSPEED_NORMAL, -1);

  EXPECT_NEAR(clock.GetClockSpeed(), 2.0, 1e-6);
}

TEST(TestDVDClock, APauseResumesAtTheLastSpeedSetForLater)
{
  CTestClock clock;

  clock.SetSpeedAfter(2 * DVD_PLAYSPEED_NORMAL, 10);
  clock.SetSpeedAfter(3 * DVD_PLAYSPEED_NORMAL, 12);
  clock.Pause(true);
  clock.Pause(false);

  EXPECT_NEAR(clock.GetClockSpeed(), 3.0, 1e-6);
}

TEST(TestDVDClock, APauseKeepsTheSpeedsSetForLater)
{
  CTestClock clock;

  clock.SetSpeedAfter(2 * DVD_PLAYSPEED_NORMAL, 1);
  clock.SetSpeed(DVD_PLAYSPEED_PAUSE);
  clock.SetSpeed(2 * DVD_PLAYSPEED_NORMAL);

  // the pause here is next to no time, so the change is still due about when it was
  EXPECT_NEAR(clock.GetClockSpeed(), 1.0, 1e-6);
  EXPECT_NEAR(clock.GetClockSpeedToCome(), 2.0, 1e-6);
  EXPECT_NEAR(clock.PlayingAfter(0.9) - clock.PlayingAfter(0.4), 0.5 * SECOND, TOLERANCE);
  EXPECT_NEAR(clock.PlayingAfter(3) - clock.PlayingAfter(2), 2 * SECOND, TOLERANCE);
}

TEST(TestDVDClock, AnotherSpeedAfterAPauseReplacesThoseSetForLater)
{
  CTestClock clock;

  clock.SetSpeedAfter(2 * DVD_PLAYSPEED_NORMAL, 1);
  clock.SetSpeed(DVD_PLAYSPEED_PAUSE);
  clock.SetSpeed(3 * DVD_PLAYSPEED_NORMAL);

  EXPECT_NEAR(clock.GetClockSpeed(), 3.0, 1e-6);
  EXPECT_NEAR(clock.GetClockSpeedToCome(), 3.0, 1e-6);
}

TEST(TestDVDClock, ASpeedSetForLaterCanBeTakenNow)
{
  CTestClock clock;

  clock.SetSpeedAfter(2 * DVD_PLAYSPEED_NORMAL, 1);
  clock.SetSpeedAfter(3 * DVD_PLAYSPEED_NORMAL, 2);
  clock.TakeSpeedToCome();

  EXPECT_NEAR(clock.GetClockSpeed(), 3.0, 1e-6);
  EXPECT_NEAR(clock.GetClockSpeedToCome(), 3.0, 1e-6);
  EXPECT_NEAR(clock.PlayingAfter(1.5) - clock.PlayingAfter(0.5), 3 * SECOND, TOLERANCE);
}

TEST(TestDVDClock, ASpeedTakenWhilePausedIsTheOneResumedAt)
{
  CTestClock clock;

  clock.SetSpeedAfter(2 * DVD_PLAYSPEED_NORMAL, 1);
  clock.SetSpeed(DVD_PLAYSPEED_PAUSE);
  clock.TakeSpeedToCome();
  clock.SetSpeed(2 * DVD_PLAYSPEED_NORMAL);

  EXPECT_NEAR(clock.GetClockSpeed(), 2.0, 1e-6);
  EXPECT_NEAR(clock.GetClockSpeedToCome(), 2.0, 1e-6);
}
