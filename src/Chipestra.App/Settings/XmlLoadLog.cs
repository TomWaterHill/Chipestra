// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
using System;
using System.IO;

namespace Chipestra.App.Settings
{
    /// <summary>
    /// Appends lines to <c>%LOCALAPPDATA%\Chipestra\logs\xml.log</c>, next to the sound engine's native.log.
    /// Failing to write the log never affects the application.
    /// </summary>
    public static class XmlLoadLog
    {
        private static string LogFilePath => Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Chipestra", "logs", "xml.log");

        public static void Append(string line)
        {
            try
            {
                string? directory = Path.GetDirectoryName(LogFilePath);
                if (directory != null)
                {
                    Directory.CreateDirectory(directory);
                }
                File.AppendAllText(LogFilePath, $"{DateTime.Now:yyyy-MM-dd HH:mm:ss} {line}{Environment.NewLine}");
            }
            catch (Exception)
            {
                // The log is best effort.
            }
        }
    }
}
