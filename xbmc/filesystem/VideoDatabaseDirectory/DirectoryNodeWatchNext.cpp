/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "DirectoryNodeWatchNext.h"

#include "FileItemList.h"
#include "utils/ItemProperties.h"
#include "video/VideoDatabase.h"

using namespace XFILE::VIDEODATABASEDIRECTORY;

CDirectoryNodeWatchNext::CDirectoryNodeWatchNext(const std::string& strName,
                                                               CDirectoryNode* pParent)
  : CDirectoryNode(NodeType::WATCH_NEXT, strName, pParent)
{
}

bool CDirectoryNodeWatchNext::GetContent(CFileItemList& items) const
{
  CVideoDatabase videodatabase;
  if (!videodatabase.Open())
    return false;

  const int details =
      items.GetProperty(KODI::ITEM::PROPERTY::SET_VIDEODB_DETAILS).asInteger32(VideoDbDetailsNone);
  const bool success{videodatabase.GetWatchNextNav(items, details)};

  videodatabase.Close();

  return success;
}
