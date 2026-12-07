/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "XBDateTime.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class CFileItemList;
class CMusicDatabase;

namespace KODI::PLAYLIST
{
class CPlayList;

struct CPlayListHistoryTrack
{
  std::string path;
  std::string title;
  std::string artist;
  std::string album;
  std::string thumb;
  std::string fanart;
  int duration{0};
  // The part of the file a cue sheet track plays, in milliseconds; both 0 for the whole file.
  int startOffset{0};
  int endOffset{0};
};

/*!
 * \brief A music playlist as it was when playback left it.
 */
class CPlayListHistoryEntry
{
public:
  std::vector<CPlayListHistoryTrack> tracks;
  // The saved playlist the tracks were played from, if they were.
  std::string name;
  int position{0};
  double seconds{0.0};
  bool playedThrough{false};
  CDateTime saved;

  /*!
   * \brief What a playlist looks like at the moment playback leaves it.
   * \param playlist The playlist.
   * \param position Index of the track that was playing.
   * \param seconds How far into that track playback was.
   * \param playedThrough Whether the last track finished rather than being stopped.
   */
  static CPlayListHistoryEntry FromPlayList(const CPlayList& playlist,
                                            int position,
                                            double seconds,
                                            bool playedThrough);

  /*! \brief Index of the track that was playing, within the tracks. */
  int Current() const;

  /*! \brief Tracks after the one that was playing. */
  int Unplayed() const;

  /*! \brief A name derived from the tracks: the album, the artist or the playing track. */
  std::string Title() const;

  /*! \brief Two lines: where playback was, and when and how far into the track it stopped. */
  std::string Detail() const;

  /*! \brief Thumb of the track that was playing. */
  std::string Thumb() const;

  /*!
   * \brief Where a restore begins.
   * \param fromTrackStart Begin the track at 0 rather than at the saved second.
   * \return The track index and the second within it.
   */
  std::pair<int, double> Start(bool fromTrackStart) const;

  /*! \brief True when the other entry is of the same tracks in the same order. */
  bool HasTracksOf(const CPlayListHistoryEntry& other) const;

  /*!
   * \brief True when the other entry is this one captured again: same tracks, track and second,
   * and both stopped or both played through.
   */
  bool IsRepeatOf(const CPlayListHistoryEntry& other) const;

  /*!
   * \brief Build the items to queue: the library's row for a track that has one, the saved facts otherwise.
   */
  void GetItems(CFileItemList& items) const;

  /*!
   * \brief Build the items to queue, matching tracks against the given library.
   * \param items The items.
   * \param library An open music database, or nullptr to build every item from the saved facts.
   */
  void GetItems(CFileItemList& items, CMusicDatabase* library) const;
};

/*!
 * \brief The music playlists that were replaced, interrupted or stopped, newest first, one entry
 * for each list of tracks.
 */
class CPlayListHistory
{
public:
  explicit CPlayListHistory(std::string folder = {});
  ~CPlayListHistory();

  /*! \brief Save what is left of the current history, and load the one in the given profile folder. */
  void ReInit(std::string folder);

  /*!
   * \brief Put an entry at the front of the history, in place of an older one of the same tracks,
   * unless it repeats the newest one. The history is saved in the background.
   * \param entry The entry.
   * \param keep How many entries to keep; with 0 the entry is not added.
   */
  void Add(CPlayListHistoryEntry entry, int keep);

  /*! \brief Save what has not been saved in the background yet, or wait for that save. */
  void Flush();

  /*! \brief Drop the oldest entries beyond the given number; 0 empties the history. */
  void Trim(int keep);

  bool HasEntries() const;

  /*! \brief The newest entry, if there is one. */
  std::optional<CPlayListHistoryEntry> Newest() const;

  /*! \brief The entries, newest first. A copy: the history is written from other threads. */
  std::vector<CPlayListHistoryEntry> Entries() const;

private:
  struct Store;

  void QueueSave();

  // Shared with the background saves
  std::shared_ptr<Store> m_store;
};

} // namespace KODI::PLAYLIST
