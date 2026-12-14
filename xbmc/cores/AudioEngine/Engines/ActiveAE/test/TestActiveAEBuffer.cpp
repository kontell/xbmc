/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "cores/AudioEngine/Engines/ActiveAE/ActiveAEBuffer.h"

#include <gtest/gtest.h>

using namespace ActiveAE;

namespace
{
constexpr int FRAMES = 1024;
constexpr int BUFFERS = 20;

AEAudioFormat PlanarFloat()
{
  AEAudioFormat format;
  format.m_dataFormat = AE_FMT_FLOATP;
  format.m_sampleRate = 48000;
  format.m_channelLayout = AE_CH_LAYOUT_2_0;
  format.m_frames = FRAMES;
  format.m_frameSize = format.m_channelLayout.Count() * sizeof(float);
  return format;
}

// Runs BUFFERS buffers of silence through the pool and returns the frames that come out
int FramesOut(CActiveAEBufferPoolResample& pool, CActiveAEBufferPool& source)
{
  int frames = 0;
  const auto take = [&]
  {
    while (!pool.m_outputSamples.empty())
    {
      frames += pool.m_outputSamples.front()->pkt->nb_samples;
      pool.m_outputSamples.front()->Return();
      pool.m_outputSamples.pop_front();
    }
  };

  for (int i = 0; i < BUFFERS; ++i)
  {
    CSampleBuffer* buffer = source.GetFreeBuffer();
    if (!buffer)
      return -1;
    for (int plane = 0; plane < buffer->pkt->planes; ++plane)
      memset(buffer->pkt->data[plane], 0, buffer->pkt->linesize);
    buffer->pkt->nb_samples = FRAMES;
    pool.m_inputSamples.push_back(buffer);
    while (pool.ResampleBuffers())
      take();
    take();
  }
  return frames;
}
} // namespace

TEST(TestActiveAEBuffer, AtempoPoolTakesTempoAboveTwo)
{
  // 2x tempo with sync to display speeding the clock up further, eg. 2.085x for 23.976 fps on
  // 100 Hz, needs audio above 2x to keep up
  AEAudioFormat format;
  format.m_dataFormat = AE_FMT_FLOAT;
  format.m_sampleRate = 48000;
  format.m_channelLayout = AE_CH_LAYOUT_2_0;
  format.m_frames = 1024;
  format.m_frameSize = format.m_channelLayout.Count() * sizeof(float);

  CActiveAEBufferPoolAtempo pool(format);
  ASSERT_TRUE(pool.Create(100));

  pool.SetTempo(2.085f);
  EXPECT_FLOAT_EQ(pool.GetTempo(), 2.085f);
  pool.SetTempo(4.17f);
  EXPECT_FLOAT_EQ(pool.GetTempo(), 4.17f);
}

TEST(TestActiveAEBuffer, AForcedResamplerResamplesInThePoolsOwnFormat)
{
  CActiveAEBufferPool source(PlanarFloat());
  ASSERT_TRUE(source.Create(1000));
  CActiveAEBufferPoolResample pool(PlanarFloat(), PlanarFloat(), AE_QUALITY_MID);
  pool.ForceResampler(true);
  ASSERT_TRUE(pool.Create(1000, false, false, true));

  pool.SetRR(0.9);
  EXPECT_NEAR(FramesOut(pool, source), 0.9 * BUFFERS * FRAMES, FRAMES);
}

TEST(TestActiveAEBuffer, AResamplerIsMadeForAPoolAskedForOneLater)
{
  CActiveAEBufferPool source(PlanarFloat());
  ASSERT_TRUE(source.Create(1000));
  CActiveAEBufferPoolResample pool(PlanarFloat(), PlanarFloat(), AE_QUALITY_MID);
  ASSERT_TRUE(pool.Create(1000, false, false, true));

  // nothing to resample with: the ratio is not taken
  pool.SetRR(0.9);
  EXPECT_EQ(FramesOut(pool, source), BUFFERS * FRAMES);

  pool.ForceResampler(true);
  EXPECT_NEAR(FramesOut(pool, source), 0.9 * BUFFERS * FRAMES, FRAMES);
}
