/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "ServiceBroker.h"
#include "cores/DataCacheCore.h"
#include "cores/VideoPlayer/Process/ProcessInfo.h"
#include "settings/AdvancedSettings.h"
#include "settings/SettingsComponent.h"

#include <memory>

#include <gtest/gtest.h>

class TestProcessInfo : public testing::Test
{
protected:
  void SetUp() override
  {
    m_advancedSettings = CServiceBroker::GetSettingsComponent()->GetAdvancedSettings();
    ASSERT_TRUE(m_advancedSettings != nullptr);
    m_minTempo = m_advancedSettings->m_minTempo;
    m_maxTempo = m_advancedSettings->m_maxTempo;
  }

  void TearDown() override
  {
    m_advancedSettings->m_minTempo = m_minTempo;
    m_advancedSettings->m_maxTempo = m_maxTempo;
  }

  std::shared_ptr<CAdvancedSettings> m_advancedSettings;
  std::unique_ptr<CProcessInfo> m_processInfo{CProcessInfo::CreateInstance()};
  float m_minTempo{};
  float m_maxTempo{};
};

TEST_F(TestProcessInfo, DefaultTempoRange)
{
  EXPECT_FALSE(m_processInfo->IsTempoAllowed(0.7f));
  EXPECT_TRUE(m_processInfo->IsTempoAllowed(0.8f));
  EXPECT_TRUE(m_processInfo->IsTempoAllowed(3.0f));
  EXPECT_FALSE(m_processInfo->IsTempoAllowed(3.1f));
}

TEST_F(TestProcessInfo, MinTempoIsInclusive)
{
  m_advancedSettings->m_minTempo = 0.5f;

  EXPECT_TRUE(m_processInfo->IsTempoAllowed(0.5f));
  EXPECT_TRUE(m_processInfo->IsTempoAllowed(0.6f));
  EXPECT_FALSE(m_processInfo->IsTempoAllowed(0.4f));
  EXPECT_FALSE(m_processInfo->IsTempoAllowed(3.1f));
}

TEST_F(TestProcessInfo, MaxTempoSetsTheCeiling)
{
  m_advancedSettings->m_maxTempo = 5.0f;
  EXPECT_TRUE(m_processInfo->IsTempoAllowed(5.0f));
  EXPECT_FALSE(m_processInfo->IsTempoAllowed(5.1f));

  m_advancedSettings->m_maxTempo = 1.5f;
  EXPECT_TRUE(m_processInfo->IsTempoAllowed(1.5f));
  EXPECT_FALSE(m_processInfo->IsTempoAllowed(1.6f));
}

TEST_F(TestProcessInfo, TheSettingsStayWithinWhatThePlatformPlays)
{
  m_advancedSettings->m_minTempo = 0.1f;
  m_advancedSettings->m_maxTempo = 10.0f;

  EXPECT_FALSE(m_processInfo->IsTempoAllowed(0.4f));
  EXPECT_TRUE(m_processInfo->IsTempoAllowed(0.5f));
  EXPECT_TRUE(m_processInfo->IsTempoAllowed(5.0f));
  EXPECT_FALSE(m_processInfo->IsTempoAllowed(5.1f));
}

TEST_F(TestProcessInfo, ATempoPastTheSettingsIsRefused)
{
  m_advancedSettings->m_minTempo = 0.5f;
  m_advancedSettings->m_maxTempo = 2.0f;

  EXPECT_FALSE(m_processInfo->IsTempoAllowed(0.46f));
  EXPECT_FALSE(m_processInfo->IsTempoAllowed(0.499f));
  EXPECT_TRUE(m_processInfo->IsTempoAllowed(2.0f));
  EXPECT_FALSE(m_processInfo->IsTempoAllowed(2.001f));
  EXPECT_FALSE(m_processInfo->IsTempoAllowed(2.04f));
}

TEST_F(TestProcessInfo, APlayerNarrowsTheRange)
{
  m_advancedSettings->m_maxTempo = 2.0f;

  m_processInfo->SetMaxTempoPlayer(1.5f);
  EXPECT_TRUE(m_processInfo->IsTempoAllowed(1.5f));
  EXPECT_FALSE(m_processInfo->IsTempoAllowed(1.6f));

  m_processInfo->SetMaxTempoPlayer(0.0f);
  EXPECT_TRUE(m_processInfo->IsTempoAllowed(2.0f));
}

TEST_F(TestProcessInfo, APlayerReplacedLeavesItsSuccessorsLimit)
{
  m_advancedSettings->m_maxTempo = 2.0f;

  // the successor is made before the player it replaces is destroyed
  m_processInfo->SetMaxTempoPlayer(1.5f);
  m_processInfo->SetMaxTempoPlayer(1.5f);
  m_processInfo->SetMaxTempoPlayer(0.0f);
  EXPECT_FALSE(m_processInfo->IsTempoAllowed(1.6f));

  m_processInfo->SetMaxTempoPlayer(0.0f);
  EXPECT_TRUE(m_processInfo->IsTempoAllowed(2.0f));
}

TEST_F(TestProcessInfo, ATempoThatIsRefusedEndsNoCorrection)
{
  CDataCacheCore dataCache;
  m_processInfo->SetDataCache(&dataCache);
  m_processInfo->SetTempo(0.8f);

  dataCache.SetTempoAsked(0.88f, true);
  m_processInfo->SetTempo(0.88f);
  EXPECT_FLOAT_EQ(dataCache.GetShownTempo(), 0.8f);

  // the viewer's and refused: the player sets none
  dataCache.SetTempoAsked(0.7f, false);
  EXPECT_FLOAT_EQ(dataCache.GetShownTempo(), 0.8f);

  dataCache.SetTempoAsked(0.8f, true);
  m_processInfo->SetTempo(0.8f);
  EXPECT_FLOAT_EQ(dataCache.GetShownTempo(), 0.8f);
}

TEST_F(TestProcessInfo, TheViewersTempoEndsACorrectionAtThatTempo)
{
  CDataCacheCore dataCache;
  m_processInfo->SetDataCache(&dataCache);

  dataCache.SetTempoAsked(1.05f, true);
  m_processInfo->SetTempo(1.05f);
  EXPECT_FLOAT_EQ(dataCache.GetShownTempo(), 1.0f);

  dataCache.SetTempoAsked(1.05f, false);
  m_processInfo->SetTempo(1.05f);
  EXPECT_FLOAT_EQ(dataCache.GetShownTempo(), 1.05f);
}
