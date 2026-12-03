/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "FileItem.h"
#include "FileItemList.h"
#include "XBDateTime.h"
#include "media/MediaType.h"
#include "test/TestLibrary.h"
#include "utils/Artwork.h"
#include "video/Bookmark.h"
#include "video/VideoDatabase.h"
#include "video/VideoInfoTag.h"
#include "video/test/VideoDatabaseTestBase.h"

#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

class TestVideoDatabaseNextEpisodes : public VideoDatabaseTestBase
{
protected:
  TestVideoDatabaseNextEpisodes()
    : VideoDatabaseTestBase("TestVideoDatabaseNextEpisodes", "/videos/")
  {
  }

  int AddShow(const std::string& title)
  {
    return KODI::TEST::AddTvShow(m_db, title, {"/videos/" + title + "/"});
  }

  //! \return the episode's id; a special with a display season and episode if they are given
  int AddEpisode(int idShow,
                 const std::string& file,
                 int season,
                 int episode,
                 int displaySeason = -1,
                 int displayEpisode = -1)
  {
    CVideoInfoTag tag{KODI::TEST::VideoTag(m_db, file)};
    tag.m_iSeason = season;
    tag.m_iEpisode = episode;
    tag.m_iSpecialSortSeason = displaySeason;
    tag.m_iSpecialSortEpisode = displayEpisode;
    return m_db.SetDetailsForEpisode(tag, KODI::ART::Artwork{}, idShow);
  }

  //! Leaves the file played \p playCount times, last at \p when, and part-watched if
  //! \p resumeSeconds is given
  void Played(const std::string& file,
              int playCount,
              const std::string& when,
              double resumeSeconds = 0.0)
  {
    CDateTime date;
    date.SetFromDBDateTime(when);
    ASSERT_TRUE(m_db.SetPlayCount(CFileItem(file, false), playCount, date).IsValid());
    if (resumeSeconds > 0.0)
    {
      CBookmark bookmark;
      bookmark.timeInSeconds = resumeSeconds;
      bookmark.totalTimeInSeconds = 3600.0;
      ASSERT_TRUE(m_db.AddBookMarkToFile(file, bookmark, CBookmark::RESUME));
    }
  }

  static std::vector<int> IdsOf(const CFileItemList& items)
  {
    std::vector<int> ids;
    for (const auto& item : items)
      ids.push_back(item->GetVideoInfoTag()->m_iDbId);
    return ids;
  }
};

TEST_F(TestVideoDatabaseNextEpisodes,
       AShowBeingWatchedHasItsFirstUnwatchedEpisodeShowWatchedLastFirst)
{
  const int idEarlier{AddShow("Earlier")};
  ASSERT_GT(AddEpisode(idEarlier, "/videos/Earlier/S01E01.mkv", 1, 1), 0);
  const int earlierNext{AddEpisode(idEarlier, "/videos/Earlier/S01E02.mkv", 1, 2)};
  ASSERT_GT(AddEpisode(idEarlier, "/videos/Earlier/S01E03.mkv", 1, 3), 0);
  Played("/videos/Earlier/S01E01.mkv", 1, "2026-01-01 20:00:00");

  const int idLater{AddShow("Later")};
  ASSERT_GT(AddEpisode(idLater, "/videos/Later/S01E01.mkv", 1, 1), 0);
  const int laterNext{AddEpisode(idLater, "/videos/Later/S02E01.mkv", 2, 1)};
  Played("/videos/Later/S01E01.mkv", 1, "2026-01-02 20:00:00");

  // Neither started nor left unfinished
  ASSERT_GT(AddEpisode(AddShow("Unstarted"), "/videos/Unstarted/S01E01.mkv", 1, 1), 0);
  ASSERT_GT(AddEpisode(AddShow("Finished"), "/videos/Finished/S01E01.mkv", 1, 1), 0);
  Played("/videos/Finished/S01E01.mkv", 1, "2026-01-03 20:00:00");

  CFileItemList items;
  ASSERT_TRUE(m_db.GetNextEpisodesNav(items));
  EXPECT_EQ((std::vector<int>{laterNext, earlierNext}), IdsOf(items));
  ASSERT_EQ(2, items.Size());
  EXPECT_EQ("videodb://tvshows/titles/" + std::to_string(idLater) + "/2/" +
                std::to_string(laterNext),
            items[0]->GetPath());
}

TEST_F(TestVideoDatabaseNextEpisodes, ThePartWatchedEpisodePlayedLastComesBeforeAnUnwatchedOne)
{
  const int idShow{AddShow("Show")};
  ASSERT_GT(AddEpisode(idShow, "/videos/Show/S01E01.mkv", 1, 1), 0);
  ASSERT_GT(AddEpisode(idShow, "/videos/Show/S01E02.mkv", 1, 2), 0);
  ASSERT_GT(AddEpisode(idShow, "/videos/Show/S01E03.mkv", 1, 3), 0);
  const int resumedLast{AddEpisode(idShow, "/videos/Show/S01E04.mkv", 1, 4)};
  ASSERT_GT(AddEpisode(idShow, "/videos/Show/S01E05.mkv", 1, 5), 0);
  Played("/videos/Show/S01E02.mkv", 1, "2026-01-01 20:00:00");
  Played("/videos/Show/S01E03.mkv", 0, "2026-01-02 20:00:00", 600.0);
  Played("/videos/Show/S01E04.mkv", 0, "2026-01-03 20:00:00", 300.0);

  CFileItemList items;
  ASSERT_TRUE(m_db.GetNextEpisodesNav(items));
  EXPECT_EQ(std::vector<int>{resumedLast}, IdsOf(items));
}

TEST_F(TestVideoDatabaseNextEpisodes, ASpecialIsNextWhereItsDisplaySeasonPutsIt)
{
  // Without a display season, after the last season
  const int idUnplaced{AddShow("Unplaced")};
  ASSERT_GT(AddEpisode(idUnplaced, "/videos/Unplaced/S00E01.mkv", 0, 1), 0);
  ASSERT_GT(AddEpisode(idUnplaced, "/videos/Unplaced/S01E01.mkv", 1, 1), 0);
  const int unplacedNext{AddEpisode(idUnplaced, "/videos/Unplaced/S01E02.mkv", 1, 2)};
  Played("/videos/Unplaced/S01E01.mkv", 1, "2026-01-01 20:00:00");

  // Displayed before S01E02
  const int idPlaced{AddShow("Placed")};
  ASSERT_GT(AddEpisode(idPlaced, "/videos/Placed/S01E01.mkv", 1, 1), 0);
  ASSERT_GT(AddEpisode(idPlaced, "/videos/Placed/S01E02.mkv", 1, 2), 0);
  const int placedNext{AddEpisode(idPlaced, "/videos/Placed/S00E01.mkv", 0, 1, 1, 2)};
  Played("/videos/Placed/S01E01.mkv", 1, "2026-01-02 20:00:00");

  // Once every season is watched
  const int idSpecialsLeft{AddShow("SpecialsLeft")};
  ASSERT_GT(AddEpisode(idSpecialsLeft, "/videos/SpecialsLeft/S01E01.mkv", 1, 1), 0);
  const int specialsLeftNext{AddEpisode(idSpecialsLeft, "/videos/SpecialsLeft/S00E01.mkv", 0, 1)};
  Played("/videos/SpecialsLeft/S01E01.mkv", 1, "2026-01-03 20:00:00");

  CFileItemList items;
  ASSERT_TRUE(m_db.GetNextEpisodesNav(items));
  EXPECT_EQ((std::vector<int>{specialsLeftNext, placedNext, unplacedNext}), IdsOf(items));
}

TEST_F(TestVideoDatabaseNextEpisodes, AShowAloneHasItsNextEpisodeAlsoWhenNotStarted)
{
  // Not started: its first episode, the specials after the last season
  const int idNew{AddShow("New")};
  ASSERT_GT(AddEpisode(idNew, "/videos/New/S00E01.mkv", 0, 1), 0);
  const int newFirst{AddEpisode(idNew, "/videos/New/S01E01.mkv", 1, 1)};
  ASSERT_GT(AddEpisode(idNew, "/videos/New/S01E02.mkv", 1, 2), 0);

  const int idStarted{AddShow("Started")};
  ASSERT_GT(AddEpisode(idStarted, "/videos/Started/S01E01.mkv", 1, 1), 0);
  const int startedNext{AddEpisode(idStarted, "/videos/Started/S01E02.mkv", 1, 2)};
  Played("/videos/Started/S01E01.mkv", 1, "2026-01-01 20:00:00");

  const int idFinished{AddShow("Finished")};
  ASSERT_GT(AddEpisode(idFinished, "/videos/Finished/S01E01.mkv", 1, 1), 0);
  Played("/videos/Finished/S01E01.mkv", 1, "2026-01-02 20:00:00");

  for (const auto& [idShow, expected] : std::vector<std::pair<int, std::vector<int>>>{
           {idNew, {newFirst}}, {idStarted, {startedNext}}, {idFinished, {}}})
  {
    CFileItemList items;
    ASSERT_TRUE(m_db.GetNextEpisodesNav(items, VideoDbDetailsNone, idShow));
    EXPECT_EQ(expected, IdsOf(items)) << idShow;
  }
}

TEST_F(TestVideoDatabaseNextEpisodes,
       WatchNextHasMoviesToResumeAndNextEpisodesWatchedLastFirst)
{
  const int idResumed{KODI::TEST::AddMovie(m_db, "/videos/movies/Resumed.mkv")};
  ASSERT_GT(KODI::TEST::AddMovie(m_db, "/videos/movies/Watched.mkv"), 0);
  ASSERT_GT(KODI::TEST::AddMovie(m_db, "/videos/movies/Unwatched.mkv"), 0);
  Played("/videos/movies/Resumed.mkv", 0, "2026-01-02 20:00:00", 900.0);
  Played("/videos/movies/Watched.mkv", 1, "2026-01-04 20:00:00");

  const int idRecent{AddShow("Recent")};
  ASSERT_GT(AddEpisode(idRecent, "/videos/Recent/S01E01.mkv", 1, 1), 0);
  const int recentNext{AddEpisode(idRecent, "/videos/Recent/S01E02.mkv", 1, 2)};
  Played("/videos/Recent/S01E01.mkv", 1, "2026-01-03 20:00:00");

  const int idOlder{AddShow("Older")};
  ASSERT_GT(AddEpisode(idOlder, "/videos/Older/S01E01.mkv", 1, 1), 0);
  const int olderNext{AddEpisode(idOlder, "/videos/Older/S01E02.mkv", 1, 2)};
  Played("/videos/Older/S01E01.mkv", 1, "2026-01-01 20:00:00");

  CFileItemList items;
  ASSERT_TRUE(m_db.GetWatchNextNav(items));
  EXPECT_EQ((std::vector<int>{recentNext, idResumed, olderNext}), IdsOf(items));
  ASSERT_EQ(3, items.Size());
  EXPECT_EQ(KODI::MEDIA::NameOf(KODI::MEDIA::TYPE::EPISODE), items[0]->GetVideoInfoTag()->m_type);
  EXPECT_EQ(KODI::MEDIA::NameOf(KODI::MEDIA::TYPE::MOVIE), items[1]->GetVideoInfoTag()->m_type);
  EXPECT_EQ("videodb://movies/titles/" + std::to_string(idResumed), items[1]->GetPath());
}
