/*
 *  Copyright (C) 2005-2018 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "settings/ISubSettings.h"
#include "settings/lib/ISettingCallback.h"
#include "settings/lib/ISettingsHandler.h"

#include <memory>
#include <vector>

class TiXmlNode;
struct IntegerSettingOption;

/*!
 * \brief Class handling application support for settings.
 */

class CApplicationSettingsHandling : public ISettingCallback,
                                     public ISettingsHandler,
                                     public ISubSettings
{
public:
  //! \brief Push the raster's shape and the interface's fill policy into the graphics context.
  static void ApplyRasterSettings();

  //! \brief Carry a moved raster to the layout by posting a skin reload.
  static void ApplyRasterChange();

  /*!
   * \brief The "Perform on startup" choices. Restoring the last music playlist is one only while
   * the history of music playlists is on.
   */
  static void SettingOptionsStartupActionsFiller(const std::shared_ptr<const CSetting>& setting,
                                                 std::vector<IntegerSettingOption>& list,
                                                 int& current);

protected:
  void RegisterSettings();
  void UnregisterSettings();

  bool Load(const TiXmlNode* settings) override;
  bool Save(TiXmlNode* settings) const override;
  void OnSettingChanged(const std::shared_ptr<const CSetting>& setting) override;
  void OnSettingAction(const std::shared_ptr<const CSetting>& setting) override;
  bool OnSettingUpdate(const std::shared_ptr<CSetting>& setting,
                       const char* oldSettingId,
                       const TiXmlNode* oldSettingNode) override;
};
