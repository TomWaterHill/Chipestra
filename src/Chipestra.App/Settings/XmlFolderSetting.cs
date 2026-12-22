// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
using System;
using System.IO;

namespace Chipestra.App.Settings
{
    /// <summary>Where the game definition XML files are read from: the "XML Folder" setting, or the default.</summary>
    public static class XmlFolderSetting
    {
        /// <summary>The <c>xml</c> folder next to the application, used when no folder is chosen.</summary>
        public static string DefaultFolder => Path.Combine(AppContext.BaseDirectory, "xml");

        /// <summary>The folder to read: the chosen one, or <see cref="DefaultFolder"/> when the setting is null, empty or blank.</summary>
        public static string Resolve(string? configured)
        {
            return string.IsNullOrWhiteSpace(configured) ? DefaultFolder : configured.Trim();
        }
    }
}
