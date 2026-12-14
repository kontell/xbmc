/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "DirectoryNodeNextEpisodes.h"

#include "FileItemList.h"
#include "utils/ItemProperties.h"
#include "video/VideoDatabase.h"

using namespace XFILE::VIDEODATABASEDIRECTORY;

CDirectoryNodeNextEpisodes::CDirectoryNodeNextEpisodes(const std::string& strName,
                                                       CDirectoryNode* pParent)
  : CDirectoryNode(NodeType::NEXT_EPISODES, strName, pParent)
{
}

bool CDirectoryNodeNextEpisodes::GetContent(CFileItemList& items) const
{
  CVideoDatabase videodatabase;
  if (!videodatabase.Open())
    return false;

  const int details =
      items.GetProperty(KODI::ITEM::PROPERTY::SET_VIDEODB_DETAILS).asInteger32(VideoDbDetailsNone);
  const bool success{videodatabase.GetNextEpisodesNav(items, details)};

  videodatabase.Close();

  return success;
}
