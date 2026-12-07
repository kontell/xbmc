/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "PlayListHistory.h"

#include "FileItem.h"
#include "FileItemList.h"
#include "ServiceBroker.h"
#include "URL.h"
#include "filesystem/File.h"
#include "jobs/JobManager.h"
#include "music/MusicDatabase.h"
#include "music/Song.h"
#include "music/tags/MusicInfoTag.h"
#include "playlists/PlayList.h"
#include "resources/LocalizeStrings.h"
#include "resources/ResourcesComponent.h"
#include "threads/CriticalSection.h"
#include "utils/ArtTypes.h"
#include "utils/FileUtils.h"
#include "utils/ItemProperties.h"
#include "utils/StringUtils.h"
#include "utils/TimeFormat.h"
#include "utils/URIUtils.h"
#include "utils/XBMCTinyXML2.h"
#include "utils/XMLUtils.h"
#include "utils/log.h"

#include <algorithm>
#include <map>
#include <mutex>

namespace KODI::PLAYLIST
{
namespace
{
constexpr const char* HISTORY_FILE = "playlisthistory.xml";
constexpr const char* NEW_FILE_SUFFIX = ".tmp";

// An offset shorter than this is not worth resuming at.
constexpr double MIN_RESUME_SECONDS = 5.0;

// Two captures of the same track this close together are one event reported twice.
constexpr double REPEAT_TOLERANCE_SECONDS = 1.0;

const std::string& Localized(uint32_t id)
{
  return CServiceBroker::GetResourcesComponent().GetLocalizeStrings().Get(id);
}

// The directory and file name the music database stores a song under.
void SplitPath(const std::string& fileNameAndPath, std::string& path, std::string& fileName)
{
  URIUtils::Split(fileNameAndPath, path, fileName);
  if (URIUtils::IsURL(fileNameAndPath))
  {
    const CURL url(fileNameAndPath);
    if (!url.GetProtocolOptions().empty())
      path += "|" + url.GetProtocolOptions();
  }
}
} // namespace

int CPlayListHistoryEntry::Current() const
{
  if (tracks.empty())
    return 0;
  return std::clamp(position, 0, static_cast<int>(tracks.size()) - 1);
}

int CPlayListHistoryEntry::Unplayed() const
{
  return std::max(0, static_cast<int>(tracks.size()) - Current() - 1);
}

std::string CPlayListHistoryEntry::Title() const
{
  if (!name.empty())
    return name;
  if (tracks.empty())
    return StringUtils::Format("0 {}", Localized(36921));

  // The value every track has for a field, or an empty string.
  const auto shared = [this](const auto& field) -> std::string
  {
    const std::string& first = field(tracks.front());
    if (first.empty() ||
        !std::ranges::all_of(tracks, [&](const auto& track) { return field(track) == first; }))
      return "";
    return first;
  };

  const std::string album = shared([](const CPlayListHistoryTrack& track) { return track.album; });
  const std::string artist =
      shared([](const CPlayListHistoryTrack& track) { return track.artist; });
  if (!album.empty())
    return artist.empty() ? album : StringUtils::Format("{} - {}", album, artist);
  if (!artist.empty())
    return StringUtils::Format("{} - {} {}", artist, tracks.size(), Localized(36921));

  const CPlayListHistoryTrack& playing = tracks[Current()];
  if (!playing.title.empty())
  {
    if (tracks.size() == 1)
      return playing.title;
    return StringUtils::Format(Localized(40872), playing.title,
                               static_cast<int>(tracks.size()) - 1);
  }
  return StringUtils::Format("{} {}", tracks.size(), Localized(36921));
}

std::string CPlayListHistoryEntry::Detail() const
{
  std::string when = saved.IsValid() ? saved.GetAsLocalizedDateTime(false, false) : "";
  if (playedThrough)
    return Localized(40870) + "[CR]" + when;

  if (seconds >= 1.0)
    when = StringUtils::Format(Localized(40871), when,
                               StringUtils::SecondsToTimeString(static_cast<long>(seconds)));
  return StringUtils::Format(Localized(40869), Current() + 1, static_cast<int>(tracks.size()),
                             Unplayed()) +
         "[CR]" + when;
}

std::string CPlayListHistoryEntry::Thumb() const
{
  return tracks.empty() ? "" : tracks[Current()].thumb;
}

std::pair<int, double> CPlayListHistoryEntry::Start(bool fromTrackStart) const
{
  if (playedThrough || tracks.empty())
    return {0, 0.0};
  if (fromTrackStart || seconds < MIN_RESUME_SECONDS)
    return {Current(), 0.0};
  return {Current(), seconds};
}

bool CPlayListHistoryEntry::HasTracksOf(const CPlayListHistoryEntry& other) const
{
  return std::ranges::equal(
      tracks, other.tracks, [](const auto& a, const auto& b)
      { return a.path == b.path && a.startOffset == b.startOffset && a.endOffset == b.endOffset; });
}

bool CPlayListHistoryEntry::IsRepeatOf(const CPlayListHistoryEntry& other) const
{
  return position == other.position && playedThrough == other.playedThrough &&
         std::abs(seconds - other.seconds) < REPEAT_TOLERANCE_SECONDS && HasTracksOf(other);
}

void CPlayListHistoryEntry::GetItems(CFileItemList& items) const
{
  CMusicDatabase db;
  GetItems(items, db.Open() ? &db : nullptr);
}

void CPlayListHistoryEntry::GetItems(CFileItemList& items, CMusicDatabase* library) const
{
  // The songs of each folder of the playlist, queried once.
  std::map<std::string, std::map<std::string, std::vector<CSong>>> folders;

  for (const CPlayListHistoryTrack& track : tracks)
  {
    // One of the tracks a cue sheet makes of a file.
    const bool part = track.startOffset > 0 || track.endOffset > 0;
    std::shared_ptr<CFileItem> item;
    if (library)
    {
      std::string folder;
      std::string fileName;
      SplitPath(track.path, folder, fileName);
      auto songs = folders.find(folder);
      if (songs == folders.end())
      {
        songs = folders.emplace(folder, std::map<std::string, std::vector<CSong>>{}).first;
        library->GetSongsByPath(folder, songs->second);
      }
      // Keyed by the folder and file name joined, as the database builds a song's path.
      const auto song = songs->second.find(URIUtils::AddFileToFolder(folder, fileName));
      if (song != songs->second.end() && !song->second.empty())
      {
        // A cue sheet gives several songs one file; take the one that was saved, by where it
        // starts, else by title. A whole file's only song is the one, whatever its title now.
        const std::vector<CSong>& candidates = song->second;
        auto found = part ? std::ranges::find(candidates, track.startOffset, &CSong::iStartOffset)
                          : candidates.end();
        if (found == candidates.end())
          found = std::ranges::find(candidates, track.title, &CSong::strTitle);
        if (found == candidates.end() && !part && candidates.size() == 1)
          found = candidates.begin();
        if (found != candidates.end())
        {
          item = std::make_shared<CFileItem>(*found);
          item->SetDynPath(found->strFileName);
        }
      }
    }

    if (!item)
    {
      item = std::make_shared<CFileItem>(track.path, false);
      item->SetLabel(track.title.empty() ? URIUtils::GetFileName(track.path) : track.title);
      MUSIC_INFO::CMusicInfoTag* tag = item->GetMusicInfoTag();
      tag->SetTitle(track.title);
      tag->SetArtist(track.artist);
      tag->SetAlbum(track.album);
      tag->SetDuration(track.duration);
      tag->SetLoaded(true);
      if (part)
      {
        // Marked as CFileItem::SetFromSong() marks a cue sheet song, so only its part plays.
        item->SetStartOffset(track.startOffset);
        item->SetEndOffset(track.endOffset);
        item->SetProperty(ITEM::PROPERTY::ITEM_START, track.startOffset);
      }
    }

    if (!track.thumb.empty() && !item->HasArt(ART::TYPE::THUMB))
      item->SetArt(ART::TYPE::THUMB, track.thumb);
    if (!track.fanart.empty() && !item->HasArt(ART::TYPE::FANART))
      item->SetArt(ART::TYPE::FANART, track.fanart);
    items.Add(std::move(item));
  }
}

struct CPlayListHistory::Store
{
  using Entries = std::vector<std::shared_ptr<const CPlayListHistoryEntry>>;

  void Load();
  void SaveChanges();

  // Held while the file is written. Taken before section, never while holding it.
  CCriticalSection saveSection;

  mutable CCriticalSection section;
  std::string file;
  Entries entries;
  bool changed{false};

private:
  static bool Save(const std::string& file, const Entries& entries);
};

CPlayListHistory::CPlayListHistory(std::string folder) : m_store(std::make_shared<Store>())
{
  ReInit(std::move(folder));
}

CPlayListHistory::~CPlayListHistory()
{
  Flush();
}

void CPlayListHistory::ReInit(std::string folder)
{
  Flush();

  std::unique_lock lock(m_store->section);
  m_store->entries.clear();
  m_store->changed = false;
  m_store->file = folder.empty() ? "" : URIUtils::AddFileToFolder(folder, HISTORY_FILE);
  if (!m_store->file.empty())
    m_store->Load();
}

CPlayListHistoryEntry CPlayListHistoryEntry::FromPlayList(const CPlayList& playlist,
                                                          int position,
                                                          double seconds,
                                                          bool playedThrough)
{
  CPlayListHistoryEntry entry;
  entry.tracks.reserve(playlist.size());
  for (int i = 0; i < playlist.size(); ++i)
  {
    const std::shared_ptr<const CFileItem> item = playlist[i];
    CPlayListHistoryTrack track;
    track.path = item->GetDynPath();
    // Where a cue sheet track starts: a resume point moves the start offset, not this.
    track.startOffset = static_cast<int>(item->GetProperty(ITEM::PROPERTY::ITEM_START).asInteger());
    track.endOffset = static_cast<int>(item->GetEndOffset());
    track.thumb = item->GetArt(ART::TYPE::THUMB);
    track.fanart = item->GetArt(ART::TYPE::FANART);
    if (item->HasMusicInfoTag())
    {
      const MUSIC_INFO::CMusicInfoTag* tag = item->GetMusicInfoTag();
      track.title = tag->GetTitle();
      track.artist = tag->GetAlbumArtistString();
      if (track.artist.empty())
        track.artist = tag->GetArtistString();
      track.album = tag->GetAlbum();
      track.duration = tag->GetDuration();
    }
    if (track.title.empty())
      track.title = item->GetLabel();
    entry.tracks.emplace_back(std::move(track));
  }
  if (entry.tracks.empty())
    return entry;

  entry.position = std::clamp(position, 0, static_cast<int>(entry.tracks.size()) - 1);
  entry.seconds = std::max(0.0, seconds);
  entry.playedThrough = playedThrough;
  entry.saved = CDateTime::GetCurrentDateTime();
  entry.name = playlist.GetName();
  return entry;
}

void CPlayListHistory::Add(CPlayListHistoryEntry entry, int keep)
{
  if (keep <= 0 || entry.tracks.empty())
    return;

  const auto added = std::make_shared<const CPlayListHistoryEntry>(std::move(entry));

  std::unique_lock lock(m_store->section);
  Store::Entries& entries = m_store->entries;
  if (!entries.empty() && added->IsRepeatOf(*entries.front()))
    return;

  std::erase_if(entries, [&added](const auto& older) { return older->HasTracksOf(*added); });
  entries.insert(entries.begin(), added);
  if (entries.size() > static_cast<size_t>(keep))
    entries.resize(keep);
  QueueSave();
}

void CPlayListHistory::QueueSave()
{
  m_store->changed = true;

  // Without a job manager the next flush saves it, as it does when the job is cancelled
  if (const auto jobManager = CServiceBroker::GetJobManager(); jobManager)
    jobManager->Submit([store = m_store] { store->SaveChanges(); });
}

void CPlayListHistory::Flush()
{
  m_store->SaveChanges();
}

void CPlayListHistory::Trim(int keep)
{
  std::unique_lock lock(m_store->section);
  const size_t size = static_cast<size_t>(std::max(0, keep));
  if (m_store->entries.size() <= size)
    return;

  m_store->entries.resize(size);
  QueueSave();
}

bool CPlayListHistory::HasEntries() const
{
  std::unique_lock lock(m_store->section);
  return !m_store->entries.empty();
}

std::optional<CPlayListHistoryEntry> CPlayListHistory::Newest() const
{
  std::unique_lock lock(m_store->section);
  if (m_store->entries.empty())
    return std::nullopt;
  return *m_store->entries.front();
}

std::vector<CPlayListHistoryEntry> CPlayListHistory::Entries() const
{
  Store::Entries entries;
  {
    std::unique_lock lock(m_store->section);
    entries = m_store->entries;
  }

  std::vector<CPlayListHistoryEntry> copies;
  copies.reserve(entries.size());
  for (const auto& entry : entries)
    copies.emplace_back(*entry);
  return copies;
}

void CPlayListHistory::Store::Load()
{
  // A save cut short between removing the old history and renaming the new one leaves the new one.
  std::string source = file;
  if (!CFileUtils::Exists(source))
    source = file + NEW_FILE_SUFFIX;
  if (!CFileUtils::Exists(source))
    return;

  CXBMCTinyXML2 doc;
  if (!doc.LoadFile(source))
  {
    CLog::LogF(LOGERROR, "Unable to load {}", source);
    return;
  }
  const tinyxml2::XMLElement* root = doc.RootElement();
  if (!root || !StringUtils::EqualsNoCase(root->Value(), "playlisthistory"))
  {
    CLog::LogF(LOGERROR, "{} is not a playlist history", source);
    return;
  }

  for (const tinyxml2::XMLElement* node = root->FirstChildElement("playlist"); node;
       node = node->NextSiblingElement("playlist"))
  {
    CPlayListHistoryEntry entry;
    entry.position = node->IntAttribute("position", 0);
    entry.seconds = node->DoubleAttribute("seconds", 0.0);
    entry.playedThrough = node->BoolAttribute("playedthrough", false);
    entry.saved.SetFromDBDateTime(XMLUtils::GetAttribute(node, "saved"));
    entry.name = XMLUtils::GetAttribute(node, "name");
    for (const tinyxml2::XMLElement* trackNode = node->FirstChildElement("track"); trackNode;
         trackNode = trackNode->NextSiblingElement("track"))
    {
      CPlayListHistoryTrack track;
      XMLUtils::GetString(trackNode, "path", track.path);
      XMLUtils::GetString(trackNode, "title", track.title);
      XMLUtils::GetString(trackNode, "artist", track.artist);
      XMLUtils::GetString(trackNode, "album", track.album);
      XMLUtils::GetString(trackNode, "thumb", track.thumb);
      XMLUtils::GetString(trackNode, "fanart", track.fanart);
      XMLUtils::GetInt(trackNode, "duration", track.duration);
      XMLUtils::GetInt(trackNode, "startoffset", track.startOffset);
      XMLUtils::GetInt(trackNode, "endoffset", track.endOffset);
      if (!track.path.empty())
        entry.tracks.emplace_back(std::move(track));
    }
    // A file from before there was one entry for each list of tracks can hold older ones of it
    if (!entry.tracks.empty() && std::ranges::none_of(entries, [&entry](const auto& newer)
                                                      { return newer->HasTracksOf(entry); }))
      entries.emplace_back(std::make_shared<const CPlayListHistoryEntry>(std::move(entry)));
  }
}

void CPlayListHistory::Store::SaveChanges()
{
  std::unique_lock saving(saveSection);

  std::string target;
  Entries current;
  {
    std::unique_lock lock(section);
    if (!changed)
      return;
    changed = false;
    target = file;
    current = entries;
  }
  Save(target, current);
}

bool CPlayListHistory::Store::Save(const std::string& file, const Entries& entries)
{
  if (file.empty())
    return false;

  CXBMCTinyXML2 doc;
  tinyxml2::XMLElement* root = doc.NewElement("playlisthistory");
  root->SetAttribute("version", 1);
  doc.InsertEndChild(root);

  for (const auto& entry : entries)
  {
    tinyxml2::XMLElement* node = doc.NewElement("playlist");
    node->SetAttribute("saved", entry->saved.GetAsDBDateTime().c_str());
    if (!entry->name.empty())
      node->SetAttribute("name", entry->name.c_str());
    node->SetAttribute("position", entry->position);
    node->SetAttribute("seconds", StringUtils::Format("{:.3f}", entry->seconds).c_str());
    node->SetAttribute("playedthrough", entry->playedThrough);
    for (const CPlayListHistoryTrack& track : entry->tracks)
    {
      tinyxml2::XMLElement* trackNode = doc.NewElement("track");
      XMLUtils::SetString(trackNode, "path", track.path);
      if (!track.title.empty())
        XMLUtils::SetString(trackNode, "title", track.title);
      if (!track.artist.empty())
        XMLUtils::SetString(trackNode, "artist", track.artist);
      if (!track.album.empty())
        XMLUtils::SetString(trackNode, "album", track.album);
      if (track.duration > 0)
        XMLUtils::SetInt(trackNode, "duration", track.duration);
      if (!track.thumb.empty())
        XMLUtils::SetString(trackNode, "thumb", track.thumb);
      if (!track.fanart.empty())
        XMLUtils::SetString(trackNode, "fanart", track.fanart);
      if (track.startOffset > 0)
        XMLUtils::SetInt(trackNode, "startoffset", track.startOffset);
      if (track.endOffset > 0)
        XMLUtils::SetInt(trackNode, "endoffset", track.endOffset);
      node->InsertEndChild(trackNode);
    }
    root->InsertEndChild(node);
  }

  // Written beside the file and renamed, so a quit mid-write leaves the old history. Windows
  // will not rename over a file, so the old one goes first; Load() falls back to the new one.
  const std::string temp = file + NEW_FILE_SUFFIX;
  if (!doc.SaveFile(temp))
  {
    CLog::LogF(LOGERROR, "Unable to save {}", file);
    XFILE::CFile::Delete(temp);
    return false;
  }
  XFILE::CFile::Delete(file);
  if (!XFILE::CFile::Rename(temp, file))
  {
    CLog::LogF(LOGERROR, "Unable to save {}", file);
    return false;
  }
  return true;
}

} // namespace KODI::PLAYLIST
